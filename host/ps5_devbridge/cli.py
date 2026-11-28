import asyncio
import os
import sys
import socket
from datetime import datetime
from rich.console import Console
from rich.panel import Panel
from rich.table import Table
from rich.text import Text

from .server import DevBridgeServer
from .symbolizer import Symbolizer
from .deployer import ELFDeployer

console = Console()

SIGNAL_NAMES = {
    4: "SIGILL (Illegal Instruction)",
    8: "SIGFPE (Floating-Point Exception)",
    10: "SIGBUS (Bus Error / Misaligned Access)",
    11: "SIGSEGV (Segmentation Fault / Invalid Address)",
    6: "SIGABRT (Aborted)"
}

LEVEL_STYLES = {
    "DEBUG": "dim cyan",
    "INFO": "green",
    "WARN": "bold yellow",
    "ERROR": "bold red"
}

def get_local_ip() -> str:
    """Best-effort local IP discovery for convenience."""
    try:
        s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        s.connect(("8.8.8.8", 80))
        ip = s.getsockname()[0]
        s.close()
        return ip
    except Exception:
        return "127.0.0.1"

class DevBridgeCLI:
    def __init__(self, host: str = "0.0.0.0", port: int = 9100, binary_path: str = None):
        self.host = host
        self.port = port
        self.binary_path = binary_path
        self.symbolizer = Symbolizer(binary_path)
        self.server = DevBridgeServer(host=host, port=port, on_event=self.handle_event)

    def print_banner(self, target_ip: str = None):
        local_ip = get_local_ip()
        banner_text = Text()
        banner_text.append("PS5 DevBridge ", style="bold magenta")
        banner_text.append("v0.1.0\n", style="bold cyan")
        banner_text.append("Remote Developer Bridge & Crash Symbolizer for PS5 Homebrew\n", style="dim")
        banner_text.append(f"PC Host IP: [bold yellow]{local_ip}[/bold yellow] (use in devbridge_config_t)\n")
        banner_text.append(f"Listening on: {self.host}:{self.port} | Binary: {os.path.basename(self.binary_path) if self.binary_path else 'None'}", style="italic green")
        if target_ip:
            banner_text.append(f" | Target PS5: {target_ip}", style="italic cyan")
        console.print(Panel(banner_text, border_style="cyan"))

    def handle_event(self, ev_type: str, data: dict):
        if ev_type == "SERVER_START":
            console.print(f"[dim]⚡ Server listening on {data['host']}:{data['port']}... Waiting for PS5 connection.[/dim]")

        elif ev_type == "CLIENT_CONNECTED":
            console.print(f"[bold green]✔ PS5 Connected:[/bold green] {data['client']}")

        elif ev_type == "CLIENT_DISCONNECTED":
            console.print(f"[bold yellow]✘ PS5 Disconnected:[/bold yellow] {data['client']}")

        elif ev_type == "HELLO":
            console.print(
                f"[bold cyan]ℹ Target Handshake:[/bold cyan] App: [bold]{data['app_name']}[/bold] "
                f"(PID: {data['pid']}) | Base Addr: [bold yellow]{hex(data['base_address'])}[/bold yellow]"
            )

        elif ev_type == "LOG":
            now_str = datetime.now().strftime("%H:%M:%S.%f")[:-3]
            lvl = data['level']
            style = LEVEL_STYLES.get(lvl, "white")
            tag_str = f"[{data['tag']}]" if data['tag'] else "[App]"
            console.print(f"[dim]{now_str}[/dim] [{style}]{lvl:<5}[/{style}] [cyan]{tag_str:<12}[/cyan] {data['message']}")

        elif ev_type == "CRASH":
            self.display_crash_report(data)

    def display_crash_report(self, data: dict):
        sig = data['signal']
        sig_name = SIGNAL_NAMES.get(sig, f"Signal {sig}")
        fault_addr = hex(data['fault_address'])
        base_addr = data.get('base_address', 0)

        console.print("\n")
        title_text = Text.from_markup(f"[bold white on red] 🚨 CRASH DETECTED: {sig_name} 🚨 [/]")
        console.print(Panel(
            f"[bold]Faulting Address:[/bold] [yellow]{fault_addr}[/yellow]\n"
            f"[bold]Target App:[/bold] {data.get('app_name', 'unknown')} | [bold]ASLR Base:[/bold] {hex(base_addr)}",
            title=title_text,
            border_style="red"
        ))

        # Register Dump Table
        regs = data['registers']
        reg_table = Table(title="CPU Register State (x86-64)", border_style="dim red", expand=True)
        reg_table.add_column("Register", style="cyan", justify="right")
        reg_table.add_column("Value", style="yellow")
        reg_table.add_column("Register", style="cyan", justify="right")
        reg_table.add_column("Value", style="yellow")
        reg_table.add_column("Register", style="cyan", justify="right")
        reg_table.add_column("Value", style="yellow")

        reg_table.add_row("RAX", hex(regs['rax']), "RBX", hex(regs['rbx']), "RCX", hex(regs['rcx']))
        reg_table.add_row("RDX", hex(regs['rdx']), "RSI", hex(regs['rsi']), "RDI", hex(regs['rdi']))
        reg_table.add_row("RBP", hex(regs['rbp']), "RSP", hex(regs['rsp']), "RIP", hex(regs['rip']))
        reg_table.add_row("R8",  hex(regs['r8']),  "R9",  hex(regs['r9']),  "R10", hex(regs['r10']))
        reg_table.add_row("R11", hex(regs['r11']), "R12", hex(regs['r12']), "R13", hex(regs['r13']))
        reg_table.add_row("R14", hex(regs['r14']), "R15", hex(regs['r15']), "RFLAGS", hex(regs['rflags']))

        console.print(reg_table)

        # Call Stack Symbolication
        raw_frames = data['backtrace']
        resolved_frames = self.symbolizer.resolve_addresses(raw_frames, base_address=base_addr)

        stack_table = Table(title="Symbolicated Call Stack (Backtrace)", border_style="bold red", expand=True)
        stack_table.add_column("#", style="dim", width=4)
        stack_table.add_column("Address", style="yellow", width=18)
        stack_table.add_column("Function", style="bold green")
        stack_table.add_column("Source Location", style="cyan")

        for idx, frame in enumerate(resolved_frames):
            loc = f"{frame['file']}:{frame['line']}" if frame['line'] > 0 else frame['file']
            stack_table.add_row(
                str(idx),
                frame['raw_address'],
                frame['function'],
                loc
            )

        console.print(stack_table)
        console.print("\n")

    def run(self, target_ip: str = None):
        self.print_banner(target_ip=target_ip)
        try:
            asyncio.run(self.server.start())
        except KeyboardInterrupt:
            console.print("\n[dim]Server stopped by user.[/dim]")

    def deploy_and_run(self, elf_path: str, ps5_ip: str, loader_port: int = 9020):
        """One-command workflow: deploys ELF to PS5, then attaches listener."""
        self.print_banner(target_ip=ps5_ip)
        deployer = ELFDeployer(target_ip=ps5_ip, target_port=loader_port)
        console.print(f"[bold cyan]Deploying to PS5 ({ps5_ip}:{loader_port})...[/bold cyan]")
        
        success = deployer.deploy(elf_path, status_callback=lambda msg: console.print(msg))
        if not success:
            console.print("[bold red]Deployment aborted.[/bold red]")
            return

        console.print("[bold green]Attaching DevBridge listener... Waiting for app to connect.[/bold green]")
        try:
            asyncio.run(self.server.start())
        except KeyboardInterrupt:
            console.print("\n[dim]Session closed.[/dim]")

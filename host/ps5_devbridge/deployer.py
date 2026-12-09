import os
import socket
import time
from typing import Optional, Callable
from rich.console import Console

console = Console()

class ELFDeployer:
    """
    Handles deploying unstripped ELF binaries over the network
    to a PlayStation 5 running an ELF loader (e.g. port 9021 / 9020).
    """
    def __init__(self, target_ip: str, target_port: int = 9021, timeout: float = 5.0):
        self.target_ip = target_ip
        self.target_port = target_port
        self.timeout = timeout

    def deploy(self, elf_path: str, status_callback: Optional[Callable[[str], None]] = None) -> bool:
        if not os.path.exists(elf_path):
            if status_callback:
                status_callback(f"[bold red]ELF binary not found:[/bold red] {elf_path}")
            return False

        elf_size = os.path.getsize(elf_path)
        ports_to_try = [self.target_port]
        # If default 9021 or 9020, also try the other common port as fallback
        if self.target_port == 9021 and 9020 not in ports_to_try:
            ports_to_try.append(9020)
        elif self.target_port == 9020 and 9021 not in ports_to_try:
            ports_to_try.append(9021)

        sock = None
        connected_port = None

        for p in ports_to_try:
            try:
                if status_callback:
                    status_callback(f"[cyan]Attempting connection to PS5 ELF loader at {self.target_ip}:{p}...[/cyan]")
                s = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
                s.settimeout(self.timeout)
                s.connect((self.target_ip, p))
                sock = s
                connected_port = p
                break
            except Exception:
                continue

        if not sock:
            if status_callback:
                status_callback(f"[bold red]Failed to connect to PS5 at {self.target_ip} on ports {ports_to_try}. Check that your ELF loader is running![/bold red]")
            return False

        try:
            if status_callback:
                status_callback(f"[cyan]Connected to port {connected_port}! Uploading {os.path.basename(elf_path)} ({elf_size / 1024:.1f} KB)...[/cyan]")

            bytes_sent = 0
            with open(elf_path, "rb") as f:
                while True:
                    chunk = f.read(65536)
                    if not chunk:
                        break
                    sock.sendall(chunk)
                    bytes_sent += len(chunk)

            time.sleep(0.1)
            sock.close()

            if status_callback:
                status_callback(f"[bold green]✔ Deployment successful ({bytes_sent} bytes sent to port {connected_port})![/bold green]")
            return True
        except Exception as e:
            if status_callback:
                status_callback(f"[bold red]Deployment failed during upload:[/bold red] {e}")
            return False

import os
import socket
import time
from typing import Optional, Callable
from rich.console import Console

console = Console()

class ELFDeployer:
    """
    Handles deploying unstripped ELF binaries over the network
    to a PlayStation 5 running an ELF loader (e.g. port 9020 / 9021).
    """
    def __init__(self, target_ip: str, target_port: int = 9020, timeout: float = 10.0):
        self.target_ip = target_ip
        self.target_port = target_port
        self.timeout = timeout

    def deploy(self, elf_path: str, status_callback: Optional[Callable[[str], None]] = None) -> bool:
        if not os.path.exists(elf_path):
            if status_callback:
                status_callback(f"[bold red]ELF binary not found:[/bold red] {elf_path}")
            return False

        elf_size = os.path.getsize(elf_path)
        if status_callback:
            status_callback(f"[cyan]Connecting to PS5 ELF loader at {self.target_ip}:{self.target_port}...[/cyan]")

        try:
            sock = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
            sock.settimeout(self.timeout)
            sock.connect((self.target_ip, self.target_port))

            if status_callback:
                status_callback(f"[cyan]Connected! Uploading {os.path.basename(elf_path)} ({elf_size / 1024:.1f} KB)...[/cyan]")

            # Stream ELF in chunks
            bytes_sent = 0
            with open(elf_path, "rb") as f:
                while True:
                    chunk = f.read(65536) # 64KB chunks
                    if not chunk:
                        break
                    sock.sendall(chunk)
                    bytes_sent += len(chunk)

            # Small pause before closing to allow loader to process EOF
            time.sleep(0.1)
            sock.close()

            if status_callback:
                status_callback(f"[bold green]✔ Deployment successful ({bytes_sent} bytes sent)![/bold green]")
            return True

        except socket.timeout:
            if status_callback:
                status_callback(f"[bold red]Connection timed out connecting to {self.target_ip}:{self.target_port}[/bold red]")
            return False
        except ConnectionRefusedError:
            if status_callback:
                status_callback(f"[bold red]Connection refused by {self.target_ip}:{self.target_port}. Is your PS5 ELF loader running?[/bold red]")
            return False
        except Exception as e:
            if status_callback:
                status_callback(f"[bold red]Deployment failed:[/bold red] {e}")
            return False

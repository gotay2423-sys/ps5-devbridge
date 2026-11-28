#!/usr/bin/env python3
import argparse
import sys
import os

# Add local package to sys.path
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

from ps5_devbridge.cli import DevBridgeCLI

def main():
    parser = argparse.ArgumentParser(
        prog="ps5-dev",
        description="PS5 DevBridge: Remote Developer Bridge, Deployment Tool & Crash Symbolizer"
    )
    subparsers = parser.add_subparsers(dest="command", help="Available subcommands")

    # Command: run (Deploy & Listen)
    run_parser = subparsers.add_parser("run", help="Deploy an ELF binary to PS5 and attach listener")
    run_parser.add_argument("elf", help="Path to unstripped ELF binary")
    run_parser.add_argument("--ps5-ip", required=True, help="IP address of PlayStation 5")
    run_parser.add_argument("--loader-port", type=int, default=9020, help="ELF loader port on PS5 (default: 9020)")
    run_parser.add_argument("--port", type=int, default=9100, help="DevBridge listening port (default: 9100)")
    run_parser.add_argument("--host", default="0.0.0.0", help="Host interface to bind to (default: 0.0.0.0)")

    # Command: listen (Listen only)
    listen_parser = subparsers.add_parser("listen", help="Start DevBridge listener without deploying")
    listen_parser.add_argument("--elf", help="Path to unstripped ELF binary for symbolication")
    listen_parser.add_argument("--port", type=int, default=9100, help="DevBridge listening port (default: 9100)")
    listen_parser.add_argument("--host", default="0.0.0.0", help="Host interface to bind to (default: 0.0.0.0)")

    # Default fallback when no subcommand specified (compatibility)
    parser.add_argument("--elf", help=argparse.SUPPRESS)
    parser.add_argument("--port", type=int, default=9100, help=argparse.SUPPRESS)
    parser.add_argument("--host", default="0.0.0.0", help=argparse.SUPPRESS)

    args = parser.parse_args()

    if args.command == "run":
        cli = DevBridgeCLI(host=args.host, port=args.port, binary_path=args.elf)
        cli.deploy_and_run(elf_path=args.elf, ps5_ip=args.ps5_ip, loader_port=args.loader_port)
    elif args.command == "listen" or args.command is None:
        cli = DevBridgeCLI(host=args.host, port=args.port, binary_path=args.elf)
        cli.run()

if __name__ == "__main__":
    main()

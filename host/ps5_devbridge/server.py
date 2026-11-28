import asyncio
import struct
import time
from typing import Callable, Optional

# Protocol constants
DEVBRIDGE_MAGIC = 0x42564544  # "DEVB"
DEVBRIDGE_VERSION = 1

PKT_HELLO     = 0x01
PKT_LOG       = 0x02
PKT_CRASH     = 0x03
PKT_TELEMETRY = 0x04
PKT_HEARTBEAT = 0x05

LOG_LEVELS = {
    0: "DEBUG",
    1: "INFO",
    2: "WARN",
    3: "ERROR"
}

class DevBridgeServer:
    def __init__(self, host: str = "0.0.0.0", port: int = 9100, on_event: Optional[Callable] = None):
        self.host = host
        self.port = port
        self.on_event = on_event or (lambda ev_type, data: None)
        self.server: Optional[asyncio.Server] = None
        self.active_clients = {}

    async def start(self):
        self.server = await asyncio.start_server(self._handle_client, self.host, self.port)
        self.on_event("SERVER_START", {"host": self.host, "port": self.port})
        async with self.server:
            await self.server.serve_forever()

    async def _handle_client(self, reader: asyncio.StreamReader, writer: asyncio.StreamWriter):
        client_addr = writer.get_extra_info('peername')
        client_id = f"{client_addr[0]}:{client_addr[1]}"
        self.active_clients[client_id] = {"addr": client_addr, "base_address": 0, "app_name": "unknown"}
        self.on_event("CLIENT_CONNECTED", {"client": client_id})

        header_struct = struct.Struct("<IBBH")  # magic, version, type, payload_len (8 bytes)

        try:
            while True:
                hdr_bytes = await reader.readexactly(8)
                magic, version, pkt_type, payload_len = header_struct.unpack(hdr_bytes)

                if magic != DEVBRIDGE_MAGIC:
                    self.on_event("ERROR", {"message": f"Invalid magic header: {hex(magic)}"})
                    break

                payload_bytes = await reader.readexactly(payload_len)

                if pkt_type == PKT_HELLO:
                    # uint64_t base_address, uint32_t pid, char app_name[32]
                    base_addr, pid, raw_name = struct.unpack("<Q I 32s", payload_bytes[:44])
                    app_name = raw_name.split(b"\x00")[0].decode("utf-8", errors="replace")
                    self.active_clients[client_id]["base_address"] = base_addr
                    self.active_clients[client_id]["app_name"] = app_name
                    self.on_event("HELLO", {
                        "client": client_id,
                        "app_name": app_name,
                        "pid": pid,
                        "base_address": base_addr
                    })

                elif pkt_type == PKT_LOG:
                    # uint64_t ts, uint8_t level, char tag[16], char msg[512]
                    ts, level, raw_tag, raw_msg = struct.unpack("<Q B 16s 512s", payload_bytes[:537])
                    tag = raw_tag.split(b"\x00")[0].decode("utf-8", errors="replace")
                    msg = raw_msg.split(b"\x00")[0].decode("utf-8", errors="replace")
                    self.on_event("LOG", {
                        "client": client_id,
                        "timestamp": ts,
                        "level": LOG_LEVELS.get(level, "UNKNOWN"),
                        "tag": tag,
                        "message": msg
                    })

                elif pkt_type == PKT_CRASH:
                    # int32 sig (4), int32 code (4), uint64 fault_addr (8) -> 16 bytes
                    sig, code, fault_addr = struct.unpack("<i i Q", payload_bytes[:16])
                    
                    # Registers: 19 * uint64 = 152 bytes (offsets 16:168)
                    regs_fmt = "<19Q"
                    reg_vals = struct.unpack(regs_fmt, payload_bytes[16:168])
                    regs = {
                        "r15": reg_vals[0], "r14": reg_vals[1], "r13": reg_vals[2], "r12": reg_vals[3],
                        "r11": reg_vals[4], "r10": reg_vals[5], "r9": reg_vals[6], "r8": reg_vals[7],
                        "rdi": reg_vals[8], "rsi": reg_vals[9], "rbp": reg_vals[10], "rbx": reg_vals[11],
                        "rdx": reg_vals[12], "rcx": reg_vals[13], "rax": reg_vals[14], "rip": reg_vals[15],
                        "rsp": reg_vals[16], "rflags": reg_vals[17], "fault_addr": reg_vals[18]
                    }

                    # frame_count: uint32 = 4 bytes (offsets 168:172)
                    frame_count = struct.unpack("<I", payload_bytes[168:172])[0]
                    frame_count = min(max(frame_count, 0), 32)
                    
                    # backtrace: frame_count * uint64 (starts at offset 172)
                    raw_frames = struct.unpack(f"<{frame_count}Q", payload_bytes[172:172 + frame_count * 8])

                    self.on_event("CRASH", {
                        "client": client_id,
                        "signal": sig,
                        "code": code,
                        "fault_address": fault_addr,
                        "registers": regs,
                        "backtrace": list(raw_frames),
                        "base_address": self.active_clients[client_id]["base_address"],
                        "app_name": self.active_clients[client_id]["app_name"]
                    })

        except (asyncio.IncompleteReadError, ConnectionResetError, OSError):
            pass
        finally:
            self.on_event("CLIENT_DISCONNECTED", {"client": client_id})
            self.active_clients.pop(client_id, None)
            try:
                writer.close()
                await writer.wait_closed()
            except Exception:
                pass

import os
import shutil
import subprocess
from typing import List, Optional, Tuple

class Symbolizer:
    def __init__(self, binary_path: Optional[str] = None):
        self.binary_path = binary_path
        self.symbolizer_cmd = self._find_symbolizer()

    def _find_symbolizer(self) -> Optional[str]:
        # Check standard llvm-symbolizer or addr2line
        for tool in ["llvm-symbolizer", "addr2line"]:
            path = shutil.which(tool)
            if path:
                return path
        # Check common LLVM path on Windows
        win_llvm = r"C:\Program Files\LLVM\bin\llvm-symbolizer.exe"
        if os.path.exists(win_llvm):
            return win_llvm
        return None

    def resolve_addresses(self, addresses: List[int], base_address: int = 0) -> List[dict]:
        """
        Resolves an array of instruction pointer addresses to function names and file locations.
        Calculates relative offsets if base_address is provided.
        """
        results = []
        if not self.binary_path or not os.path.exists(self.binary_path):
            for addr in addresses:
                rel = addr - base_address if base_address else addr
                results.append({
                    "raw_address": hex(addr),
                    "relative_address": hex(rel),
                    "function": "??",
                    "file": "??",
                    "line": 0,
                    "column": 0
                })
            return results

        if not self.symbolizer_cmd:
            for addr in addresses:
                rel = addr - base_address if base_address else addr
                results.append({
                    "raw_address": hex(addr),
                    "relative_address": hex(rel),
                    "function": "<no symbolizer found>",
                    "file": os.path.basename(self.binary_path),
                    "line": 0,
                    "column": 0
                })
            return results

        # Format input addresses for llvm-symbolizer
        # For Windows PE/PDB, base is typically 0x140000000; for ELF, relative offset from 0
        is_pe = self.binary_path.lower().endswith(".exe")
        pe_static_base = 0x140000000

        query_addrs = []
        for addr in addresses:
            if is_pe:
                if base_address > 0 and addr >= base_address:
                    rva = addr - base_address
                    query_addrs.append(hex(pe_static_base + rva))
                else:
                    query_addrs.append(hex(addr))
            else:
                rel = (addr - base_address) if base_address > 0 and addr >= base_address else addr
                query_addrs.append(hex(rel))

        try:
            cmd = [
                self.symbolizer_cmd,
                f"--obj={self.binary_path}",
                "--demangle"
            ]
            proc = subprocess.Popen(
                cmd,
                stdin=subprocess.PIPE,
                stdout=subprocess.PIPE,
                stderr=subprocess.PIPE,
                text=True
            )
            input_data = "\n".join(query_addrs) + "\n"
            stdout, _ = proc.communicate(input=input_data, timeout=5)

            lines = [line.strip() for line in stdout.splitlines() if line.strip()]
            line_idx = 0

            for i, raw_addr in enumerate(addresses):
                rel_addr = query_addrs[i]
                fn_name = "??"
                file_line = "??:0:0"

                if line_idx < len(lines):
                    fn_name = lines[line_idx]
                    line_idx += 1
                if line_idx < len(lines):
                    file_line = lines[line_idx]
                    line_idx += 1

                file_part = file_line
                line_no = 0
                col_no = 0

                if ":" in file_line:
                    parts = file_line.rsplit(":", 2)
                    if len(parts) == 3 and parts[1].isdigit() and parts[2].isdigit():
                        file_part = parts[0]
                        line_no = int(parts[1])
                        col_no = int(parts[2])
                    elif len(parts) >= 2 and parts[-1].isdigit():
                        file_part = parts[0]
                        line_no = int(parts[-1])

                results.append({
                    "raw_address": hex(raw_addr),
                    "relative_address": rel_addr,
                    "function": fn_name,
                    "file": file_part,
                    "line": line_no,
                    "column": col_no
                })
        except Exception as e:
            for addr in addresses:
                results.append({
                    "raw_address": hex(addr),
                    "relative_address": hex(addr),
                    "function": f"<symbolization error: {e}>",
                    "file": os.path.basename(self.binary_path),
                    "line": 0,
                    "column": 0
                })

        return results

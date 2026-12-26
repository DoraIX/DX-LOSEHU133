#!/usr/bin/env python3
"""Independent correctness check of the documented upstream update container."""
import ast
import binascii
import hashlib
from pathlib import Path
import struct
import shutil
import subprocess

ROOT = Path(__file__).resolve().parents[1]
raw = (ROOT / "firmware.bin").read_bytes()
packed = (ROOT / "DX-LOSEHU133.bin").read_bytes()
assert 0x2000 < len(raw) <= 61440
sp, reset = struct.unpack_from("<II", raw)
assert 0x20000000 < sp <= 0x20004000 and sp % 8 == 0
assert reset & 1 and (reset & ~1) < len(raw)
assert len(packed) == len(raw) + 18
assert binascii.crc_hqx(packed[:-2], 0) == int.from_bytes(packed[-2:], "little")
tree = ast.parse((ROOT / "fw-pack.py").read_text())
key = next(ast.literal_eval(n.value) for n in tree.body if isinstance(n, ast.Assign)
           and any(isinstance(t, ast.Name) and t.id == "OBFUSCATION" for t in n.targets))
payload = bytes(b ^ key[i % len(key)] for i, b in enumerate(packed[:-2]))
assert payload[0x2000:0x2010] == b"*OEFW-DX133".ljust(16, b"\0")
assert payload[:0x2000] + payload[0x2010:] == raw
assert b"DX LOSEHU133\0" in raw
nm = shutil.which("arm-none-eabi-nm")
if nm and (ROOT / "firmware").exists():
    symbols = subprocess.check_output([nm, str(ROOT / "firmware")], text=True)
    assert "APP_RunSpectrum" not in symbols
    assert "BK1080_Init" in symbols
    assert "RAW_LoadChannel" in symbols and "RAW_ProcessKeys" in symbols
    print("PASS: ELF has RAW and FM radio, with no spectrum entry point.")
print("PASS: flash/RAM vectors, packed length +18, independent CRC, version and exact payload.")
print(f"Raw={len(raw)}, packed={len(packed)}, SP={sp:08X}, reset={reset:08X}")
print("SHA256:", hashlib.sha256(packed).hexdigest())

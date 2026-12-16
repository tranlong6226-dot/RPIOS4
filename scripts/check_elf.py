"""Validate ELF ABI, load permissions and linker/allocator boundaries."""
import argparse
from pathlib import Path
import struct

parser = argparse.ArgumentParser()
parser.add_argument("elf", type=Path)
args = parser.parse_args()
data = args.elf.read_bytes()
assert data[:6] == b"\x7fELF\x02\x01", "Expected ELF64 little endian"
header = struct.unpack_from("<HHIQQQIHHHHHH", data, 16)
assert header[0] == 2 and header[1] == 183, "Expected AArch64 executable"
phoff, shoff = header[4], header[5]
phsize, phcount, shsize, shcount, shstr = header[8:13]
sections = [struct.unpack_from("<IIQQQQIIQQ", data, shoff+i*shsize) for i in range(shcount)]
names_header = sections[shstr]
names = data[names_header[4]:names_header[4]+names_header[5]]
def string(table, offset):
    return table[offset:table.index(0, offset)].decode("ascii")
symbols = {}
for section in sections:
    if section[1] != 2:
        continue
    strings_header = sections[section[6]]
    strings = data[strings_header[4]:strings_header[4]+strings_header[5]]
    for offset in range(section[4], section[4]+section[5], section[9]):
        name, _, _, _, value, _ = struct.unpack_from("<IBBHQQ", data, offset)
        if name:
            symbols[string(strings, name)] = value
assert header[3] == symbols["_start"], "ELF entry differs from boot entry"
for name in ("user_begin", "user_ro_begin", "user_rw_begin", "user_end", "pg_dir"):
    assert symbols[name] % 4096 == 0, f"{name} is not page aligned"
assert symbols["user_begin"] <= symbols["user_ro_begin"] <= symbols["user_rw_begin"] <= symbols["user_end"]
assert (symbols["user_end"]-symbols["user_begin"])//4096+1 <= 16, "User page metadata exhausted"
assert symbols["kernel_end"] <= symbols["boot_stack_bottom"] < symbols["boot_stack_top"]
assert symbols["boot_stack_top"] == 0xffff000000400000
assert "call_sys_fs_read_at" in symbols
for name in ("user_process", "u_parse_args", "call_sys_fs_read_at"):
    assert symbols["user_begin"] <= symbols[name] < symbols["user_end"], f"{name} outside user image"
for name in ("kernel_main", "sys_call_table", "schedule"):
    assert not symbols["user_begin"] <= symbols[name] < symbols["user_end"], f"Kernel symbol {name} leaked into user image"
for i in range(phcount):
    kind, flags, _, _, _, _, _, _ = struct.unpack_from("<IIQQQQQQ", data, phoff+i*phsize)
    if kind == 1:
        assert flags & 3 != 3, "Writable and executable LOAD segment"
for section in sections:
    name = string(names, section[0])
    if name in (".text.user", ".rodata.user"):
        assert not section[2] & 1, f"Writable {name}"
print(f"PASS: {args.elf.name}, AArch64 ABI, ELF permissions and memory layout; user pages="
      f"{(symbols['user_end']-symbols['user_begin'])//4096}, kernel_end=0x{symbols['kernel_end']:x}")

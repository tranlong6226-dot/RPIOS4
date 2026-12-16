"""Compile and execute production C with host-only IRQ/scheduler/MMIO mocks."""
import argparse
import os
from pathlib import Path
import subprocess
import re

root = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser()
parser.add_argument("--cc", default="gcc")
args = parser.parse_args()
out = root / "build" / "host"
out.mkdir(parents=True, exist_ok=True)
binary = out / ("host_core.exe" if os.name == "nt" else "host_core")
command = [args.cc, "-O1", "-g", "-std=gnu11", "-Wall", "-Wextra", "-Werror", "-fno-builtin",
           "-Wno-int-to-pointer-cast", "-Wno-pointer-to-int-cast",
           "-DHOST_TEST", "-DRPIOS_TEST", "-DRPI_VERSION=3", "-DVA_START=0UL", "-Iinclude",
           "tests/host_core.c", "src/ramfs.c", "src/sys.c", "src/user_parse.c", "src/sync.c", "src/dma.c",
           "-o", str(binary)]
subprocess.run(command, cwd=root, check=True)
subprocess.run([str(binary)], cwd=root, check=True)

# Windows uses LLP64 (32-bit unsigned long), while the kernel ABI is LP64.
# Materialize a test-only copy with explicit uint64_t address types. The C
# algorithms and descriptor constants are unchanged; ARM barriers are mocked.
model = out / "lp64"
(model / "include").mkdir(parents=True, exist_ok=True)
sources = [*list((root / "include").glob("*.h")), root / "src/mm.c",
           root / "src/kernel_tests.c", root / "src/fork.c", root / "src/timer.c", root / "src/irq.c"]
for source in sources:
    text = source.read_text(encoding="utf-8")
    text = re.sub(r"\bunsigned long\b(?! long)", "uint64_t", text)
    text = re.sub(r"\b(0x[0-9a-fA-F]+|[0-9]+)UL\b", r"\1ULL", text)
    destination = model / ("include" if source.suffix == ".h" else "") / source.name
    destination.write_text(text, encoding="utf-8")
memory_binary = out / ("host_memory.exe" if os.name == "nt" else "host_memory")
subprocess.run([args.cc, "-O1", "-g", "-std=gnu11", "-Wall", "-Wextra", "-Werror", "-fno-builtin",
                "-DHOST_TEST", "-DRPIOS_TEST", "-DVA_START=0x100000000ULL",
                "-include", "stdint.h", "-I" + str(model / "include"),
                str(model / "mm.c"), str(model / "kernel_tests.c"), str(model / "fork.c"), "tests/host_memory.c",
                "-o", str(memory_binary)], cwd=root, check=True)
subprocess.run([str(memory_binary)], cwd=root, check=True)
irq_binary = out / ("host_irq.exe" if os.name == "nt" else "host_irq")
subprocess.run([args.cc, "-O1", "-g", "-std=gnu11", "-Wall", "-Wextra", "-Werror", "-fno-builtin",
                "-DHOST_TEST", "-DRPI_VERSION=4", "-include", "stdint.h",
                "-I" + str(model / "include"), "-Iinclude",
                str(model / "timer.c"), str(model / "irq.c"), "tests/host_irq.c",
                "-o", str(irq_binary)], cwd=root, check=True)
subprocess.run([str(irq_binary)], cwd=root, check=True)

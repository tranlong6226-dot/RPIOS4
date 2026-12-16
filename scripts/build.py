"""Portable GNU AArch64 build. No deployment or system installation."""
import argparse
import pathlib
import subprocess

ROOT = pathlib.Path(__file__).resolve().parents[1]

def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--prefix", default="aarch64-none-elf")
    parser.add_argument("--test", action="store_true")
    parser.add_argument("--init-fail-after", type=int, help="Test-only user-init allocation failure")
    args = parser.parse_args()
    if args.init_fail_after is not None and (not args.test or args.init_fail_after < 0):
        parser.error("--init-fail-after requires --test and a nonnegative count")
    kind = "test" if args.test else "release"
    out = ROOT / "build" / kind
    out.mkdir(parents=True, exist_ok=True)
    flags = ["-DRPI_VERSION=4", "-Wall", "-Wextra", "-Werror", "-Wno-unused-parameter",
             "-O2", "-g", "-ffreestanding", "-fno-builtin", "-fno-stack-protector",
             "-fno-pie", "-fno-asynchronous-unwind-tables", "-fno-unwind-tables",
             "-fstack-usage", "-mgeneral-regs-only", "-Iinclude"]
    if args.test:
        flags.append("-DRPIOS_TEST")
    if args.init_fail_after is not None:
        flags.append("-DRPIOS_INIT_FAIL_AFTER=" + str(args.init_fail_after))
    objects = []
    def run(command):
        subprocess.run(command, cwd=ROOT, check=True)
    sources = sorted((ROOT / "src").glob("*.c")) + sorted((ROOT / "src").glob("*.S"))
    for source in sources:
        if source.suffix not in (".c", ".S"):
            continue
        obj = out / (source.stem + ("_c.o" if source.suffix == ".c" else "_s.o"))
        run([args.prefix + "-gcc", *flags, "-c", str(source), "-o", str(obj)])
        objects.append(str(obj))
    elf = out / "kernel8.elf"
    run([args.prefix + "-ld", "-T", "src/linker.ld", "-Map=" + str(out / "kernel8.map"),
         "-o", str(elf), *objects])
    image = ROOT / ("kernel8-test.img" if args.test else "kernel8.img")
    run([args.prefix + "-objcopy", "-O", "binary", str(elf), str(image)])
    run([args.prefix + "-size", str(elf)])
    import sys
    run([sys.executable, "scripts/check_elf.py", str(elf)])
    print(f"Built {image.name}: {image.stat().st_size} bytes ({kind})")

if __name__ == "__main__":
    main()

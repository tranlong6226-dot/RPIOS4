"""Capture UART and run the test-image suite; never deploy or control power."""
import argparse
from datetime import datetime, timezone
from pathlib import Path
import re
import time

ANSI = re.compile(rb"\x1b\[[0-?]*[ -/]*[@-~]")
PROMPT = b"root@rpi4:~$ "

def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--port", required=True)
    parser.add_argument("--log", type=Path, required=True)
    parser.add_argument("--minutes", type=float, default=0)
    parser.add_argument("--attach", action="store_true", help="Already booted; boot selftest log will be missing")
    parser.add_argument("--label", default="", help="Board, commit, toolchain and config identifiers")
    args = parser.parse_args()
    if args.minutes < 0:
        parser.error("--minutes must be nonnegative")
    try:
        import serial
    except ImportError:
        raise SystemExit("Install pyserial first: python -m pip install pyserial")
    with args.log.open("wb") as log, serial.Serial(args.port, 115200, timeout=0.2) as uart:
        log.write(f"# {datetime.now(timezone.utc).isoformat()} port={args.port} {args.label}\n".encode())
        def collect(timeout):
            deadline = time.monotonic()+timeout
            received = bytearray()
            while time.monotonic()<deadline:
                block=uart.read(max(1,uart.in_waiting))
                if not block:
                    continue
                log.write(block);log.flush();received.extend(block)
                clean=ANSI.sub(b"",bytes(received))
                if b"PANIC" in clean:
                    raise RuntimeError("Kernel panic; see UART log")
                if clean.endswith(PROMPT):
                    return clean
            raise TimeoutError(f"No Shell prompt in {timeout} seconds; log kept at {args.log}")
        def command(text, timeout=120, allow_fail=False, expected=None):
            uart.write(text.encode("ascii")+b"\r")
            output=collect(timeout)
            if not allow_fail and re.search(rb"\bFAIL\b",output):
                raise RuntimeError(f"Failure during {text!r}; see log")
            if expected is not None and expected not in output:
                raise RuntimeError(f"Missing expected output for {text!r}: {expected!r}")
            print(f"Completed: {text[:60]}",flush=True)
            return output
        if args.attach:
            uart.write(b"\r")
        else:
            print("UART capture open. Power on the Pi with the test image.",flush=True)
        boot=collect(90)
        if b"FAIL" in boot:
            raise RuntimeError("Boot selftest failure")
        if not args.attach and b"[SELFTEST] kernel" not in boot:
            raise RuntimeError("Missing kernel selftest boot log; use kernel8-test.img")
        command("help")
        command("selftest",expected=b"EL0 suite complete")
        fault=command("fault")
        fault+=command("sleep 1000")
        if b"FAR=0xffff000000080000" not in fault:
            raise RuntimeError("Missing full-width kernel FAR in child fault log")
        command("faulttest",expected=b"parent survived four faults and self-kill")
        command("regression",expected=b"20 queued waiters")
        command("sync",expected=b"PASS")
        command("prodcons",expected=b"PASS")
        command("mkbig",expected=b"4095-byte big.txt")
        alphabet=bytes(ord('A')+i%26 for i in range(4095))
        command("cat big.txt",expected=alphabet)
        command("rm big.txt")
        command("write abcdefghijklmnopqrstuvwxyz1234567890 hello",expected=b"Error")
        command("sleep -1",expected=b"Error")
        command("echo "+" ".join("x" for _ in range(17)),expected=b"too many arguments")
        command("touch should-not-exist "+"x"*140,expected=b"input too long")
        if b"should-not-exist" in command("ls"):
            raise RuntimeError("Overflow input executed a truncated command")
        command("stress",timeout=900,expected=b"1000 fork/exit cycles complete")
        command("dmatest",timeout=300,expected=b"PASS")
        command("dmatimeout",timeout=300,expected=b"ERROR or TIMEOUT")
        command("dmaerror",timeout=300,expected=b"ERROR or TIMEOUT")
        command("dmacorrupt",timeout=300,allow_fail=True,expected=b"FAIL")
        command("dmatest",timeout=300,expected=b"PASS")
        deadline=time.monotonic()+args.minutes*60
        while time.monotonic()<deadline:
            for text in ("regression","sync","prodcons","dmatest","selftest","sleep 1000","ps","mem","uptime"):
                command(text,timeout=300)
        # Quarantine deliberately persists until reboot; run this last.
        command("dmaoffline",timeout=300,expected=b"ERROR or TIMEOUT")
        command("dmatest",expected=b"unavailable")
        command("uptime")
        print(f"UART regression completed. Preserve {args.log} with board/config/commit details.")

if __name__ == "__main__":
    main()

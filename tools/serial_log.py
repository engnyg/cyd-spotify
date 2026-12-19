"""Capture the CYD serial log for a while (non-interactive monitor).

Usage: python tools/serial_log.py COM9 [seconds] [--reset] [--send "cmd"]
"""
import sys
import time

import serial  # pyserial ships with PlatformIO's penv


def main() -> int:
    if len(sys.argv) < 2:
        print(__doc__)
        return 2
    port = sys.argv[1]
    seconds = 15.0
    reset = "--reset" in sys.argv
    send = None
    args = [a for a in sys.argv[2:] if a != "--reset"]
    if "--send" in args:
        i = args.index("--send")
        send = args[i + 1]
        del args[i : i + 2]
    if args:
        seconds = float(args[0])

    with serial.Serial(port, 115200, timeout=0.2) as s:
        if reset:
            s.dtr = False
            s.rts = True
            time.sleep(0.1)
            s.rts = False
        if send:
            time.sleep(0.5)
            s.write((send + "\n").encode("utf-8"))
        end = time.time() + seconds
        while time.time() < end:
            line = s.readline()
            if line:
                sys.stdout.write(line.decode("utf-8", errors="replace"))
                sys.stdout.flush()
    return 0


if __name__ == "__main__":
    sys.exit(main())

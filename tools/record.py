"""Record ENV1 reports from a serial port or replay a capture."""
import argparse
import csv
import sys
from datetime import datetime, timezone

STATES = ("NORMAL", "HOT", "ADC_INIT", "DMA_STALE", "NTC_RANGE")


def parse(line):
    tag, *fields = line.strip().split(",")
    if tag != "ENV1" or any(not x.isascii() for x in fields):
        raise ValueError
    seq, raw, temp, light, status, enabled = map(int, fields)
    if not (0 <= seq < 2**32 and 0 <= raw <= 4095 and -100 <= temp <= 800
            and 0 <= light <= 100 and 0 <= status < len(STATES) and enabled in (0, 1)):
        raise ValueError
    if status < 2 and not 462 <= raw <= 3495:
        raise ValueError
    return (seq, raw, temp/10 if status < 2 else "",
            "" if status in (2, 3) else light, STATES[status], enabled)


def record(lines, out):
    writer = csv.writer(out)
    if not out.tell():
        writer.writerow(["received_utc", "seq", "raw", "temp_c", "light_pct",
                         "state", "led_enabled", "event", "sequence_break"])
    last = state = None
    for line in lines:
        try:
            row = parse(line)
        except ValueError:
            print("Invalid ENV1 report", file=sys.stderr)
            continue
        gap = last is not None and row[0] != (last+1) % 2**32
        event = "START" if state is None else "CHANGE" if state != row[4] else ""
        if event or gap:
            print(row[0], row[4], event, "GAP" if gap else "")
        writer.writerow([datetime.now(timezone.utc).isoformat(), *row, event, int(gap)])
        out.flush()
        last, state = row[0], row[4]


def live(port):
    while True:
        data = port.read_until(b"\n", 96)
        if data:
            yield data.decode("ascii", "replace") if data.endswith(b"\n") else ""


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    src = cli.add_mutually_exclusive_group(required=True)
    src.add_argument("--port")
    src.add_argument("--replay")
    cli.add_argument("--out", default="events.csv")
    args = cli.parse_args()
    with open(args.out, "a", newline="", encoding="utf8") as out:
        if args.port:
            import serial
            with serial.Serial(args.port, 115200, timeout=2) as port:
                record(live(port), out)
        else:
            with open(args.replay, encoding="ascii", errors="replace") as capture:
                record(capture, out)

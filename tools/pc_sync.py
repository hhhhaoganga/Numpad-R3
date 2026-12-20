"""Foreground R3 physical LCD companion. No web server, raw keyboard access or startup task."""

import argparse
import os
import time
from datetime import datetime
import numpad as n
from win_metrics import WindowsMetrics


def fields(row):
    usage = [row[k] for k in ("cpu_pct", "gpu_pct", "ram_pct")]
    if any(x is None or not 0 <= x <= 100 for x in usage):
        return None
    now = datetime.fromisoformat(row["host_time"])
    return bytes([*(round(x) for x in usage), now.hour, now.minute])


def send(dev, op, seq, payload=b""):
    req = (n.HEADER + bytes((op, seq)) + payload).ljust(32, b"\0")
    if dev.write(req) != 32:
        raise OSError("Incomplete USB write")
    until = time.monotonic() + 1.5
    while time.monotonic() < until:
        reply = bytes(dev.read(32, 120))
        if len(reply) == 32 and reply[:6] == req[:6]:
            if reply[6]:
                raise RuntimeError(f"R3 rejected {op:#x}")
            return reply
    raise TimeoutError("R3 timeout")


def sync(dev, seq, sample, verify):
    data = send(dev, n.wire.CMD_COMPUTER, seq, sample + n.wire.TAG_COMPUTER)
    if verify:
        got = send(dev, n.wire.CMD_PANEL, (seq + 1) & 255)
        if got[30:] != b"S\x01" or got[19:24] != sample:
            raise RuntimeError("R3 readback differs")
    return n.parse(data)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--samples", type=int, default=0, help="Number of samples, 0 = continuous")
    parser.add_argument("--verify", action="store_true")
    parser.add_argument("--serial", default=None)
    args = parser.parse_args()
    if args.samples < 0:
        parser.error("samples must be nonnegative")
    metrics = WindowsMetrics()
    dev = None
    seq = os.urandom(1)[0]
    count = 0
    print("R3 PC sync  |  Ctrl+C to stop", flush=True)
    try:
        metrics.sample()
        time.sleep(0.7)
        while not args.samples or count < args.samples:
            start = time.monotonic()
            try:
                if dev is None:
                    hid, rows = n.devices()
                    path = n.select(rows, args.serial)
                    dev = hid.device()
                    dev.open_path(path)
                v = fields(metrics.sample())
                if v is None:
                    raise RuntimeError("Waiting for Windows CPU/GPU/RAM data")
                seq = (seq + 2) & 255
                st = sync(dev, seq, v, args.verify or count % 30 == 0)
                count += 1
                print(
                    f"{v[3]:02}:{v[4]:02}  CPU {v[0]:3}%   GPU {v[1]:3}%   RAM {v[2]:3}%   R3 ack {count}   faults {st['errors']}",
                    flush=True,
                )
            except (OSError, RuntimeError, ValueError) as exc:
                if args.samples:
                    raise
                print(f"{exc}; retry in 2 s", flush=True)
                if dev is not None:
                    dev.close()
                    dev = None
                time.sleep(2)
                continue
            if count != args.samples:
                time.sleep(max(0, 1 + start - time.monotonic()))
    finally:
        if dev is not None:
            dev.close()
        metrics.close()


if __name__ == "__main__":
    try:
        main()
    except KeyboardInterrupt:
        pass

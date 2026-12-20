"""R3 Studio. Default: telemetry only. Explicit effects; PC feed runs in the foreground."""

import numpad as n
import os
import time
import json
import argparse

names = "wave wheel breathe stars scan ripple rain solid demo off".split()


def main():
    p = argparse.ArgumentParser()
    p.add_argument("--serial")
    p.add_argument("cmd", nargs="?", default="status", choices=names + ["status", "pc"])
    p.add_argument("--once", action="store_true")
    args = p.parse_args()
    hid, rows = n.devices()
    dev = hid.device()
    dev.open_path(n.select(rows, args.serial))
    seq = os.urandom(1)[0]

    def pkt(op, tail=b""):
        nonlocal seq
        seq = (seq + 1) & 255
        return (n.HEADER + bytes([op, seq]) + tail).ljust(32, b"\0")

    def info():
        req = pkt(n.wire.CMD_PANEL, n.wire.TAG_PANEL)
        if dev.write(req) != 32:
            raise RuntimeError("short write")
        end = time.monotonic() + 2
        while time.monotonic() < end:
            r = bytes(dev.read(32, 120))
            if len(r) != 32 or r[:6] != req[:6]:
                continue
            if r[6] or r[30:] != b"S\x01":
                raise RuntimeError("not Studio")
            st = n.exchange(dev, pkt(1))
            st.update(
                view=r[7],
                fx=names[r[8]],
                on=bool(r[9]),
                demo=bool(r[10]),
                saved=bool(r[11]),
                points=r[12],
                speed=r[13],
                limit=r[14],
                sent=int.from_bytes(r[15:19], "little"),
                pc=list(r[19:24]),
                origin=r[24],
                color=r[25],
                panel_version={0x31: 3.1, 0x32: 3.2, 0x33: 3.3, 0x34: 3.4}.get(r[26], r[26] or 1),
                remap=r[26] in (0x33, 0x34),
                pet=r[26] in (0x32, 0x33, 0x34),
                nkro=r[26] in (0x31, 0x32, 0x33, 0x34),
                rate=r[27] if r[26] in (2, 3, 0x31, 0x32, 0x33, 0x34) else 50 << r[13],
                wave_revision=r[29],
            )
            return st
        raise RuntimeError("no response")

    try:
        st = info()
        if args.cmd in names:
            n.exchange(dev, pkt(n.wire.CMD_EFFECT, bytes([names.index(args.cmd)]) + n.wire.TAG_EFFECT))
            time.sleep(0.12)
            st = info()
        if args.cmd != "pc":
            print(json.dumps(st))
            return
        # Compatibility entry: never reuse a stale GPU percent as a sample.
        from win_metrics import WindowsMetrics
        from pc_sync import fields, sync

        sampler = WindowsMetrics()
        try:
            sampler.sample()
            time.sleep(0.7)
            while True:
                start = time.monotonic()
                sample = fields(sampler.sample())
                if sample is not None:
                    seq = (seq + 2) & 255
                    sync(dev, seq, sample, True)
                    print(list(sample), flush=True)
                elif args.once:
                    raise RuntimeError("No Windows telemetry")
                if args.once:
                    return
                time.sleep(max(0.05, 1 + start - time.monotonic()))
        finally:
            sampler.close()
    finally:
        dev.close()


if __name__ == "__main__":
    try:
        main()
    except KeyboardInterrupt:
        pass

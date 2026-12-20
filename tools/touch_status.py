"""Read-only by default; --reset-calibration reopens the target sequence."""

import numpad as n
import time
import json
import os
import struct
import argparse


def main():
    p = argparse.ArgumentParser()
    p.add_argument("--serial")
    p.add_argument("--reset-calibration", action="store_true")
    p.add_argument("--watch", type=int, default=0)
    opt = p.parse_args()
    hid, rows = n.devices()
    d = hid.device()
    d.open_path(n.select(rows, opt.serial))
    try:
        seq = os.urandom(1)[0]
        if opt.reset_calibration:
            n.exchange(
                d, (n.HEADER + bytes([n.wire.CMD_CALIBRATE, seq]) + n.wire.TAG_CALIBRATE).ljust(32, b"\0")
            )
            seq = (seq + 1) & 255
        until = time.monotonic() + opt.watch
        while True:
            st = n.exchange(d, n.packet("status", seq))
            seq = (seq + 1) & 255
            req = (n.HEADER + bytes([n.wire.CMD_TOUCH, seq])).ljust(32, b"\0")
            seq = (seq + 1) & 255
            if d.write(req) != 32:
                raise RuntimeError("short write")
            end = time.monotonic() + 2
            while True:
                r = bytes(d.read(32, 120))
                if len(r) == 32 and r[:6] == req[:6]:
                    break
                if time.monotonic() > end:
                    raise RuntimeError("no reply")
            if r[6] or r[30:] != b"T\x01":
                raise RuntimeError("not Touch firmware")
            u, v, x, y, samples, valid, taps = struct.unpack_from("<HHhhHHH", r, 12)
            probe = (n.HEADER + bytes([n.wire.CMD_ADC, seq])).ljust(32, b"\0")
            seq = (seq + 1) & 255
            if d.write(probe) != 32:
                raise RuntimeError("short write")
            until_probe = time.monotonic() + 2
            while True:
                z = bytes(d.read(32, 120))
                if len(z) == 32 and z[:6] == probe[:6]:
                    break
                if time.monotonic() > until_probe:
                    raise RuntimeError("poll telemetry timeout")
            if z[6] or z[30:] != b"P\x01":
                raise RuntimeError("not TouchPoll")
            adc = dict(
                zip(
                    "u v z1 z2 peak polls irq_low_count contacts skips cs_errors".split(),
                    struct.unpack_from("<10H", z, 8),
                )
            )
            adc.update(bias=hex(z[7]), clk_errors=z[28], pressed=bool(z[29]))
            print(
                json.dumps(
                    dict(
                        status=st,
                        adc=adc,
                        calibrated_points=r[7],
                        paint=r[8],
                        down=bool(r[9]),
                        preview=r[10],
                        retry=bool(r[11]),
                        raw=[u, v],
                        xy=[x, y],
                        samples=samples,
                        valid=valid,
                        taps=taps,
                        led_mask=int.from_bytes(r[26:29], "little"),
                        irq_low=bool(r[29]),
                    )
                ),
                flush=True,
            )
            if time.monotonic() >= until:
                break
            time.sleep(0.15)
    finally:
        d.close()


if __name__ == "__main__":
    main()

import unittest
from pc_sync import fields, sync


class Link:
    def __init__(self):
        self.buf = bytearray(32)
        self.cmd = []

    def write(self, q):
        self.cmd.append(q[4])
        self.buf = bytearray(q[:6] + bytes(26))
        if q[4] == 0x45:
            assert q[11:16] == b"R3:PC"
            self.val = q[6:11]
        elif q[4] == 0x43:
            self.buf[19:24] = self.val
            self.buf[30:] = b"S\x01"
        return len(q)

    def read(self, *args):
        return self.buf


class TestSync(unittest.TestCase):
    def test_percentages_and_clock(self):
        values = dict(cpu_pct=0, gpu_pct=99.9, ram_pct=51.1, host_time="2026-12-19T00:01:00+08:00")
        frame = fields(values)
        self.assertEqual(frame, bytes([0, 100, 51, 0, 1]))
        dev = Link()
        sync(dev, 255, frame, True)
        self.assertEqual(dev.cmd, [0x45, 0x43])
        self.assertEqual(dev.val, frame)

    def test_missing_data(self):
        self.assertIsNone(fields(dict(cpu_pct=10, gpu_pct=None, ram_pct=90)))

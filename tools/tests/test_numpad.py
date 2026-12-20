from contextlib import redirect_stdout, redirect_stderr
from io import StringIO
import re
import struct
import sys
import unittest
from unittest.mock import patch, Mock
import numpad as n


class FakeHid:
    def __init__(self):
        self.sent = []
        self.responses = []
        self.closed = False

    def open_path(self, path):
        assert path == b"debug"

    def write(self, data):
        self.sent.append(data)
        response = (
            data[:6] + bytes([0, 2, 4, 1]) + struct.pack("<H4B4I", 0x9341, 1, 1, 96, 0, 1200, 9, 5, 2)
        )
        self.responses += [
            bytes(2),
            bytes(32),
            response[:5] + bytes([data[5] ^ 1]) + response[6:],
            response,
        ]
        return len(data)

    def read(self, size, timeout):
        return self.responses.pop(0)

    def close(self):
        self.closed = True


class OfflineTests(unittest.TestCase):
    def test_messages(self):
        for cmd, arg, op, data in [
            ("status", None, 1, b""),
            ("watch", None, 1, b""),
            ("rgb", "blue", 2, b"\x03"),
            ("rgb", "off", 2, b"\x04"),
            ("screen", "bars", 3, b"\x01"),
            ("screen", "status", 3, b"\0"),
            ("reprobe", None, 4, b""),
            ("dfu", None, 0xDF, b"NumpadR3:DFU"),
        ]:
            self.assertEqual(
                n.packet(cmd, 99, arg), (b"\x02R3\x01" + bytes([op, 99]) + data).ljust(32, b"\0")
            )

    def test_status_stale_and_short(self):
        result = n.exchange(FakeHid(), n.packet("status", 5))
        self.assertEqual(
            result,
            dict(
                ms=1200,
                clock_mhz=96,
                locks=2,
                led_events=5,
                rgb="off",
                rgb_dma_ok=True,
                page="bars",
                lcd_id="0x9341",
                spi_ok=True,
                touch_irq_low=False,
                frames=9,
                errors=2,
            ),
        )

    def test_timeout_and_short_write(self):
        with self.assertRaises(TimeoutError):
            n.exchange(FakeHid(), n.packet("status", 0), 0)
        dev = Mock()
        dev.write.return_value = 7
        with self.assertRaises(RuntimeError):
            n.exchange(dev, n.packet("status", 0))
        with self.assertRaises(RuntimeError):
            n.parse(bytes([0] * 6 + [1] + [0] * 25))

    def test_vendor_only(self):
        entry = dict(
            path=b"debug", usage_page=0xFF31, usage=1, product_string="Numpad R3", serial_number="A"
        )
        fake = Mock()
        fake.enumerate.return_value = [
            entry,
            dict(entry, usage_page=1, usage=6),
            dict(entry, product_string="Other"),
            dict(entry, usage=3),
        ]
        with patch.dict(sys.modules, hid=fake), patch.object(sys, "path", sys.path.copy()):
            _, rows = n.devices()
        fake.enumerate.assert_called_once_with(0x0483, 0x5750)
        self.assertEqual(rows, [entry])
        self.assertEqual(n.select(rows + [dict(entry, serial_number="B")], "A"), b"debug")
        for ambiguous in ([], [entry, entry]):
            with self.assertRaises(RuntimeError):
                n.select(ambiguous, None)

    def test_no_implicit_dfu(self):
        with patch.object(n, "devices") as enum, redirect_stderr(StringIO()):
            for args in [["dfu"], ["dfu", "--conf"]]:
                with self.assertRaises(SystemExit):
                    n.main(args)
            enum.assert_not_called()

    def test_confirmed_dfu_mock(self):
        fake, dev = Mock(), FakeHid()
        fake.device.return_value = dev
        with (
            patch.object(n, "devices", return_value=(fake, [dict(path=b"debug")])),
            redirect_stdout(StringIO()),
        ):
            n.main(["dfu", "--confirm"])
        self.assertEqual([q[4] for q in dev.sent], [1, 0xDF])
        self.assertTrue(dev.closed)

    def test_descriptor(self):
        text = (n.HERE.parent / "firmware/USB_DEVICE/App/usbd_custom_hid_if.c").read_text(encoding="utf-8")
        body = text.split("CUSTOM_HID_ReportDesc_FS[", 1)[1].split("};", 1)[0]
        desc = bytes(
            int(x, 16)
            for x in re.findall(r"0x([0-9a-fA-F]{2})\b", re.sub(r"/\*.*?\*/", "", body, flags=re.S))
        )
        self.assertEqual(len(desc), 128)
        self.assertIn(bytes.fromhex("05 07 19 04 29 DD 75 01 95 DA 81 02 95 06 81 01 C0"), desc)
        self.assertIn(bytes.fromhex("06 31 FF 09 01 A1 01 85 02"), desc)
        self.assertIn(
            bytes.fromhex("05 0C 09 01 A1 01 85 03 09 E2 09 EA 09 E9 09 B6 09 CD 09 B5 09 B7 0A 92 01"),
            desc,
        )
        bits = {}
        i = 0
        while i < len(desc):
            key = desc[i]
            i += 1
            length = (0, 1, 2, 4)[key & 3]
            val = int.from_bytes(desc[i : i + length], "little")
            i += length
            if key == 0x85:
                report = val
            if key == 0x75:
                size = val
            if key == 0x95:
                count = val
            if key in (0x81, 0x91):
                bits[report, key] = bits.get((report, key), 8) + size * count
        self.assertEqual(
            bits, {(1, 0x81): 248, (3, 0x81): 16, (1, 0x91): 16, (2, 0x81): 256, (2, 0x91): 256}
        )


if __name__ == "__main__":
    unittest.main(verbosity=2)

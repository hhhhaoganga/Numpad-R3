import unittest
from unittest.mock import patch
import flash as f
from check_image import validate

SN = "FEDCBA012345"
LIST = f"Device Index : USB1\nDFU mode: 1\nSerial number : {SN}\nDevice ID : 0x0431\n"


class Upgrade(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.raw, cls.image = f.load(f.DEFAULT)

    def test_no_device_without_approval(self):
        with patch.object(f, "Programmer") as device, patch.object(f.hid, "devices") as hid:
            f.main([])
            for args in [
                ["--write"],
                ["--write", "--serial", SN, "--authorize-sha256", "0" * 64],
                ["--serial", SN],
            ]:
                with self.assertRaises(ValueError):
                    f.main(args)
            device.assert_not_called()
            hid.assert_not_called()

    def test_idle_lights_require_live_clock_and_one_frame(self):
        boot = dict(ms=1500, sent=1)
        for fx in ("solid", "ripple"):
            self.assertTrue(f.light_progress(boot, dict(fx=fx, ms=2900, sent=1)))
            self.assertFalse(f.light_progress(boot, dict(fx=fx, ms=2900, sent=0)))
            self.assertFalse(f.light_progress(boot, dict(fx=fx, ms=1500, sent=1)))
        self.assertFalse(f.light_progress(boot, dict(fx="wave", ms=2900, sent=1)))
        self.assertTrue(f.light_progress(boot, dict(fx="wave", ms=2900, sent=3)))

    def test_identity(self):
        self.assertEqual(f.parse_usb(LIST, SN), "USB1")
        for bad in [
            "",
            LIST + LIST,
            LIST.replace("0431", "0413"),
            LIST.replace(SN, "unrelated"),
            LIST.replace("mode: 1", "mode: 0"),
        ]:
            with self.assertRaises(ValueError):
                f.parse_usb(bad, SN)

    def test_backup_guard(self):
        sim = f.Simulation()
        with self.assertRaises(ValueError):
            f.program(sim, self.image, "0" * 64)
        self.assertEqual(sim.operations, [])
        with self.assertRaises(ValueError):
            f.code_hash(bytes(512))

    def test_tamper_and_overlap(self):
        for raw, b in [
            (self.raw[:-15], self.image),
            (self.raw, self.image[:-1]),
            (self.raw, self.image[: f.MAP] + b"\0" + self.image[f.MAP + 1 :]),
        ]:
            with self.assertRaises(ValueError):
                validate(raw, b)
        with self.assertRaises(ValueError):
            f.segments(bytes(f.SIZE))

    def test_interrupted(self):
        class Broken(f.Simulation):
            def write(self, *args):
                super().write(*args)
                raise IOError("simulated power loss")

        sim = Broken()
        old = bytes(sim.flash)
        with self.assertRaises(IOError):
            f.program(sim, self.image, f.code_hash(old))
        self.assertEqual(sim.operations, [f.APP])
        self.assertEqual(sim.flash[: f.APP], old[: f.APP])
        self.assertEqual(sim.flash[f.LIMIT :], old[f.LIMIT :])

    def test_mismatch(self):
        class Corrupt(f.Simulation):
            def read(self, label):
                if label == "after":
                    self.flash[f.MAP] ^= 1
                return super().read(label)

        sim = Corrupt()
        with self.assertRaises(ValueError):
            f.program(sim, self.image, f.code_hash(sim.flash))

    def test_reversible(self):
        sim = f.Simulation()
        old = bytes(sim.flash)
        a = f.program(sim, self.image, f.code_hash(old))
        b = f.program(sim, self.image, a["code"])
        self.assertEqual(a["after"], b["after"])
        self.assertEqual(sim.operations, [f.APP, 0] * 2)

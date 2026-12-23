"""R3 USB 升级。默认只做离线模拟。完整备份绝不作为烧录输入。"""

import argparse
from datetime import datetime
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import time
from check_image import APP, BASE, DEFAULT, LIMIT, MAP, ROOT, SIZE, VECTOR_SIZE, load, require, sha
import numpad as hid

BASELINE_CODE = "4dc05df6d5d8bb4af5514c9c0de283658d2ff8b6c8be0902284ce57c941d0f31"


def segments(image):
    require(
        APP < len(image) <= LIMIT and image[VECTOR_SIZE:APP] == b"\xff" * (APP - VECTOR_SIZE),
        "Unprotected image",
    )
    # 较小的固件也要覆盖旧应用尾部。仅向 CLI 传这两个地址，不使用整片擦除。
    return [("app", APP, image[APP:].ljust(LIMIT - APP, b"\xff")), ("vectors", 0, image[:VECTOR_SIZE])]


def code_hash(raw):
    require(len(raw) == SIZE, "Incomplete backup")
    return sha(raw[:MAP] + raw[APP:LIMIT])


def merged(old, image):
    require(len(old) == SIZE, "Truncated backup")
    segments(image)
    return image[:MAP] + old[MAP:APP] + image[APP:].ljust(LIMIT - APP, b"\xff") + old[LIMIT:]


def program(device, image, trusted):
    old = device.read("before")
    require(code_hash(old) == trusted, "Unknown current code; no write. Check --from-hex and backup")
    expected = merged(old, image)
    for name, off, data in segments(image):
        device.write(name, off, data)
    result = device.read("after")
    require(result == expected, "Full read-back mismatch; stay in DFU")
    return {
        "before": sha(old),
        "after": sha(result),
        "code": code_hash(result),
        "map_unchanged": True,
        "calibration_unchanged": True,
    }


class Simulation:
    def __init__(self):
        self.flash = bytearray(bytes(range(256)) * (SIZE // 256))
        self.operations = []

    def read(self, name):
        return bytes(self.flash)

    def write(self, name, offset, data):
        self.operations.append(offset)
        end = {0: MAP, APP: LIMIT}[offset]
        require(offset + len(data) <= end, "Overflow")
        self.flash[offset:end] = data.ljust(end - offset, b"\xff")


def simulate(image):
    target = Simulation()
    old = target.read("original")
    program(target, image, code_hash(old))
    require(
        target.operations == [APP, 0]
        and target.flash[MAP:APP] == old[MAP:APP]
        and target.flash[LIMIT:] == old[LIMIT:],
        "Partition test failed",
    )


def parse_usb(text, sn):
    ports = re.findall(r"Device Index\s*:\s*(USB\d+)", text)
    require(
        len(ports) == 1
        and re.search(r"DFU mode:\s*1\b", text)
        and re.findall(r"Serial number\s*:\s*(\S+)", text) == [sn]
        and re.search(r"Device ID\s*:\s*0x0?431\b", text, re.I),
        "DFU not unique, different device or wrong chip",
    )
    return ports[0]


def read_map(sn):
    api, rows = hid.devices()
    require(len(rows) == 1, "Expected one R3")
    d = api.device()
    d.open_path(hid.select(rows, sn))
    try:
        packet = (
            hid.HEADER + bytes([hid.wire.CMD_MAP, os.urandom(1)[0]]) + hid.wire.TAG_MAP + b"\0"
        ).ljust(32, b"\0")
        require(d.write(packet) == 32, "Map request failed")
        deadline = time.monotonic() + 3
        while time.monotonic() < deadline:
            reply = bytes(d.read(32, 180))
            if len(reply) == 32 and reply[:6] == packet[:6]:
                require(reply[6] == 0 and not any(reply[26:29]), "Release all keys")
                return dict(keys=list(reply[7:24]), revision=int.from_bytes(reply[24:26], "little"))
        raise TimeoutError("MAP_READ")
    finally:
        d.close()


def healthy(status):
    return (
        status["clock_mhz"] == 96
        and status["spi_ok"]
        and status["rgb_dma_ok"]
        and not status["errors"]
        and status["saved"]
        and status["points"] == 3
        and status["nkro"]
        and status["remap"]
        and status["panel_version"] in (3.3, 3.4)
    )


def light_progress(boot, final):
    # 常亮和已经衰减完的涟漪不需要连续发送；不能把省掉的帧误判成死机。
    if final["fx"] in ("solid", "ripple"):
        return final["sent"] > 0 and final["ms"] > boot["ms"]
    return final["sent"] > boot["sent"]


class Programmer:
    def __init__(self, serial, cli, folder):
        self.sn = serial
        self.cli = cli
        self.folder = folder
        self.port = None

    def run(self, name, args, timeout=30):
        p = subprocess.run(args, capture_output=True, timeout=timeout, cwd=ROOT)
        text = (p.stdout + p.stderr).decode("utf8", "replace").replace("\r\n", "\n")
        (self.folder / (name + ".log")).write_text(text, encoding="utf8")
        require(p.returncode == 0, f"{name} failed: see {self.folder}")
        return text

    def client(self, name, script, *args):
        return json.loads(
            self.run(
                name, [sys.executable, "-X", "utf8", "-B", str(ROOT / "tools" / (script + ".py")), *args]
            )
        )

    def status(self, name, *args):
        return self.client(name, "studio", "--serial", self.sn, *args)

    def enumerate(self, label):
        return parse_usb(self.run(label, [self.cli, "-l", "usb"]), self.sn)

    def command(self, label, *args):
        require(self.enumerate("port-" + label) == self.port, "DFU target changed")
        t = self.run(label, [self.cli, "-c", "port=" + self.port, "sn=" + self.sn, *args], 90)
        require(
            re.search(r"SN\s*:\s*" + self.sn + r"\b", t)
            and re.search(r"Device ID\s*:\s*0x0?431\b", t, re.I)
            and "STM32F411" in t
            and "Error:" not in t,
            label + " failed, inspect log",
        )
        return t

    def read(self, label):
        path = self.folder / (label + "-512k.bin")
        require(not path.exists(), "Refusing overwrite")
        output = self.command(label, "-u", hex(BASE), hex(SIZE), path)
        require("Data read successfully" in output and path.stat().st_size == SIZE, "Incomplete readback")
        raw = path.read_bytes()
        require(raw == path.read_bytes(), "Backup read-back failed")
        (self.folder / (label + ".sha256")).write_text(sha(raw))
        return raw

    def write(self, name, off, data):
        path = self.folder / (name + ".bin")
        path.write_bytes(data)
        require(path.read_bytes() == data, "Staged image changed")
        text = self.command("write-" + name, "-d", path, hex(BASE + off), "-v")
        require("Download verified successfully" in text, "Write failed: " + name)

    def install(self, raw, image, trusted):
        sn = self.sn
        folder = self.folder
        print("Backup:", folder, flush=True)
        (folder / "target.hex").write_bytes(raw)
        (folder / "target.bin").write_bytes(image)
        save = Path(os.environ["LOCALAPPDATA"]) / "NumpadStudio3" / ("pet-" + sn + ".bin")
        if save.exists():
            data = save.read_bytes()
            require(len(data) == 10, "Unexpected pet save")
            (folder / "pet-before.bin").write_bytes(data)
        require(
            not self.run(
                "check-studio",
                [
                    "powershell.exe",
                    "-NoProfile",
                    "-Command",
                    "Get-Process 'NUMPAD Studio','NUMPAD Display' -ErrorAction SilentlyContinue | Select-Object -ExpandProperty Id; exit 0",
                ],
            ).strip(),
            "Exit Studio and Display first",
        )
        target = [dict(product="Numpad R3", serial=sn)]
        require(self.client("devices", "numpad", "--json", "list") == target, "Unexpected HID device")
        require(healthy(self.status("initial")), "Check display, calibration, power and firmware")
        mapping = read_map(sn)
        (folder / "map-before.json").write_text(json.dumps(mapping))
        a = self.client("touch1", "touch_status", "--serial", sn)
        time.sleep(0.55)
        b = self.client("touch2", "touch_status", "--serial", sn)
        require(
            not a["down"] and not b["down"] and not b["adc"]["pressed"] and a["taps"] == b["taps"],
            "Release touchscreen",
        )
        listing = self.run("initial-usb", [self.cli, "-l", "usb"])
        require(
            "No STM32 device in DFU mode connected" in listing and "Device Index" not in listing,
            "Unexpected existing DFU",
        )
        self.status("lights-off", "off")
        time.sleep(0.35)
        quiet = self.status("quiet")
        require(
            healthy(quiet) and not quiet["on"] and quiet["rgb"] == "off" and read_map(sn) == mapping,
            "Device not idle",
        )
        require(
            self.client("request", "numpad", "--json", "--serial", sn, "dfu", "--confirm")["dfu_requested"],
            "DFU request not acknowledged",
        )
        time.sleep(2.6)
        self.port = self.enumerate("dfu")
        self.run(
            "driver",
            [
                "powershell.exe",
                "-NoProfile",
                "-Command",
                "$ErrorActionPreference='Stop';$id='USB\\VID_0483&PID_DF11\\"
                + sn
                + "';$p=Get-PnpDevice -PresentOnly -InstanceId $id;$s=(Get-PnpDeviceProperty -InstanceId $id -KeyName DEVPKEY_Device_Service).Data;if($p.Status -ne 'OK' -or $s -ne 'WINUSB'){exit 2}",
            ],
        )
        report = program(self, image, trusted)
        report.update(hex_sha=sha(raw), bin_sha=sha(image))
        verification = folder / "verified.json"
        verification.write_text(json.dumps(report, indent=2))
        require(
            "Start operation achieved successfully" in self.command("start", "-g", hex(BASE)),
            "Start failed",
        )
        for i in range(24):
            time.sleep(0.6)
            if self.client("reconnect-" + str(i), "numpad", "--json", "list") == target:
                break
        else:
            raise RuntimeError("HID did not reconnect")
        time.sleep(1.2)
        boot = self.status("boot")
        current = read_map(sn)
        time.sleep(1.3)
        final = self.status("running")
        require(current == mapping, "Map readback mismatch")
        require(
            healthy(boot)
            and healthy(final)
            and light_progress(boot, final)
            and final["limit"] == 30
            and final["on"]
            and final["frames"] > 0,
            "Postflight failed",
        )
        report.update(boot="OK")
        verification.write_text(json.dumps(report, indent=2))
        print("PASS: USB update verified")


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, allow_abbrev=False)
    parser.add_argument("--hex", type=Path, default=DEFAULT)
    parser.add_argument("--from-hex", type=Path)
    parser.add_argument("--serial")
    parser.add_argument("--authorize-sha256")
    parser.add_argument("--write", action="store_true")
    options = parser.parse_args(argv)
    raw, image = load(options.hex)
    simulate(image)
    trusted = BASELINE_CODE
    if options.from_hex:
        prior = load(options.from_hex)[1]
        trusted = code_hash(merged(bytes(SIZE), prior))
    print("Offline PASS: sectors 3–6 then 0; preserved 1, 2, 7. HEX SHA256:", sha(raw))
    if not options.write:
        require(
            not options.authorize_sha256 and not options.serial,
            "Use --write only for approved device operations",
        )
        return
    require(
        re.fullmatch("[0-9A-Fa-f]{12}", options.serial or "")
        and (options.authorize_sha256 or "").lower() == sha(raw),
        "Explicit serial and matching approved HEX SHA256 required",
    )
    cli = (
        shutil.which("STM32_Programmer_CLI.exe")
        or Path(os.environ["LOCALAPPDATA"])
        / "stm32cube/bundles/programmer/2.23.0/bin/STM32_Programmer_CLI.exe"
    )
    require(Path(cli).is_file(), "Install STM32CubeProgrammer CLI")
    folder = ROOT / ".local/backups" / datetime.now().strftime("%Y%m%d-%H%M%S-%f")
    folder.mkdir(parents=True)
    Programmer(options.serial, cli, folder).install(raw, image, trusted)


if __name__ == "__main__":
    main()

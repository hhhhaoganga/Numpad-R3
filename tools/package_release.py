"""从本地干净克隆创建发布包；发布目录只在测试和回读校验通过后出现。"""

import argparse
import json
import os
from pathlib import Path
import re
import subprocess
import tempfile
import zipfile
from check_image import ROOT, require, sha, validate
from installer import build_msi
from flash import BASELINE_CODE, SIZE, code_hash, merged, program, Simulation

BASELINE = "9bcabde5961944ed4fbeaa20a976130ee1fa0458"
DESKTOP = (
    "NUMPAD Studio.exe",
    "NUMPAD Studio.exe.config",
    "R3Screen.dll",
    "R3SoftwareDevice.dll",
    "使用说明.txt",
)
UI = ("index.html", "studio.css", "studio.js", "model.js")
NOTICES = ("LICENSE", "THIRD-PARTY.md")
FLASH_KIT = (
    "tools/common.ps1",
    "tools/flash.ps1",
    "tools/flash.py",
    "tools/numpad.py",
    "tools/studio.py",
    "tools/touch_status.py",
    "tools/check_image.py",
    "shared/generated/r3_protocol.py",
    "firmware/USB_DEVICE/App/usbd_custom_hid_if.c",
    "firmware/Drivers/CMSIS/LICENSE.txt",
    "firmware/Drivers/CMSIS/Device/ST/STM32F4xx/LICENSE.txt",
    "firmware/Drivers/STM32F4xx_HAL_Driver/LICENSE.txt",
    "firmware/Middlewares/ST/STM32_USB_Device_Library/LICENSE.txt",
    "firmware/ART-CREDITS.md",
    "licenses/ST-HAL-BSD-3-Clause.txt",
)


def git(folder, *args):
    return subprocess.check_output(["git", "-C", folder, *args])


def clean(folder):
    require(not git(folder, "status", "--porcelain", "--untracked-files=all"), "Uncommitted files found")
    return git(folder, "rev-parse", "HEAD").decode().strip()


def describe(data):
    return {"size": len(data), "sha256": sha(data)}


def inventory(path):
    with zipfile.ZipFile(path) as z:
        names = z.namelist()
        require(len(names) == len(set(names)), "Duplicate ZIP paths")
        files = {name: describe(z.read(name)) for name in names if not name.endswith("/")}
    return {**describe(path.read_bytes()), "files": files}


def checksums(public):
    return "".join(f"{public[name]['sha256']}  {name}\n" for name in sorted(public)).encode("ascii")


def verify(folder):
    manifest = json.loads((folder / "manifest.json").read_text(encoding="utf8"))
    require(set(manifest["packages"]) == {p.name for p in folder.glob("*.zip")}, "ZIP set changed")
    require(len(manifest["packages"]) == 4, "Incomplete release")
    for name, record in manifest["packages"].items():
        require(inventory(folder / name) == record, "Release verification failed: " + name)
    version = manifest["version"]
    public = {
        name: describe((folder / name).read_bytes())
        for name in (f"Firmware-{version}.zip", f"Studio-{version}-win-x64.zip")
    }
    msi = f"Studio-{version}-win-x64.msi"
    if msi in manifest["assets"]:
        public[msi] = describe((folder / msi).read_bytes())
    require(
        public == manifest["assets"]
        and set(folder.glob("*.msi")) == {folder / n for n in public if n.endswith(".msi")},
        "Release assets changed",
    )
    require((folder / "SHA256SUMS.txt").read_bytes() == checksums(public), "Public checksums changed")
    print("PASS: 4 ZIPs and all public asset checksums:", manifest["commit"])


def write_archive(path, files):
    with zipfile.ZipFile(path, "x", zipfile.ZIP_DEFLATED, compresslevel=8) as z:
        for name, content in sorted(files.items()):
            require(len(content) > 0, "Empty release input: " + name)
            z.writestr(name, content)
    require(inventory(path)["files"] == {name: describe(blob) for name, blob in files.items()}, path.name)


def desktop_files(src):
    public = src / "desktop/frontend/public"
    vendor = json.loads((src / "desktop/vendor-lock.json").read_text())
    names = list(DESKTOP) + [Path(p).name for p in vendor if p.startswith("desktop/vendor/")]
    names += ["ui/" + name for name in UI]
    names += ["ui/" + p.relative_to(public).as_posix() for p in public.rglob("*") if p.is_file()]
    require("ui/parts.bin" in names and "WebView2Loader.dll" in names, "Missing Studio resources")
    files = {name: (src / "build/desktop" / name).read_bytes() for name in names}
    files.update({name: (src / name).read_bytes() for name in NOTICES})
    return files


def package(src, out, commit, version, wix_bin):
    write_archive(out / f"Studio-{version}-win-x64.zip", desktop_files(src))
    images = []
    for label, old in [(version, False), ("3.3.1-baseline", True)]:
        files = {name: (src / name).read_bytes() for name in (*NOTICES, *FLASH_KIT)}
        for ext in ("hex", "bin"):
            name = "Numpad_R3." + ext
            files[name] = (
                git(src, "show", BASELINE + ":" + name)
                if old
                else (src / "firmware/build/Release" / name).read_bytes()
            )
        validate(files["Numpad_R3.hex"], files["Numpad_R3.bin"])
        images.append(files["Numpad_R3.bin"])
        files["烧录前必读.md"] = (src / "docs/flash.md").read_bytes()
        files["IMAGE-SHA256.txt"] = checksums(
            {n: describe(files[n]) for n in ("Numpad_R3.hex", "Numpad_R3.bin")}
        )
        write_archive(out / f"Firmware-{label}.zip", files)
        # 在仅含本包的临时目录里运行默认离线入口，防止发布包遗漏脚本依赖。
        with tempfile.TemporaryDirectory() as tmp:
            with zipfile.ZipFile(out / f"Firmware-{label}.zip") as z:
                z.extractall(tmp)
            subprocess.run(
                ["pwsh", "-NoProfile", "-File", "tools/flash.ps1", "-Hex", "Numpad_R3.hex"],
                cwd=tmp,
                check=True,
            )
    # 用这两个发布包的真实映像做一次升级和回退，核对配置区也恢复到原始字节。
    candidate, stable = images
    device = Simulation()
    device.flash[:] = merged(bytes(device.flash), stable)
    before = bytes(device.flash)
    require(len(before) == SIZE and code_hash(before) == BASELINE_CODE, "Unexpected baseline")
    update = program(device, candidate, BASELINE_CODE)
    program(device, stable, update["code"])
    require(bytes(device.flash) == before, "Rollback simulation failed")
    print("PASS: 3.3.1 -> candidate -> 3.3.1, exact simulated 512 KiB read-back")
    source = out / f"Source-{version}.zip"
    git(src, "archive", "--format=zip", "-o", source, commit)
    assets = [out / f"Studio-{version}-win-x64.zip", out / f"Firmware-{version}.zip"]
    if wix_bin:
        assets.append(build_msi(out, version, wix_bin))
    public = {p.name: describe(p.read_bytes()) for p in assets}
    (out / "SHA256SUMS.txt").write_bytes(checksums(public))
    data = {
        "version": version,
        "assets": public,
        "commit": commit,
        "baseline": BASELINE,
        "qualification": "offline regression passed; device checks are recorded separately",
        "packages": {p.name: inventory(p) for p in sorted(out.glob("*.zip"))},
    }
    (out / "manifest.json").write_text(
        json.dumps(data, ensure_ascii=False, indent=2) + "\n", encoding="utf8"
    )
    verify(out)


def release(wix_bin):
    commit = clean(ROOT)
    version = (ROOT / "VERSION").read_text().strip()
    require(re.fullmatch(r"\d+\.\d+\.\d+", version), "Invalid VERSION")
    require(git(ROOT, "rev-parse", "v3.3.1-baseline^{}").decode().strip() == BASELINE, "Wrong baseline")
    destination = ROOT / "dist" / version / commit[:12]
    require(not destination.exists(), "Already published; use -Verify or commit a new revision")
    destination.parent.mkdir(parents=True, exist_ok=True)
    env = {**os.environ, "PYTHONUTF8": "1"}
    env.pop("MODULE_PREVIEW", None)
    with tempfile.TemporaryDirectory(prefix="R3 交接 ") as tmp:
        src = Path(tmp) / "src"
        print("Isolated checkout:", src, flush=True)
        subprocess.run(["git", "clone", "--no-hardlinks", "--no-checkout", ROOT, src], check=True)
        git(src, "checkout", "--detach", commit)
        for script in ("setup", "test"):
            subprocess.run(
                ["pwsh", "-NoProfile", "-File", f"tools/{script}.ps1", "-Development"],
                check=True,
                cwd=src,
                env=env,
            )
        require(clean(src) == clean(ROOT) == commit, "Sources changed during release")
        with tempfile.TemporaryDirectory(dir=destination.parent) as staging:
            out = Path(staging) / "candidate"
            out.mkdir()
            package(src, out, commit, version, wix_bin)
            out.rename(destination)
    print("Release files:", destination)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--verify", type=Path)
    parser.add_argument("--wix-bin", type=Path)
    args = parser.parse_args()
    if args.verify:
        verify(args.verify)
    else:
        release(args.wix_bin)

"""将同一轮测试通过的便携包制成每用户 MSI。仅解包复核，不在构建机安装。"""

from pathlib import Path
import subprocess
import tempfile
import uuid
import xml.etree.ElementTree as ET
import zipfile
from check_image import require, sha

WIX_NS = "http://schemas.microsoft.com/wix/2006/wi"
# 已发布的组件不得更改 GUID，按安装目标相对路径计算，而非文件内容或排序。
NAMESPACE = uuid.UUID("a0dacc5a-0720-4279-9145-e194dae353dc")


def prepare(tmp, portable):
    group = ET.Element("ComponentGroup", Id="StudioFiles")
    expected = {}
    with zipfile.ZipFile(portable) as z:
        for name in z.namelist():
            dst = Path(name)
            require(
                dst.parent.as_posix() in (".", "ui")
                and dst.as_posix() == name
                and ":" not in name
                and dst.name not in ("", ".", ".."),
                "Unexpected Studio path: " + name,
            )
            path = tmp / "payload" / dst
            path.parent.mkdir(exist_ok=True, parents=True)
            data = z.read(name)
            path.write_bytes(data)
            guid = uuid.uuid5(NAMESPACE, name.casefold())
            key = "StudioExe" if name == "NUMPAD Studio.exe" else "F" + guid.hex
            require(key not in expected, "Duplicate installer path")
            expected[key] = sha(data)
            if key == "StudioExe":
                # 快捷方式和主程序放在同一组件，见 Studio.wxs。
                continue
            directory = "WebAssets" if dst.parent.name == "ui" else "INSTALLDIR"
            component = ET.SubElement(
                group,
                "Component",
                Id="C" + guid.hex,
                Directory=directory,
                Guid=str(guid).upper(),
                Win64="yes",
            )
            ET.SubElement(component, "File", Id=key, Source=str(Path("payload") / dst), Name=dst.name)
            ET.SubElement(
                component,
                "RegistryValue",
                Root="HKCU",
                Key=r"Software\NumpadR3\Installer",
                Name=key,
                Type="integer",
                Value="1",
                KeyPath="yes",
            )
    require("StudioExe" in expected, "Missing Studio executable")
    root = ET.Element("Wix", xmlns=WIX_NS)
    ET.SubElement(root, "Fragment").append(group)
    ET.ElementTree(root).write(tmp / "Files.wxs", encoding="utf-8", xml_declaration=True)
    license_text = (tmp / "payload/LICENSE").read_text("ascii")
    license_text += (
        "\nThird-party components retain their own terms. See THIRD-PARTY.md and the included notices."
    )
    text = (
        license_text.replace("\\", r"\\").replace("{", r"\{").replace("}", r"\}").replace("\n", "\\par\n")
    )
    (tmp / "License.rtf").write_text(
        r"{\rtf1\ansi\deff0{\fonttbl{\f0 Segoe UI;}}\f0\fs18 " + text + "}", encoding="ascii"
    )
    return expected


def build_msi(out, version, tools):
    tools = tools.resolve()
    msi = out / f"Studio-{version}-win-x64.msi"
    require(not msi.exists(), "Installer exists")
    with tempfile.TemporaryDirectory(prefix="R3-MSI-") as wd:
        tmp = Path(wd)

        def invoke(tool, *args):
            subprocess.run([tools / (tool + ".exe"), "-nologo", *args], cwd=tmp, check=True)

        expected = prepare(tmp, msi.with_suffix(".zip"))
        template = Path(__file__).parent / "installer/Studio.wxs"
        (tmp / "Studio.wxs").write_bytes(template.read_bytes())
        invoke("candle", "-arch", "x64", "-dVersion=" + version, "Studio.wxs", "Files.wxs")
        # 只支持当前用户，不提供 ALLUSERS 模式；保留其他 Windows Installer 一致性检查。
        invoke(
            "light",
            "-sice:ICE91",
            "-ext",
            tools / "WixUIExtension.dll",
            "-cultures:zh-cn",
            "-out",
            "Studio.msi",
            "Studio.wixobj",
            "Files.wixobj",
        )
        invoke("dark", "-sui", "-x", "extract", "Studio.msi", "-o", "Result.wxs")
        # 核对内嵌 CAB 的每个文件，不能只验证 MSI 结尾或大小。
        actual = {p.name: sha(p.read_bytes()) for p in (tmp / "extract/File").iterdir()}
        require(actual == expected, "Installed payload differs from portable ZIP")
        product = ET.parse(tmp / "Result.wxs").find("{*}Product")
        require(
            product.get("Name") == "NUMPAD Studio" and product.get("Version") == version,
            "Installer metadata mismatch",
        )
        shortcut = product.find(".//{*}Shortcut")
        require(shortcut is not None and shortcut.get("Target") == "[#StudioExe]", "Invalid shortcut")
        msi.write_bytes((tmp / "Studio.msi").read_bytes())
        print(f"PASS: {msi.name}, {len(expected)} files identical to portable ZIP")
    return msi

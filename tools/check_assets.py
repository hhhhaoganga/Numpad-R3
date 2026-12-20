"""在临时目录从原图还原桌宠和院徽，不能覆盖工作副本内的 C 头文件。"""

import shutil
import subprocess
import sys
import tempfile
from pathlib import Path
from check_image import ROOT, require


def main():
    fw = ROOT / "firmware"
    with tempfile.TemporaryDirectory() as work:
        tmp = Path(work)
        (tmp / "App").mkdir()
        (tmp / "tools").mkdir()
        for script, source, header in [
            ("pixel_pals.py", "pets-source.jpg", "pet_art.h"),
            ("assets.py", "crest-source.png", "crest.h"),
        ]:
            for filename in (source, script):
                shutil.copyfile(fw / "tools" / filename, tmp / "tools" / filename)
            subprocess.run([sys.executable, "-X", "utf8", tmp / "tools" / script], check=True)
            require((tmp / "App" / header).read_text() == (fw / "App" / header).read_text(), header)
        require(
            (tmp / "build/characters.png").read_bytes() == (ROOT / "docs/characters.png").read_bytes(),
            "Character sheet outdated",
        )
    print("PASS: source art, character poses and firmware assets agree")


if __name__ == "__main__":
    main()

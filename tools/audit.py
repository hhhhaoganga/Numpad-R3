"""Lightweight CI boundary checks; these are not a substitute for WCET or board tests."""

import re
import json
import hashlib
from check_image import ROOT, require

fw = ROOT / "firmware"
for name, digest in json.loads((ROOT / "desktop/vendor-lock.json").read_text()).items():
    require(hashlib.sha256((ROOT / name).read_bytes()).hexdigest() == digest, "Dependency changed: " + name)
for path in [*fw.glob("App/**/*.c"), *fw.glob("BSP/**/*.c"), *ROOT.glob("desktop/native/**/*.c")]:
    text = path.read_text(encoding="utf8")
    require(
        not re.search(r'#include\s*[<"][^>"\n]*\.(inc|c)[>"]', text),
        "Do not include implementation files: " + path.name,
    )
    if path.name != "boot.c":
        require(not re.search(r"__(?:enable|disable)_irq\s*\(", text), "Use irq_guard.h: " + path.name)
    if path.is_relative_to(fw / "App/panel"):
        require(
            not re.search(r"\b(?:HAL_|USBD_|Map_Save|Keys_Sample)", text),
            "Panel may not drive hardware: " + path.name,
        )
    for fn in re.finditer(r"\b(\w+(?:Isr|IRQHandler)|finished|fault)\s*\([^;{}]*\)\s*\{", text):
        level = 1
        for end in range(fn.end(), len(text)):
            level += (text[end] == "{") - (text[end] == "}")
            if not level:
                break
        body = text[fn.end() : end]
        require(
            not re.search(
                r"\b(HAL_Delay|HAL_FLASH_\w+|printf|malloc|free|Page_Render|Commands_Run|while|Display_\w+)\s*\(",
                body,
            ),
            "Blocking call in " + fn[1],
        )
for file, irq, prio in [
    ("Core/Src/dma.c", "DMA2_Stream5", 1),
    ("USB_DEVICE/Target/usbd_conf.c", "OTG_FS", 2),
    ("Core/Src/dma.c", "DMA2_Stream2", 3),
    ("App/scan_timer.c", "TIM2", 4),
    ("Core/Src/gpio.c", "EXTI0", 5),
]:
    require(
        re.search(
            rf"SetPriority\(\s*{irq}_IRQn,\s*{prio},\s*0\s*\)", (fw / file).read_text(encoding="utf8")
        ),
        "IRQ priority drift: " + irq,
    )
for name in [
    "firmware/tools/pets-source.jpg",
    "firmware/App/pet_art.h",
    "hardware/model/mesh.json",
    "hardware/model/元件网格/meshes.json.gz",
    "hardware/model/pcb-F.png",
    "hardware/model/pcb-B.png",
]:
    require((ROOT / name).stat().st_size > 1024, "Missing source asset " + name)
print("PASS: vendor lock, required source assets, IRQ and layer checks")

"""R3 Type-C diagnostic client. No key injection; DFU entry is opt-in."""

import argparse
import json
import os
from pathlib import Path
import struct
import sys
import time

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / "shared/generated"))
import r3_protocol as wire  # noqa: E402

VID, PID = wire.USB_VID, wire.USB_PID
LIGHTS = ("chase", "red", "green", "blue", "off", "first", "second", "hold", "paint")
PAGES = ("status", "bars")
OPS = {
    "status": wire.CMD_STATUS,
    "watch": wire.CMD_STATUS,
    "rgb": wire.CMD_LIGHT,
    "screen": wire.CMD_SCREEN,
    "reprobe": wire.CMD_REPROBE,
    "dfu": wire.CMD_DFU,
}
HEADER = bytes([wire.USB_VENDOR_REPORT, ord("R"), ord("3"), wire.USB_VERSION])


def devices():
    try:
        import hid
    except ImportError as exc:
        raise RuntimeError("缺少 hidapi，请运行 python -m pip install hidapi==0.16.0") from exc
    rows = [
        r
        for r in hid.enumerate(VID, PID)
        if r.get("usage_page") == wire.USB_USAGE_PAGE
        and r.get("usage") == wire.USB_USAGE
        and r.get("product_string") == "Numpad R3"
    ]
    return hid, rows


def select(rows, serial):
    if serial is not None:
        rows = [r for r in rows if r.get("serial_number") == serial]
    if not rows:
        raise RuntimeError("未找到 R3 调试接口。检查首版固件、键盘 Type-C 数据线及是否处于 DFU 模式。")
    if len(rows) != 1:
        raise RuntimeError("发现多个匹配的 R3，请用 --serial 指定唯一序列号或仅保留一块板。")
    return rows[0]["path"]


def packet(cmd, seq, mode=None):
    param = b""
    if cmd == "rgb":
        param = bytes([LIGHTS.index(mode)])
    elif cmd == "screen":
        param = bytes([PAGES.index(mode)])
    elif cmd == "dfu":
        param = wire.TAG_DFU
    return (HEADER + bytes([OPS[cmd], seq]) + param).ljust(32, b"\x00")


def parse(data):
    if data[6]:
        raise RuntimeError(f"设备拒绝命令 0x{data[4]:02X}，错误码 {data[6]}")
    if data[8] >= len(LIGHTS) or data[9] >= len(PAGES):
        raise RuntimeError("状态字段无效，请检查固件和工具版本。")
    lcd, spi, rgb, mhz, touch, ms, frames, events, faults = struct.unpack_from("<H4B4I", data, 10)
    return dict(
        ms=ms,
        clock_mhz=mhz,
        locks=data[7],
        led_events=events,
        rgb=LIGHTS[data[8]],
        rgb_dma_ok=bool(rgb),
        page=PAGES[data[9]],
        lcd_id=f"0x{lcd:04X}",
        spi_ok=bool(spi),
        touch_irq_low=bool(touch),
        frames=frames,
        errors=faults,
    )


def exchange(dev, req, timeout=3.0):
    if dev.write(req) != 32:
        raise RuntimeError("USB 报文未完整写入")
    end = time.monotonic() + timeout
    while (remain := end - time.monotonic()) > 0:
        reply = bytes(dev.read(32, max(1, int(remain * 1000))))
        if len(reply) == 32 and reply[:6] == req[:6]:
            return parse(reply)
    raise TimeoutError("USB 应答超时。未自动重发；若刚请求 DFU，请先查看设备列表。")


def show(s, as_json):
    if as_json:
        print(json.dumps(s), flush=True)
        return
    lcd = "未读到 ID" if s["lcd_id"] in ("0x0000", "0xFFFF") else s["lcd_id"]
    print(
        f"{s['ms'] / 1000:8.2f}s  {s['clock_mhz']}MHz  RGB={s['rgb']} "
        f"DMA={'OK' if s['rgb_dma_ok'] else 'ERR'}  LCD={lcd} "
        f"SPI={'OK' if s['spi_ok'] else 'ERR'}  页面={s['page']} 刷新={s['frames']} "
        f"触摸IRQ={'低' if s['touch_irq_low'] else '高'}  锁定灯=0x{s['locks']:02X} "
        f"事件={s['led_events']}  错误={s['errors']}",
        flush=True,
    )


def main(argv=None):
    p = argparse.ArgumentParser(description="Numpad R3 USB 自检与升级入口", allow_abbrev=False)
    p.add_argument("--serial", help="指定键盘序列号")
    p.add_argument("--json", action="store_true", help="逐行输出 JSON")
    sub = p.add_subparsers(dest="cmd", required=True)
    sub.add_parser("list", help="只枚举，不打开设备")
    sub.add_parser("status", help="读取一次状态")
    sub.add_parser("watch", help="每秒读取状态，Ctrl+C 退出")
    sub.add_parser("rgb", help="切换灯效").add_argument("mode", choices=("off",))
    sub.add_parser("screen", help="切换屏幕测试页").add_argument("mode", choices=PAGES)
    sub.add_parser("reprobe", help="重新初始化屏幕")
    sub.add_parser("dfu", help="重启至升级模式，不写 Flash", allow_abbrev=False).add_argument(
        "--confirm", action="store_true", help="确认键盘将断开并重启"
    )
    a = p.parse_args(argv)
    if a.cmd == "dfu" and not a.confirm:
        p.error("进入 DFU 会重启键盘。确认后使用 dfu --confirm；当前未发送命令。")
    hid, rows = devices()
    if a.cmd == "list":
        found = [dict(product=r["product_string"], serial=r.get("serial_number")) for r in rows]
        if a.json:
            print(json.dumps(found))
        else:
            print(f"找到 {len(found)} 个 R3 调试接口")
            for r in found:
                print(r["product"], r["serial"])
        return
    path = select(rows, a.serial)
    dev = hid.device()
    dev.open_path(path)
    try:
        seq = os.urandom(1)[0]
        if a.cmd == "dfu":  # Confirm a live R3 protocol peer before requesting reset.
            exchange(dev, packet("status", seq))
            seq = (seq + 1) & 255
        while True:
            state = exchange(dev, packet(a.cmd, seq, getattr(a, "mode", None)))
            if a.cmd == "dfu":
                print(
                    '{"dfu_requested":true}'
                    if a.json
                    else "设备已应答。请在 CubeProgrammer 检查 USB DFU 枚举；尚未烧写。"
                )
            else:
                show(state, a.json)
            if a.cmd != "watch":
                break
            seq = (seq + 1) & 255
            time.sleep(1)
    finally:
        dev.close()


if __name__ == "__main__":
    try:
        main()
    except KeyboardInterrupt:
        pass
    except (OSError, RuntimeError, ValueError) as exc:
        sys.exit(str(exc))

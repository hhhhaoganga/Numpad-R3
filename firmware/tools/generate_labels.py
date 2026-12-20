from pathlib import Path
from PIL import ImageFont, ImageDraw, Image

base = Path(__file__).resolve().parents[1]
labels = (
    [
        ("NUM", "NUM", 13),
        ("DIV", "/", 21),
        ("TIMES", "×", 24),
        ("MINUS", "−", 24),
        ("PLUS", "+", 23),
        ("DOT", ".", 21),
        ("ENT", "ENT", 14),
    ]
    + [(str(i), str(i), 20) for i in range(10)]
    + [
        ("CAL_TITLE", "触控校准", 18),
        ("P1", "1 / 3", 14),
        ("P2", "2 / 3", 14),
        ("P3", "3 / 3", 14),
        ("TARGET", "按住十字中心", 21),
        ("RETRY", "请重新点十字", 19),
        ("RELEASE", "十字移动后松手", 15),
        ("TITLE", "计算器", 20),
        ("TAG", "RGB 17", 14),
        ("PLAY", "预览中", 14),
        ("ERR", "灯异常", 14),
        ("CLEAR", "清空", 17),
        ("RUN", "流水", 17),
        ("CAL", "校准", 17),
    ]
)
labels += [
    ("HOME", "控制台", 20),
    ("BACK", "返回", 15),
    ("FX", "经典灯效", 19),
    ("CALCULATOR", "计算器", 18),
    ("PC", "电脑状态", 18),
    ("PET", "像素桌宠", 18),
    ("CREST", "学院院徽", 18),
    ("SET", "重新校准", 17),
    ("READY", "触控已校准", 13),
    ("VOL", "临时校准", 13),
    ("A0", "彩虹波浪", 20),
    ("A1", "旋转光谱", 20),
    ("A2", "柔光呼吸", 20),
    ("A3", "繁星闪烁", 20),
    ("A4", "往返扫描", 20),
    ("A5", "按键涟漪", 20),
    ("A6", "光雨下落", 20),
    ("A7", "全键常亮", 20),
    ("SLOW", "慢速", 15),
    ("MID", "中速", 15),
    ("FAST", "快速", 15),
    ("DIM", "微光", 15),
    ("BRIGHT", "柔光", 15),
    ("MAX", "明亮", 15),
    ("STOP", "关灯", 16),
    ("ON", "开灯", 16),
    ("COLOR", "换色", 16),
    ("DEMO", "轮播", 16),
    ("TAP", "点键位激发涟漪", 14),
    ("SPEED", "速度", 15),
    ("LUM", "亮度", 15),
    ("CPU", "CPU", 17),
    ("GPU", "GPU", 17),
    ("RAM", "RAM", 17),
    ("MARK", "电子学院", 21),
    ("MARK2", "NUMPAD   /   R3", 13),
    ("GO", "开始", 17),
    ("PAUSE", "暂停", 17),
    ("NEW", "重开", 17),
    ("ROT", "交换", 16),
    ("DROP", "落下", 16),
    ("POINT", "得分", 15),
    ("END", "本局结束", 16),
    ("ARL", "‹", 26),
    ("ARR", "›", 26),
    ("PERCENT", "%", 15),
    ("COLON", ":", 22),
    ("R3", "R3", 16),
    ("LIGHT", "灯效", 15),
    ("TITLE2", "NUMPAD", 21),
    ("USB", "USB", 12),
    ("RGB", "RGB", 12),
    ("MODE", "调色", 15),
    ("TRY", "点按键位试试", 15),
]
labels += [
    ("DEL", "退格", 17),
    ("PM", "±", 25),
    ("EQUAL", "ENTER   =", 19),
    ("LOCAL", "本机计算", 14),
    ("ZERO_ERR", "不能除以零", 23),
    ("RANGE_ERR", "超出范围", 23),
    ("EQ", "=", 19),
    ("DIVIDE", "÷", 23),
]
labels += [("BIG" + str(i), str(i), 44) for i in range(10)] + [("BIGDOT", ".", 44), ("BIGSIGN", "−", 37)]
labels += [("TINY" + str(i), str(i), 15) for i in range(10)] + [("TINYDOT", ".", 15), ("TINYSIGN", "−", 15)]
labels += [("PAL" + str(i), n, 17) for i, n in enumerate(["DeepSeek", "GPT", "Claude", "Gemini"])]
labels += [
    ("LENS0", "全身", 12),
    ("LENS1", "近景", 12),
    ("FEED", "喂食", 16),
    ("WATER", "喂水", 16),
    ("PAT", "摸摸", 16),
    ("FOOD", "饱腹", 13),
    ("DRINK", "水分", 13),
    ("GROW", "成长", 13),
    ("MAXLV", "MAX", 12),
    ("LEVEL", "LV.", 13),
]
labels += [
    ("MOOD" + str(i), n, 12)
    for i, n in enumerate(
        [
            "好开心",
            "好吃！",
            "咕噜…",
            "喜欢！",
            "吃饱啦",
            "不渴啦",
            "睡着了",
            "饿啦",
            "口渴啦",
            "长大啦",
            "早安",
            "晚安",
        ]
    )
]
s = [
    "#pragma once",
    "typedef struct {unsigned char w,h; const unsigned char *p;} Glyph;",
    "enum {" + ", ".join("L_" + n for n, _, _ in labels) + "};",
    "extern const Glyph font[];",
    "#ifdef R3_FONT_DATA",
    "const Glyph font[]={",
]
for n, txt, h in labels:
    f = ImageFont.truetype("C:/Windows/Fonts/msyhbd.ttc", h)
    img = Image.new("L", (230, 53))
    ImageDraw.Draw(img).text((4, 3), txt, font=f, fill=255)
    img = img.crop(img.getbbox())
    w, h = img.size
    bits = "".join(
        "1" if p >= 110 else "0"
        for p in (img.get_flattened_data() if hasattr(img, "get_flattened_data") else img.getdata())
    )
    bits += "0" * (-len(bits) % 8)
    data = bytes(int(bits[i : i + 8], 2) for i in range(0, len(bits), 8))
    s.append("    {%d,%d,(const unsigned char[]){%s}}," % (w, h, ",".join(map(str, data))))
    if n == "TITLE" or n == "CAL_TITLE":
        print(n, w, h)
s.extend(["};", "#endif"])
(base / "App/pad_font.h").write_text("\n".join(s) + "\n", encoding="ascii")

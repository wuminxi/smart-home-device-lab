"""生成一张演示用的户型图（课程材料里当"用户自己导入的户型图"样板）。

纯代码绘制，避免用外部图片版权问题；尺寸 1600x1100，白色底 + 房间分区线。
用法：python tools/make_demo_floorplan.py docs/screenshots/demo-floorplan.png
"""
import sys

from PIL import Image, ImageDraw, ImageFont

W, H = 1600, 1100

# 房间：名称 + 矩形（x, y, w, h）
ROOMS = [
    ("玄关", (40, 40, 260, 200)),
    ("客厅", (320, 40, 620, 480)),
    ("餐厅", (960, 40, 300, 260)),
    ("厨房", (1280, 40, 280, 380)),
    ("阳台", (40, 260, 260, 420)),
    ("主卧", (960, 320, 340, 420)),
    ("主卫", (1320, 440, 240, 300)),
    ("次卧", (40, 700, 400, 360)),
    ("次卧二", (460, 700, 400, 360)),
    ("书房", (880, 760, 360, 300)),
]

FONT_CANDIDATES = [
    r"C:\Windows\Fonts\msyh.ttc",
    r"C:\Windows\Fonts\msyhbd.ttc",
    r"C:\Windows\Fonts\simhei.ttf",
]


def load_font(size):
    for path in FONT_CANDIDATES:
        try:
            return ImageFont.truetype(path, size)
        except OSError:
            continue
    return ImageFont.load_default()


def main():
    out = sys.argv[1]
    img = Image.new("RGB", (W, H), "white")
    draw = ImageDraw.Draw(img)

    title_font = load_font(34)
    room_font = load_font(40)
    size_font = load_font(24)

    for name, (x, y, w, h) in ROOMS:
        draw.rectangle([x, y, x + w, y + h], outline=(90, 100, 115), width=4)
        draw.text((x + 18, y + 14), name, font=room_font, fill=(35, 40, 48))
        draw.text((x + 20, y + 66), f"{w} x {h}", font=size_font, fill=(140, 148, 158))

    img.save(out)
    print("ok:", out, img.size)


if __name__ == "__main__":
    main()

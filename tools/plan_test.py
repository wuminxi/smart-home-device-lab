#!/usr/bin/env python3
"""户型看板交互取证脚本：把监控端窗口置顶后，按截图坐标点击/拖动卡片。

用法：
    python tools/plan_test.py click  X Y  out.png
    python tools/plan_test.py drag   X Y  DX DY out.png
坐标 (X, Y) 是 windows 截图里的像素位置（截图与窗口 1:1）。
"""
import ctypes
import sys
import time

from PIL import ImageGrab

user32 = ctypes.windll.user32
user32.SetProcessDPIAware()

TITLE = "智能家居设备监控调试台"


class RECT(ctypes.Structure):
    _fields_ = [("left", ctypes.c_long), ("top", ctypes.c_long),
                ("right", ctypes.c_long), ("bottom", ctypes.c_long)]


def find_window(title_part):
    found = []

    def enum_cb(hwnd, _):
        if not user32.IsWindowVisible(hwnd):
            return True
        n = user32.GetWindowTextLengthW(hwnd)
        if n:
            buf = ctypes.create_unicode_buffer(n + 1)
            user32.GetWindowTextW(hwnd, buf, n + 1)
            if title_part in buf.value:
                found.append(hwnd)
        return True

    proto = ctypes.WINFUNCTYPE(ctypes.c_bool, ctypes.c_void_p, ctypes.c_void_p)
    user32.EnumWindows(proto(enum_cb), 0)
    return found[0] if found else None


def grab(hwnd, out, clip_bottom=40):
    rect = RECT()
    user32.GetWindowRect(hwnd, ctypes.byref(rect))
    box = (rect.left, rect.top, rect.right, rect.bottom)
    img = ImageGrab.grab(bbox=box, all_screens=True)
    if clip_bottom and img.height > clip_bottom:
        img = img.crop((0, 0, img.width, img.height - clip_bottom))
    img.save(out)
    return rect, img.size


def main():
    action, x, y = sys.argv[1], int(sys.argv[2]), int(sys.argv[3])
    out = sys.argv[-1]
    hwnd = None
    for _ in range(20):
        hwnd = find_window(TITLE)
        if hwnd:
            break
        time.sleep(0.5)
    if not hwnd:
        print("FAIL: 找不到窗口")
        return 1

    user32.ShowWindow(hwnd, 3)
    user32.SetForegroundWindow(hwnd)
    time.sleep(1.0)

    rect, _ = grab(hwnd, out)
    px, py = rect.left + x, rect.top + y

    # 窗口刚被激活时，Windows 会把第一次点击吞掉，所以先点一下标题栏再点目标
    user32.SetCursorPos(rect.left + 500, rect.top + 14)
    time.sleep(0.15)
    user32.mouse_event(2, 0, 0, 0, 0)
    time.sleep(0.06)
    user32.mouse_event(4, 0, 0, 0, 0)
    time.sleep(0.5)

    user32.SetCursorPos(px, py)
    time.sleep(0.2)
    user32.mouse_event(2, 0, 0, 0, 0)
    time.sleep(0.08)

    if action == "drag":
        dx, dy = int(sys.argv[4]), int(sys.argv[5])
        out = sys.argv[6]
        for i in range(1, 13):
            user32.SetCursorPos(px + dx * i // 12, py + dy * i // 12)
            time.sleep(0.03)
    time.sleep(0.05)
    user32.mouse_event(4, 0, 0, 0, 0)
    time.sleep(1.6)

    grab(hwnd, out)
    print(f"OK: click=({x},{y}) -> {out}")
    return 0


if __name__ == "__main__":
    sys.exit(main())

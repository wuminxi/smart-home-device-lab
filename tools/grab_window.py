#!/usr/bin/env python3
"""按窗口标题截取程序窗口（材料取证用）。

sim.exe 自带的 --shot 参数依赖 Qt 自渲染，某些会话下 grab 拿不到像素；
这里改用 Win32 找到窗口矩形后整屏抓图再裁剪，稳一些。

用法：python tools/grab_window.py "窗口标题" 输出.png
"""
import ctypes
import sys
import time

from PIL import ImageGrab

user32 = ctypes.windll.user32
user32.SetProcessDPIAware()


def find_window(title_part):
    hwnds = []

    def enum_cb(hwnd, _):
        if not user32.IsWindowVisible(hwnd):
            return True
        length = user32.GetWindowTextLengthW(hwnd)
        if length == 0:
            return True
        buf = ctypes.create_unicode_buffer(length + 1)
        user32.GetWindowTextW(hwnd, buf, length + 1)
        if title_part in buf.value:
            hwnds.append(hwnd)
        return True

    proto = ctypes.WINFUNCTYPE(ctypes.c_bool, ctypes.c_void_p, ctypes.c_void_p)
    user32.EnumWindows(proto(enum_cb), 0)
    return hwnds[0] if hwnds else None


class RECT(ctypes.Structure):
    _fields_ = [("left", ctypes.c_long), ("top", ctypes.c_long),
                ("right", ctypes.c_long), ("bottom", ctypes.c_long)]


def main():
    title, out = sys.argv[1], sys.argv[2]
    hwnd = None
    for _ in range(20):
        hwnd = find_window(title)
        if hwnd:
            break
        time.sleep(0.5)
    if not hwnd:
        print("FAIL: 找不到窗口", title)
        return 1

    # 先最大化再抓，避免窗口边缘露出桌面背景、也避开自定义阴影被裁掉
    user32.ShowWindow(hwnd, 3)  # SW_MAXIMIZE
    user32.SetForegroundWindow(hwnd)
    time.sleep(1.2)
    rect = RECT()
    user32.GetWindowRect(hwnd, ctypes.byref(rect))
    box = (rect.left, rect.top, rect.right, rect.bottom)
    img = ImageGrab.grab(bbox=box, all_screens=True)
    img.save(out)
    print(f"OK: {out} {img.size}")
    return 0


if __name__ == "__main__":
    sys.exit(main())

import io, os, urllib.request
from PIL import Image

root = r"C:\Users\WUMINGXI\Doubao\chats\2026-11-30\new-chat-1\SmartHomeDeviceLab"
assets = os.path.join(root, "assets", "ui")
proxy = urllib.request.ProxyHandler({"http": "http://127.0.0.1:7890",
                                     "https": "http://127.0.0.1:7890"})
opener = urllib.request.build_opener(proxy)

def fetch(url):
    req = urllib.request.Request(url, headers={"User-Agent": "Mozilla/5.0"})
    return Image.open(io.BytesIO(opener.open(req, timeout=60).read()))

banner = fetch("https://aka.doubaocdn.com/s/0hUwWs5fOI").convert("RGB")
banner = banner.resize((1600, 400), Image.LANCZOS)
banner.save(os.path.join(assets, "home-banner.jpg"), quality=86, optimize=True)

cat = fetch("https://aka.doubaocdn.com/s/gKgs2qfOEk").convert("RGBA")
alpha = cat.split()[3]
box = alpha.getbbox()
cat = cat.crop(box)
w, h = cat.size
side = max(w, h)
canvas = Image.new("RGBA", (side, side), (0, 0, 0, 0))
canvas.paste(cat, ((side - w) // 2, (side - h) // 2), cat)
canvas = canvas.resize((384, 384), Image.LANCZOS)
canvas.save(os.path.join(assets, "empty-cat.png"), optimize=True)

for name in ("home-banner.jpg", "empty-cat.png"):
    p = os.path.join(assets, name)
    print(name, os.path.getsize(p) // 1024, "KB", Image.open(p).size)

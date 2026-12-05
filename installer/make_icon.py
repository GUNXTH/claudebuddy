"""สร้างไอคอน ClaudeBuddy (รูปน้องพิกเซล) เป็น claudebuddy.ico"""
import os
from PIL import Image, ImageDraw

CLAY = (212, 130, 95, 255)
OUTLINE = (12, 10, 10, 255)
EYE = (0, 0, 0, 255)
BG = (34, 52, 84, 255)

# กริด 16x10 แบบเดียวกับบนจอ
def cells():
    body = set()
    for r in range(8):
        for c in range(2, 14):
            body.add((c, r))
    for r in (4, 5):
        for c in (0, 1, 14, 15):
            body.add((c, r))
    for r in (8, 9):
        for c in (3, 5, 10, 12):
            body.add((c, r))
    return body


def render(size):
    img = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    d.ellipse([0, 0, size - 1, size - 1], fill=BG)
    cell = size * 0.78 / 16
    ox = (size - 16 * cell) / 2
    oy = (size - 10 * cell) / 2 + cell * 0.3
    b = max(1, size // 64)
    body = cells()
    for (c, r) in body:
        x, y = ox + c * cell, oy + r * cell
        d.rectangle([x - b, y - b, x + cell + b, y + cell + b], fill=OUTLINE)
    for (c, r) in body:
        x, y = ox + c * cell, oy + r * cell
        d.rectangle([x, y, x + cell, y + cell], fill=CLAY)
    for c in (4, 11):
        x, y = ox + c * cell, oy + 2 * cell
        d.rectangle([x, y, x + cell, y + 2 * cell], fill=EYE)
    return img


out = os.path.join(os.path.dirname(os.path.abspath(__file__)), "claudebuddy.ico")
big = render(256)
big.save(out, sizes=[(16, 16), (24, 24), (32, 32), (48, 48), (64, 64), (128, 128), (256, 256)])
big.save(out.replace(".ico", ".png"))
print("wrote", out)

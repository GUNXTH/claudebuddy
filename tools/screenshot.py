"""
screenshot.py - ถ่ายภาพหน้าจอจริงจากบอร์ด ClaudeBuddy ผ่าน USB (ใช้ทำรูปใน README)

บอร์ดต้องใช้เฟิร์มแวร์ที่มีคำสั่ง SHOT (เวอร์ชันใน repo นี้)
ปิด ClaudeBuddy.exe ก่อน (พอร์ตจะว่าง) แล้วรัน:
    python tools/screenshot.py --out docs/images

สคริปต์จะส่ง "ข้อมูลตัวอย่าง" ไปให้บอร์ด (ไม่ใช่ข้อมูลจริงของเครื่อง) แล้วสลับหน้าไปถ่ายทีละหน้า
"""
import argparse
import os
import re
import time

import serial
from serial.tools import list_ports
from PIL import Image, ImageDraw

# บอร์ดบอกขนาดภาพมาเอง: "SHOT240" = จอกลม 240x240, "SHOT172x320" = จอเหลี่ยม
SHOT_RE = re.compile(rb"SHOT(\d+)(?:x(\d+))?\n")

# ---------- ข้อมูลตัวอย่าง ----------
HIST = "H|Su,8200000|Mo,15400000|Tu,9800000|We,21300000|Th,17600000|Fr,26100000|Sa,12340000\n"
WX = {
    "rain":   "W|rain|Light rain|29|33|82|9|80|31|25|21|1|Bangkok\n",
    "clear":  "W|clear|Clear sky|34|39|55|6|10|35|26|18|1|Bangkok\n",
    "night":  "W|clear|Clear sky|27|29|70|4|10|33|25|30|0|Bangkok\n",
    "cloudy": "W|cloudy|Overcast|31|35|65|8|40|33|26|42|1|Bangkok\n",
}


def S(state, label="my-project", tok="12.34M", cpu=23, ram=48, clock="14:30"):
    return f"S|{state}|{cpu}|{ram}|{clock}|{tok}|{label}|128|2|61|1.2MB|86KB|3h12m\n"


def D(date):
    y, m, d = date.split("-")
    return f"D|{y}|{m}|{d}\n"


# ACT ids ตาม enum Act ใน pose.h
ACT = {"heart": 1, "surprise": 2, "giggle": 3, "wave": 4, "dizzy": 5, "hugburst": 6, "eat": 7,
       "dance": 11, "love": 15}


class Board:
    def __init__(self, port):
        self.ser = serial.Serial(port, 115200, timeout=0.2)
        self.state = S("idle")
        time.sleep(0.5)

    def send(self, *lines):
        for ln in lines:
            if ln.startswith("S|"):
                self.state = ln
            self.ser.write(ln.encode("ascii"))
        self.ser.flush()

    def keepalive(self):
        self.send(self.state)

    def shot(self):
        self.ser.reset_input_buffer()
        self.send(self.state, "SHOT\n")
        buf = b""
        t0 = time.time()
        while not SHOT_RE.search(buf):
            buf += self.ser.read(4096)
            if time.time() - t0 > 6:
                raise TimeoutError("board did not answer SHOT (old firmware?)")
            buf = buf[-64:] if not SHOT_RE.search(buf) else buf
        m = SHOT_RE.search(buf)
        w = int(m[1])
        h = int(m[2] or w)
        nbytes = w * h * 2
        data = buf[m.end():]
        while len(data) < nbytes:
            chunk = self.ser.read(nbytes - len(data))
            if not chunk and time.time() - t0 > 10:
                raise TimeoutError("incomplete frame")
            data += chunk
        return to_image(data[:nbytes], w, h)


def to_image(raw, W, H):
    try:
        import numpy as np
        a = np.frombuffer(raw, dtype="<u2").reshape(H, W)
        r = ((a >> 11) & 0x1F) * 255 // 31
        g = ((a >> 5) & 0x3F) * 255 // 63
        b = (a & 0x1F) * 255 // 31
        img = Image.fromarray(np.dstack([r, g, b]).astype("uint8"), "RGB")
    except ImportError:
        px = []
        for i in range(0, len(raw), 2):
            v = raw[i] | (raw[i + 1] << 8)
            px.append((((v >> 11) & 31) * 255 // 31, ((v >> 5) & 63) * 255 // 63, (v & 31) * 255 // 31))
        img = Image.new("RGB", (W, H))
        img.putdata(px)
    return img


def framed(img, scale=2):
    """ทำให้ดูเหมือนจอจริง: จอกลมตัดเป็นวงกลม จอเหลี่ยมมุมโค้ง + ขอบจอสีดำ"""
    W, H = img.size
    if W != H:
        big = img.resize((W * scale, H * scale), Image.NEAREST)
        pad, r = 8 * scale, 16 * scale
        out = Image.new("RGBA", (big.width + pad * 2, big.height + pad * 2), (0, 0, 0, 0))
        ImageDraw.Draw(out).rounded_rectangle([0, 0, out.width - 1, out.height - 1], r + pad, fill=(20, 20, 22, 255))
        mask = Image.new("L", big.size, 0)
        ImageDraw.Draw(mask).rounded_rectangle([0, 0, big.width - 1, big.height - 1], r, fill=255)
        out.paste(big, (pad, pad), mask)
        return out
    big = img.resize((W * scale, H * scale), Image.NEAREST)
    pad = 10 * scale
    size = W * scale + pad * 2
    out = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    d = ImageDraw.Draw(out)
    d.ellipse([0, 0, size - 1, size - 1], fill=(20, 20, 22, 255))
    mask = Image.new("L", big.size, 0)
    ImageDraw.Draw(mask).ellipse([0, 0, big.size[0] - 1, big.size[1] - 1], fill=255)
    out.paste(big, (pad, pad), mask)
    return out


def save(img, path):
    framed(img).save(path)
    print("saved", path)


def gif(board, path, frames, scale=1):
    imgs, times = [], []
    t_prev = time.time()
    for _ in range(frames):
        im = board.shot()
        now = time.time()
        imgs.append(framed(im, scale).convert("RGBA"))
        times.append(int((now - t_prev) * 1000))
        t_prev = now
    times[0] = times[1] if len(times) > 1 else 100
    # GIF ไม่มีความโปร่งใสบางส่วน: วางบนพื้นขาวของ GitHub ไม่ได้ จึงใช้พื้นโปร่งใสแบบ 1 สี
    pal = []
    for im in imgs:
        bg = Image.new("RGBA", im.size, (255, 255, 255, 0))
        bg.alpha_composite(im)
        p = bg.convert("RGB").convert("P", palette=Image.ADAPTIVE, colors=255)
        alpha = bg.getchannel("A").point(lambda a: 255 if a < 128 else 0)
        p.paste(255, mask=alpha)
        pal.append(p)
    pal[0].save(path, save_all=True, append_images=pal[1:], duration=times, loop=0,
                transparency=255, disposal=2)
    print("saved", path, f"({len(pal)} frames)")


def find_port():
    for p in list_ports.comports():
        if p.vid == 0x303A:
            return p.device
    return None


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--port")
    ap.add_argument("--out", default="docs/images")
    args = ap.parse_args()
    os.makedirs(args.out, exist_ok=True)
    out = lambda n: os.path.join(args.out, n)

    b = Board(args.port or find_port())
    b.send(D("2026-12-05"), WX["cloudy"], HIST, S("idle"), "P|0\n")
    time.sleep(1.5)

    # --- หน้าหลัก: สถานะต่างๆ ---
    for state, label in [("idle", "my-project"), ("think", "my-project"), ("tool", "Bash"),
                         ("done", "my-project")]:
        b.send(S(state, label), "P|0\n")
        time.sleep(1.2)
        save(b.shot(), out(f"main_{state}.png"))
    b.send(S("sleep", "zzz", clock="23:10"))
    time.sleep(1.2)
    save(b.shot(), out("main_sleep.png"))

    # --- ฤดูกาล (กลางวัน) + หิ่งห้อยหน้าฝนตอนกลางคืน ---
    for name, date in [("hot", "2026-03-20"), ("rain", "2026-07-15"), ("cool", "2026-12-05")]:
        b.send(D(date), S("idle", clock="10:00"), "P|0\n")
        time.sleep(1.5)
        save(b.shot(), out(f"season_{name}.png"))
    b.send(D("2026-07-15"), S("idle", clock="20:30"))
    time.sleep(1.5)
    save(b.shot(), out("season_rain_night.png"))
    b.send(D("2026-12-05"), S("idle"))

    # --- หน้าอื่นๆ ---
    b.send("P|1\n"); time.sleep(1.0); save(b.shot(), out("page_system.png"))
    b.send("P|2\n"); time.sleep(1.0); save(b.shot(), out("page_claude.png"))
    b.send("G|1\n"); time.sleep(1.5); save(b.shot(), out("page_claude_graph.png"))
    for name in ("rain", "clear", "night"):
        clock = "21:00" if name == "night" else "14:30"
        b.send(WX[name], S("idle", clock=clock), "P|3\n")
        time.sleep(1.2)
        save(b.shot(), out(f"page_weather_{name}.png"))
    b.send(WX["cloudy"], S("idle"))

    # --- เล่นกับน้อง ---
    b.send("P|4\n"); time.sleep(1.0)
    b.send("BALL\n"); time.sleep(0.7)
    save(b.shot(), out("page_play.png"))
    gif(b, out("play.gif"), 30)

    # --- ปฏิกิริยา (หน้าหลัก) ---
    b.send("P|0\n", S("idle")); time.sleep(1.0)
    for name in ("heart", "giggle", "dizzy", "dance"):
        b.send(f"ACT|{ACT[name]}|4000\n")
        time.sleep(0.4)
        save(b.shot(), out(f"react_{name}.png"))
    b.send(S("done")); time.sleep(0.3)
    gif(b, out("done.gif"), 20)
    b.send(S("idle"))
    frames = []
    b.send(f"ACT|{ACT['dance']}|6000\n")
    gif(b, out("dance.gif"), 20)


if __name__ == "__main__":
    main()

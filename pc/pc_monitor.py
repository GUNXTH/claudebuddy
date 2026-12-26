"""
pc_monitor.py - ส่งสถานะเครื่องและการทำงานของ Claude ไปที่จอ ClaudeBuddy (ESP32-C3 หรือ ESP32-S3)

อ่านข้อมูลจาก:
  - CPU / RAM ด้วย psutil
  - ไฟล์บันทึกเซสชันของ Claude Code (~/.claude/projects/**/*.jsonl)
    เพื่อดูว่ากำลังคิด / ใช้เครื่องมือ / เสร็จแล้ว และนับโทเค็นของวันนี้

ใช้งาน:
  python pc_monitor.py            (หาพอร์ต ESP32 ให้อัตโนมัติ)
  python pc_monitor.py --port COM15
  python pc_monitor.py --dry-run  (ไม่ส่งไปจอ แค่พิมพ์ข้อความออกมา)
"""

import argparse
import ctypes
import datetime as dt
import glob
import json
import os
import re
import subprocess
import sys
import threading
import time
import urllib.request

import psutil
import serial
from serial.tools import list_ports

PROJECTS = os.path.join(os.path.expanduser("~"), ".claude", "projects")
ESPRESSIF_VID = 0x303A

DONE_SHOW_SEC = 45      # แสดงหน้า "เสร็จแล้ว" นานเท่าไร
TOOL_TO_WAIT_SEC = 20   # เครื่องมือค้างนานเกินนี้ = กำลังรอ (รออนุญาต หรือคำสั่งที่ใช้เวลานาน)
THINK_STALE_SEC = 300   # คิดนานเกินนี้โดยไม่มีอะไรเขียนเพิ่ม ถือว่าหยุดแล้ว
SLEEP_AFTER_SEC = 300   # ไม่มีกิจกรรมเกินนี้ = หลับ (ปรับได้ใน claudebuddy.json: sleep_after_min)

PRIORITY = {"wait": 6, "tool": 5, "think": 4, "done": 3, "idle": 2, "sleep": 1}


def parse_ts(s):
    try:
        return dt.datetime.fromisoformat(s.replace("Z", "+00:00")).timestamp()
    except Exception:
        return 0.0


def clean(s, n=24):
    s = re.sub(r"[^\x20-\x7e]", "", s or "").replace("|", "/").strip()
    return s[:n]


def fmt_tokens(n):
    if n < 1000:
        return str(n)
    if n < 1_000_000:
        return f"{n / 1000:.1f}k"
    return f"{n / 1_000_000:.2f}M"


class ClaudeTracker:
    """อ่านไฟล์ jsonl แบบต่อจากจุดเดิม (ไม่อ่านซ้ำทั้งไฟล์ทุกรอบ)"""

    def __init__(self):
        self.reset_day()

    def reset_day(self):
        self.day = dt.date.today()
        self.midnight = dt.datetime.combine(self.day, dt.time.min).timestamp()
        self.files = {}
        self.seen = set()
        self.tokens = 0
        self.messages = 0

    def scan(self):
        if dt.date.today() != self.day:
            self.reset_day()
        for path in glob.glob(os.path.join(PROJECTS, "**", "*.jsonl"), recursive=True):
            try:
                st = os.stat(path)
            except OSError:
                continue
            if st.st_mtime < self.midnight:
                continue
            info = self.files.setdefault(path, {"off": 0, "kind": None, "tool": "", "ts": 0.0, "cwd": ""})
            if st.st_size < info["off"]:
                info["off"] = 0
            if st.st_size == info["off"]:
                continue
            try:
                with open(path, "rb") as f:
                    f.seek(info["off"])
                    data = f.read()
            except OSError:
                continue
            end = data.rfind(b"\n")
            if end < 0:
                continue
            chunk = data[: end + 1]
            info["off"] += len(chunk)
            for raw in chunk.splitlines():
                self._parse(raw, info)

    def _parse(self, raw, info):
        try:
            d = json.loads(raw)
        except Exception:
            return
        typ = d.get("type")
        if typ not in ("user", "assistant") or d.get("isMeta"):
            return
        ts = parse_ts(d.get("timestamp", ""))
        msg = d.get("message") or {}
        content = msg.get("content")
        if d.get("cwd"):
            info["cwd"] = d["cwd"]

        if typ == "assistant":
            usage = msg.get("usage")
            mid = msg.get("id")
            if usage and mid and mid not in self.seen and ts >= self.midnight:
                self.seen.add(mid)
                self.messages += 1
                self.tokens += sum(
                    int(usage.get(k) or 0)
                    for k in ("input_tokens", "output_tokens",
                              "cache_creation_input_tokens", "cache_read_input_tokens")
                )
            blocks = content if isinstance(content, list) else []
            tools = [b for b in blocks if isinstance(b, dict) and b.get("type") == "tool_use"]
            if tools:
                info["kind"], info["tool"] = "tool", tools[-1].get("name", "")
            elif msg.get("stop_reason") in ("end_turn", "stop_sequence", "max_tokens"):
                info["kind"] = "done"
            else:
                info["kind"] = "think"
        else:  # user
            # ข้อความที่ระบบแทรกเข้ามา (แจ้งเตือนงานเบื้องหลัง ฯลฯ) ไม่ได้แปลว่า Claude เริ่มทำงาน
            # ถ้า Claude ตอบจริง จะมีบรรทัด assistant ตามมาเอง
            origin = d.get("origin") or {}
            if origin.get("kind") and origin.get("kind") != "human":
                return
            text = content if isinstance(content, str) else " ".join(
                b.get("text", "") for b in (content or []) if isinstance(b, dict))
            if text.lstrip().startswith(("<task-notification>", "<system-reminder>")):
                return
            if "[Request interrupted" in text:
                info["kind"] = "idle"
            else:
                info["kind"] = "think"   # คำสั่งใหม่ หรือผลลัพธ์ของเครื่องมือ -> Claude กำลังทำต่อ
        info["ts"] = ts or info["ts"]

    def status(self):
        now = time.time()
        best, best_label, last_activity = "sleep", "", 0.0
        active = 0
        for info in self.files.values():
            kind, ts = info["kind"], info["ts"]
            if not kind:
                continue
            age = now - ts
            if age < SLEEP_AFTER_SEC:
                active += 1
            last_activity = max(last_activity, ts)
            project = clean(os.path.basename(info["cwd"].rstrip("\\/")))
            if kind == "tool":
                if age < TOOL_TO_WAIT_SEC:
                    s, lab = "tool", info["tool"]
                elif age < 1800:
                    s, lab = "wait", info["tool"]
                else:
                    s, lab = "idle", project
            elif kind == "think":
                s, lab = ("think", project) if age < THINK_STALE_SEC else ("idle", project)
            elif kind == "done":
                s, lab = ("done", project) if age < DONE_SHOW_SEC else ("idle", project)
            else:
                s, lab = "idle", project
            if s == "idle" and age > SLEEP_AFTER_SEC:
                s = "sleep"
            if PRIORITY[s] > PRIORITY[best]:
                best, best_label = s, lab
        if best == "sleep":
            best_label = "zzz"
        return best, clean(best_label), fmt_tokens(self.tokens), self.messages, active


class TokenHistory(threading.Thread):
    """นับโทเค็นรายวันย้อนหลัง (ไม่รวมวันนี้ ซึ่ง ClaudeTracker นับสดอยู่แล้ว)
    สแกนครั้งเดียวตอนเริ่ม และสแกนใหม่เมื่อขึ้นวันใหม่"""

    def __init__(self, days=7):
        super().__init__(daemon=True)
        self.days = days
        self.past = {}
        self.day = None
        self.ready = False

    def scan(self):
        today = dt.date.today()
        start = today - dt.timedelta(days=self.days - 1)
        start_ts = dt.datetime.combine(start, dt.time.min).timestamp()
        midnight = dt.datetime.combine(today, dt.time.min).timestamp()
        totals, seen = {}, set()
        for path in glob.glob(os.path.join(PROJECTS, "**", "*.jsonl"), recursive=True):
            try:
                if os.stat(path).st_mtime < start_ts:
                    continue
                with open(path, "rb") as f:
                    for raw in f:
                        if b'"usage"' not in raw or b'"assistant"' not in raw:
                            continue
                        try:
                            d = json.loads(raw)
                        except Exception:
                            continue
                        if d.get("type") != "assistant":
                            continue
                        ts = parse_ts(d.get("timestamp", ""))
                        if ts < start_ts or ts >= midnight:
                            continue
                        msg = d.get("message") or {}
                        usage, mid = msg.get("usage"), msg.get("id")
                        if not usage or not mid or mid in seen:
                            continue
                        seen.add(mid)
                        day = dt.date.fromtimestamp(ts)
                        totals[day] = totals.get(day, 0) + sum(
                            int(usage.get(k) or 0)
                            for k in ("input_tokens", "output_tokens",
                                      "cache_creation_input_tokens", "cache_read_input_tokens"))
            except OSError:
                continue
        self.past, self.day, self.ready = totals, today, True

    def run(self):
        while True:
            if self.day != dt.date.today():
                try:
                    t0 = time.time()
                    self.scan()
                    print(f"token history ready ({time.time() - t0:.1f}s)", flush=True)
                except Exception as e:
                    print(f"token history failed: {e}", flush=True)
            time.sleep(60)

    def line(self, today_tokens):
        today = dt.date.today()
        parts = []
        for i in range(self.days - 1, -1, -1):
            d = today - dt.timedelta(days=i)
            v = today_tokens if i == 0 else self.past.get(d, 0)
            parts.append(f"{d.strftime('%a')[:2]},{v}")
        return "H|" + "|".join(parts) + "\n"


def fmt_rate(bps):
    if bps < 1024:
        return f"{bps:.0f}B"
    if bps < 1024 * 1024:
        return f"{bps / 1024:.0f}KB"
    return f"{bps / 1024 / 1024:.1f}MB"


def fmt_uptime():
    sec = int(time.time() - psutil.boot_time())
    d, sec = divmod(sec, 86400)
    h, sec = divmod(sec, 3600)
    m = sec // 60
    return f"{d}d{h}h" if d else f"{h}h{m:02d}m"


class NetRate:
    def __init__(self):
        c = psutil.net_io_counters()
        self.t, self.rx, self.tx = time.time(), c.bytes_recv, c.bytes_sent
        self.down = self.up = 0.0

    def update(self):
        c = psutil.net_io_counters()
        now = time.time()
        dt_ = max(now - self.t, 0.1)
        self.down = (c.bytes_recv - self.rx) / dt_
        self.up = (c.bytes_sent - self.tx) / dt_
        self.t, self.rx, self.tx = now, c.bytes_recv, c.bytes_sent


# ---------- สภาพอากาศ (Open-Meteo, ไม่ต้องใช้ API key) ----------
WMO = {
    0: ("clear", "Clear sky"), 1: ("clear", "Mostly clear"), 2: ("partly", "Partly cloudy"),
    3: ("cloudy", "Overcast"), 45: ("fog", "Fog"), 48: ("fog", "Fog"),
    51: ("rain", "Light drizzle"), 53: ("rain", "Drizzle"), 55: ("rain", "Heavy drizzle"),
    56: ("rain", "Freezing drizzle"), 57: ("rain", "Freezing drizzle"),
    61: ("rain", "Light rain"), 63: ("rain", "Rain"), 65: ("rain", "Heavy rain"),
    66: ("rain", "Freezing rain"), 67: ("rain", "Freezing rain"),
    71: ("rain", "Snow"), 73: ("rain", "Snow"), 75: ("rain", "Snow"), 77: ("rain", "Snow"),
    80: ("rain", "Light showers"), 81: ("rain", "Showers"), 82: ("rain", "Heavy showers"),
    95: ("storm", "Thunderstorm"), 96: ("storm", "Storm + hail"), 99: ("storm", "Storm + hail"),
}


RAIN_MIN_MM = 0.1   # ฝนน้อยกว่านี้ (ใน 15 นาที) ถือว่าไม่ได้ตก


class Weather(threading.Thread):
    def __init__(self, lat, lon, city, every_sec=600):
        super().__init__(daemon=True)
        self.lat, self.lon, self.city, self.every = lat, lon, clean(city, 14), every_sec
        self.line = None

    def _get(self, url):
        req = urllib.request.Request(url, headers={"User-Agent": "claudebuddy-monitor"})
        with urllib.request.urlopen(req, timeout=15) as r:
            return json.load(r)

    def fetch(self):
        q = f"latitude={self.lat}&longitude={self.lon}"
        w = self._get(
            "https://api.open-meteo.com/v1/forecast?" + q +
            "&current=temperature_2m,relative_humidity_2m,apparent_temperature,weather_code,wind_speed_10m,is_day"
            ",precipitation,cloud_cover"
            "&daily=temperature_2m_max,temperature_2m_min,precipitation_probability_max"
            "&timezone=auto&forecast_days=1")
        cur, day = w["current"], w["daily"]
        try:
            aq = self._get("https://air-quality-api.open-meteo.com/v1/air-quality?" + q + "&current=pm2_5")
            pm = round(aq["current"]["pm2_5"])
        except Exception:
            pm = -1
        cat, desc = WMO.get(int(cur["weather_code"]), ("cloudy", "Unknown"))
        # แบบจำลองบางครั้งจัดฝนจิ๋วมากๆ (เช่น 0.03 มม.) เป็น "ฝนปรอย" ทั้งที่จริงไม่มีฝน
        # จึงแสดงฝน/พายุเฉพาะเมื่อปริมาณฝนถึงเกณฑ์ ไม่อย่างนั้นใช้ปริมาณเมฆแทน
        precip = float(cur.get("precipitation") or 0)
        if cat in ("rain", "storm") and precip < RAIN_MIN_MM:
            if float(cur.get("cloud_cover") or 0) >= 70:
                cat, desc = "cloudy", "Overcast"
            else:
                cat, desc = "partly", "Partly cloudy"
        rain = day.get("precipitation_probability_max", [0])[0] or 0
        self.line = (
            f"W|{cat}|{desc}|{round(cur['temperature_2m'])}|{round(cur['apparent_temperature'])}"
            f"|{round(cur['relative_humidity_2m'])}|{round(cur['wind_speed_10m'])}|{rain}"
            f"|{round(day['temperature_2m_max'][0])}|{round(day['temperature_2m_min'][0])}"
            f"|{pm}|{int(cur['is_day'])}|{self.city}\n")
        print(f"{time.strftime('%H:%M:%S')} weather: {self.line.strip()}", flush=True)

    def run(self):
        while True:
            try:
                self.fetch()
                time.sleep(self.every)
            except Exception as e:
                print(f"weather fetch failed: {e}", flush=True)
                time.sleep(60)


# ---------- แท็บ Chat / Cowork ในแอป Claude Desktop ----------
class ChatWatcher(threading.Thread):
    """ดูว่าในหน้าต่างแอป Claude มีปุ่ม Stop หรือไม่ (มี = Claude กำลังตอบ)
    อ่านผ่าน Windows UI Automation แบบเดียวกับโปรแกรมอ่านหน้าจอ ไม่แก้ไขอะไรในแอป"""

    STOP_NAMES = ("Stop", "Stop response", "Stop generating", "หยุด", "หยุดตอบ", "หยุดการตอบ")

    def __init__(self):
        super().__init__(daemon=True)
        self.generating = False
        self.last_active = 0.0      # เวลาล่าสุดที่เห็นว่ากำลังตอบ
        self.last_end = 0.0         # เวลาที่ตอบเสร็จล่าสุด
        self.available = None

    def _claude_pids(self):
        pids = set()
        for p in psutil.process_iter(["name"]):
            if (p.info.get("name") or "").lower() == "claude.exe":
                pids.add(p.pid)
        return pids

    def run(self):
        try:
            import comtypes
            import comtypes.client
            comtypes.CoInitialize()
            comtypes.client.GetModule("UIAutomationCore.dll")
            from comtypes.gen import UIAutomationClient as UIA
            ua = comtypes.client.CreateObject(UIA.CUIAutomation, interface=UIA.IUIAutomation)
        except Exception as e:
            self.available = False
            print(f"chat tab detection unavailable: {e}", flush=True)
            return

        btn = ua.CreatePropertyCondition(UIA.UIA_ControlTypePropertyId, UIA.UIA_ButtonControlTypeId)
        names = None
        for n in self.STOP_NAMES:
            c = ua.CreatePropertyCondition(UIA.UIA_NamePropertyId, n)
            names = c if names is None else ua.CreateOrCondition(names, c)
        stop_cond = ua.CreateAndCondition(btn, names)
        win_cond = ua.CreatePropertyCondition(UIA.UIA_ControlTypePropertyId, UIA.UIA_WindowControlTypeId)
        root = ua.GetRootElement()
        self.available = True

        pids, pids_at = set(), 0.0
        while True:
            try:
                now = time.time()
                if now - pids_at > 10:
                    pids, pids_at = self._claude_pids(), now
                found = False
                if pids:
                    wins = root.FindAll(UIA.TreeScope_Children, win_cond)
                    for i in range(wins.Length):
                        w = wins.GetElement(i)
                        if w.CurrentProcessId in pids and w.FindFirst(UIA.TreeScope_Descendants, stop_cond):
                            found = True
                            break
                if found:
                    self.last_active = now
                elif self.generating:
                    self.last_end = now
                self.generating = found
            except Exception:
                self.generating = False
            time.sleep(1)

    def status(self):
        """คืน (state, label) หรือ None ถ้าไม่มีอะไรจากแท็บ Chat"""
        now = time.time()
        if self.generating:
            return "think", "Claude app"
        if self.last_end and now - self.last_end < DONE_SHOW_SEC:
            return "done", "Claude app"
        if self.last_active and now - self.last_active < SLEEP_AFTER_SEC:
            return "idle", "Claude app"
        return None


def merge_state(a, b):
    """เลือกสถานะที่สำคัญกว่า ระหว่าง Claude Code (a) กับแท็บ Chat (b)"""
    if b is None:
        return a
    return b if PRIORITY[b[0]] > PRIORITY[a[0]] else a


DEFAULT_CONFIG = {"city": "Bangkok", "lat": 13.7563, "lon": 100.5018, "port": "", "serial": "",
                  "sleep_after_min": 5}
FROZEN = getattr(sys, "frozen", False)
NO_WINDOW = 0x08000000


def app_dir():
    return os.path.dirname(sys.executable if FROZEN else os.path.abspath(__file__))


def resource(name):
    p = os.path.join(getattr(sys, "_MEIPASS", app_dir()), name)
    for alt in (os.path.join(app_dir(), "installer", name),            # ตอนรันเป็น .py
                os.path.join(app_dir(), "..", "installer", name)):     # โครงสร้าง repo: pc/ + installer/
        if not os.path.exists(p):
            p = alt
    return p


CONFIG_PATH = os.path.join(app_dir(), "claudebuddy.json")


def load_config():
    """อ่าน claudebuddy.json ที่อยู่ข้างไฟล์ .exe / .py (สร้างให้ถ้ายังไม่มี)"""
    path = CONFIG_PATH
    cfg = dict(DEFAULT_CONFIG)
    try:
        with open(path, encoding="utf-8") as f:
            cfg.update(json.load(f))
    except FileNotFoundError:
        try:
            with open(path, "w", encoding="utf-8") as f:
                json.dump(DEFAULT_CONFIG, f, indent=2)
        except OSError:
            pass
    except Exception as e:
        print(f"claudebuddy.json ignored: {e}")
    return cfg


# ทิศทางจอ (เฉพาะบอร์ด ESP32-S3-LCD-1.47) ตัวเลขตรงกับคำสั่ง O|n ของเฟิร์มแวร์
ROTATIONS = [(0, "แนวตั้ง"), (1, "แนวนอน แบบที่ 1"), (3, "แนวนอน แบบที่ 2 (กลับหัว)"), (2, "แนวตั้ง กลับหัว")]
ROTATION = {"want": None, "until": 0.0}      # want = None: ใช้ค่าที่บอร์ดจำไว้


def parse_rotation(v):
    return v if isinstance(v, int) and not isinstance(v, bool) and 0 <= v <= 3 else None


def save_rotation(n):
    """จำทิศทางจอไว้ใน claudebuddy.json โดยไม่แตะค่าอื่น"""
    ROTATION["want"] = n
    try:
        with open(CONFIG_PATH, encoding="utf-8") as f:
            cfg = json.load(f)
        cfg["rotation"] = n
        tmp = CONFIG_PATH + ".tmp"
        with open(tmp, "w", encoding="utf-8") as f:
            json.dump(cfg, f, indent=2, ensure_ascii=False)
        os.replace(tmp, CONFIG_PATH)
    except (OSError, ValueError) as e:
        print(f"rotation not saved: {e}", flush=True)


BOARD_SERIAL = ""      # หมายเลขบอร์ดที่ตัวติดตั้งแฟลชไว้ (claudebuddy.json: serial) ว่าง = บอร์ด ESP32 ตัวแรกที่เจอ


def find_port():
    for p in list_ports.comports():
        if p.vid != ESPRESSIF_VID:
            continue
        if not BOARD_SERIAL or (p.serial_number or "").upper() == BOARD_SERIAL:
            return p.device
    return None


# สถานะล่าสุด ให้ไอคอนที่ถาดแสดง
STATUS = {"port": None, "state": "sleep", "label": "", "tok": "0"}


def monitor_loop(args, stop):
    weather = Weather(args.lat, args.lon, args.city)
    weather.start()
    chat = ChatWatcher()
    chat.start()
    history = TokenHistory()
    history.start()
    last_hist = 0.0
    last_wx = 0.0

    tracker = ClaudeTracker()
    psutil.cpu_percent(None)
    ser = None
    last_scan = 0.0
    last_print = 0.0
    state, label, tok, msgs, active = "sleep", "", "0", 0, 0
    net = NetRate()
    sys_drive = os.environ.get("SystemDrive", "C:") + "\\"

    while not stop.is_set():
      try:
        now = time.time()
        if now - last_scan >= 1.0:
            tracker.scan()
            state, label, tok, msgs, active = tracker.status()
            state, label = merge_state((state, label), chat.status())
            net.update()
            last_scan = now
            STATUS.update(state=state, label=label, tok=tok)

        cpu = round(psutil.cpu_percent(None))
        ram = round(psutil.virtual_memory().percent)
        try:
            disk = round(psutil.disk_usage(sys_drive).percent)
        except OSError:
            disk = 0
        line = (f"S|{state}|{cpu}|{ram}|{time.strftime('%H:%M')}|{tok}|{label}"
                f"|{msgs}|{active}|{disk}|{fmt_rate(net.down)}|{fmt_rate(net.up)}|{fmt_uptime()}\n")
        if now - last_wx >= 5:                       # ส่งซ้ำทุก 5 วินาที (เผื่อบอร์ดเพิ่งรีเซ็ต)
            if weather.line:
                line += weather.line
            line += time.strftime("D|%Y|%m|%d\n")       # วันที่ ใช้เลือกฤดูกาลของพื้นหลัง
            last_wx = now
        if history.ready and now - last_hist >= 5:   # โทเค็นย้อนหลัง 7 วัน
            line += history.line(tracker.tokens)
            last_hist = now

        if args.dry_run:
            print(line, end="")
        else:
            if ser is None:
                port = args.port or find_port()
                if not port and now - last_print >= 10:
                    print("waiting for ClaudeBuddy board (plug in USB)...", flush=True)
                    last_print = now
                if port:
                    try:
                        ser = serial.Serial(port, 115200, timeout=0, write_timeout=1)
                        STATUS["port"] = port
                        ROTATION["until"] = now + 5      # ส่งซ้ำช่วงแรก เผื่อบอร์ดกำลังบูต
                        print(f"connected {port}", flush=True)
                    except serial.SerialException as e:
                        print(f"open {port} failed: {e}", flush=True)
                        ser = None
            if ser is not None:
                try:
                    if ROTATION["want"] is not None and now < ROTATION["until"]:
                        line += f"O|{ROTATION['want']}\n"
                    ser.write(line.encode("ascii", "replace"))
                    incoming = ser.read(ser.in_waiting or 0)
                    for ln in incoming.decode("ascii", "replace").splitlines():
                        if ln.startswith("EV rot ") and ln[7:].strip() in ("0", "1", "2", "3"):
                            ROTATION["until"] = 0.0      # หมุนด้วยปุ่มบนบอร์ด: จำค่าใหม่ไว้
                            save_rotation(int(ln[7:]))
                        if ln.startswith("EV "):
                            print(f"{time.strftime('%H:%M:%S')} touch: {ln[3:]}", flush=True)
                except (serial.SerialException, OSError) as e:
                    print(f"disconnected: {e}", flush=True)
                    try:
                        ser.close()
                    except Exception:
                        pass
                    ser = None
                    STATUS["port"] = None
            if now - last_print >= 60:
                print(line, end="", flush=True)
                last_print = now
      except Exception as e:                       # อย่าให้ข้อผิดพลาดครั้งเดียวทำให้โปรแกรมหยุด
        print(f"{time.strftime('%H:%M:%S')} error: {e}", flush=True)

      stop.wait(0.5 if ser or args.dry_run else 2)

    if ser is not None:
        try:
            ser.close()
        except Exception:
            pass


# ---------- ไอคอนที่ถาด (มุมขวาล่าง) ----------
STATE_TH = {"think": "กำลังคิด", "tool": "กำลังทำงาน", "wait": "รออยู่", "done": "เสร็จแล้ว",
            "idle": "ว่าง", "sleep": "หลับอยู่"}
UNINSTALLER = "Uninstall ClaudeBuddy.exe"
_mutex = None


def single_instance():
    """คืน False ถ้ามี ClaudeBuddy เปิดอยู่แล้ว"""
    global _mutex
    k32 = ctypes.windll.kernel32
    _mutex = k32.CreateMutexW(None, False, "Local\\ClaudeBuddyMonitor")
    return k32.GetLastError() != 183          # ERROR_ALREADY_EXISTS


def release_instance():
    global _mutex
    if _mutex:
        ctypes.windll.kernel32.CloseHandle(_mutex)
        _mutex = None


def setup_log():
    """โหมดถาดไม่มีหน้าต่าง: เขียนข้อความลงไฟล์ log แทน"""
    d = os.path.join(os.environ.get("LOCALAPPDATA", app_dir()), "ClaudeBuddy")
    os.makedirs(d, exist_ok=True)
    path = os.path.join(d, "log.txt")
    if os.path.exists(path) and os.path.getsize(path) > 512 * 1024:
        os.remove(path)
    f = open(path, "a", encoding="utf-8", buffering=1)
    sys.stdout = sys.stderr = f
    print(f"\n==== start {time.strftime('%Y-%m-%d %H:%M:%S')} ====")
    return path


def startup_lnk():
    return os.path.join(os.environ["APPDATA"], r"Microsoft\Windows\Start Menu\Programs\Startup", "ClaudeBuddy.lnk")


def set_autostart(on):
    lnk = startup_lnk()
    if not on:
        if os.path.exists(lnk):
            os.remove(lnk)
        return
    q = lambda s: s.replace("'", "''")
    target = sys.executable if FROZEN else os.path.abspath(__file__)
    ps = (f"$s=(New-Object -ComObject WScript.Shell).CreateShortcut('{q(lnk)}');"
          f"$s.TargetPath='{q(target)}';$s.WorkingDirectory='{q(app_dir())}';$s.Save()")
    subprocess.run(["powershell", "-NoProfile", "-ExecutionPolicy", "Bypass", "-Command", ps],
                   creationflags=NO_WINDOW)


def run_tray(args):
    import pystray
    from PIL import Image

    stop = threading.Event()
    img_on = Image.open(resource("claudebuddy.png")).convert("RGBA")
    grey = img_on.convert("LA").convert("RGBA")
    grey.putalpha(img_on.getchannel("A"))
    uninstaller = os.path.join(app_dir(), UNINSTALLER)

    def status_line():
        conn = STATUS["port"] or "ยังไม่ได้ต่อบอร์ด"
        return f"{conn}  -  Claude {STATE_TH.get(STATUS['state'], STATUS['state'])}"

    def tooltip():
        return f"ClaudeBuddy\n{status_line()}\nวันนี้ {STATUS['tok']} tokens"[:127]

    def on_settings(icon, item):
        subprocess.Popen(["notepad.exe", CONFIG_PATH])

    def on_restart(icon, item):
        stop.set()
        release_instance()
        cmd = [sys.executable] if FROZEN else [sys.executable, os.path.abspath(__file__)]
        subprocess.Popen(cmd, cwd=app_dir(), creationflags=NO_WINDOW)
        icon.stop()

    def on_autostart(icon, item):
        set_autostart(not os.path.exists(startup_lnk()))

    def on_uninstall(icon, item):
        stop.set()
        release_instance()
        subprocess.Popen([uninstaller, "--uninstall", "--dir", app_dir()], cwd=os.path.dirname(app_dir()))
        icon.stop()

    def on_quit(icon, item):
        stop.set()
        icon.stop()

    def rotation_item(n, name):
        def pick(icon, item):
            save_rotation(n)
            ROTATION["until"] = time.time() + 3
        return pystray.MenuItem(name, pick, radio=True, checked=lambda item: ROTATION["want"] == n)

    menu = pystray.Menu(
        pystray.MenuItem(lambda item: status_line(), None, enabled=False),
        pystray.Menu.SEPARATOR,
        pystray.MenuItem("การวางจอ", pystray.Menu(*[rotation_item(n, name) for n, name in ROTATIONS]),
                         visible=args.board != "c3-round128"),
        pystray.MenuItem("แก้การตั้งค่า (claudebuddy.json)", on_settings),
        pystray.MenuItem("รีสตาร์ท (ใช้ค่าที่แก้ใหม่)", on_restart),
        pystray.MenuItem("เปิดอัตโนมัติเมื่อเข้า Windows", on_autostart,
                         checked=lambda item: os.path.exists(startup_lnk())),
        pystray.Menu.SEPARATOR,
        pystray.MenuItem("ถอนการติดตั้ง ClaudeBuddy...", on_uninstall,
                         visible=os.path.exists(uninstaller)),
        pystray.MenuItem("ออก", on_quit),
    )
    icon = pystray.Icon("ClaudeBuddy", grey, "ClaudeBuddy", menu)

    def updater():
        connected = None
        while not stop.is_set():
            c = STATUS["port"] is not None
            if c != connected:
                icon.icon = img_on if c else grey
                connected = c
            icon.title = tooltip()
            try:
                icon.update_menu()
            except Exception:
                pass
            stop.wait(2)

    def setup(ic):
        ic.visible = True
        threading.Thread(target=monitor_loop, args=(args, stop), daemon=True).start()
        threading.Thread(target=updater, daemon=True).start()

    icon.run(setup=setup)
    stop.set()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--port")
    ap.add_argument("--dry-run", action="store_true")
    ap.add_argument("--console", action="store_true", help="แสดงข้อความในหน้าต่าง แทนไอคอนที่ถาด")
    cfg = load_config()
    ap.add_argument("--city", default=cfg["city"])
    ap.add_argument("--lat", type=float, default=cfg["lat"])
    ap.add_argument("--lon", type=float, default=cfg["lon"])
    args = ap.parse_args()
    args.board = cfg.get("board")
    ROTATION["want"] = parse_rotation(cfg.get("rotation"))
    tray = not (args.console or args.dry_run)

    if tray:
        setup_log()
        if not single_instance():
            ctypes.windll.user32.MessageBoxW(
                0, "ClaudeBuddy เปิดอยู่แล้ว\nดูไอคอนน้องที่มุมขวาล่างของจอ (ถ้าไม่เห็นให้กดลูกศร ^)",
                "ClaudeBuddy", 0x40)
            return

    if not args.port and cfg.get("port"):
        args.port = cfg["port"]
    global SLEEP_AFTER_SEC, BOARD_SERIAL
    BOARD_SERIAL = str(cfg.get("serial") or "").strip().upper()
    try:
        SLEEP_AFTER_SEC = max(1.0, float(cfg.get("sleep_after_min", 5))) * 60
    except (TypeError, ValueError):
        pass
    print(f"mascot sleeps after {SLEEP_AFTER_SEC / 60:g} min without Claude activity")
    print(f"ClaudeBuddy monitor - weather: {args.city} ({args.lat}, {args.lon})", flush=True)

    if tray:
        run_tray(args)
    else:
        print("press Ctrl+C to stop\n", flush=True)
        monitor_loop(args, threading.Event())


if __name__ == "__main__":
    try:
        main()
    except KeyboardInterrupt:
        pass
    except Exception as e:
        print(f"\nERROR: {e}", flush=True)
        if sys.stdout is sys.__stdout__ and sys.stdin:
            input("press Enter to exit")

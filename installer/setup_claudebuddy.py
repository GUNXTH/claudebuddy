"""
ClaudeBuddySetup - ตัวติดตั้ง/ถอนการติดตั้ง ClaudeBuddy สำหรับ Windows (ไม่ต้องใช้สิทธิ์ Administrator)

ติดตั้ง:  ดับเบิลคลิก ClaudeBuddySetup.exe
ถอน:     Settings > Apps > ClaudeBuddy > Uninstall  (หรือรัน "Uninstall ClaudeBuddy.exe" ในโฟลเดอร์ที่ติดตั้ง)

ตัวเลือกบรรทัดคำสั่ง (ใช้ทดสอบ):
  --uninstall               ถอนการติดตั้ง
  --silent                  ไม่แสดงหน้าต่าง ใช้ค่าตามตัวเลือก
  --dir PATH                โฟลเดอร์ที่จะติดตั้ง
  --city NAME               ชื่อจังหวัด (ภาษาอังกฤษ ตามรายการ CITIES)
  --board ID                c3-round128 หรือ s3-lcd147
  --rotation 0..3           ทิศทางจอของ s3-lcd147 (0/2 แนวตั้ง, 1/3 แนวนอน)
  --flash --port COMx       ลงเฟิร์มแวร์ของบอร์ดที่เลือกด้วย
  --no-startup --no-desktop --no-startmenu --no-register --no-launch
"""

import argparse
import gc
import ctypes
import json
import os
import re
import shutil
import subprocess
import sys
import threading
import time
import winreg

APP = "ClaudeBuddy"
VERSION = "1.2.0"
EXE = "ClaudeBuddy.exe"
UNINSTALLER = "Uninstall ClaudeBuddy.exe"
REG_KEY = r"Software\Microsoft\Windows\CurrentVersion\Uninstall\ClaudeBuddy"
DEFAULT_DIR = os.path.join(os.environ.get("LOCALAPPDATA", os.path.expanduser("~")), "Programs", APP)
NO_WINDOW = 0x08000000
ESPRESSIF_VID = 0x303A

# บอร์ดที่รองรับ: (id ตรงกับ BOARD_ID ใน firmware/ClaudeBuddy/board.h, ชื่อที่แสดง, ชิป)
BOARDS = [
    ("c3-round128", 'ESP32-C3 จอกลม 1.28" มีทัช (ESP32-2424S012)', "esp32c3"),
    ("s3-lcd147", 'ESP32-S3-LCD-1.47 จอเหลี่ยม 172x320 (Waveshare)', "esp32s3"),
]
ROTATABLE = ("s3-lcd147",)
# ทิศทางจอ (ตัวเลขตรงกับคำสั่ง O|n ของเฟิร์มแวร์ และเมนู "การวางจอ" ใน pc_monitor.py)
ROTATIONS = [(0, "แนวตั้ง"), (1, "แนวนอน แบบที่ 1"), (3, "แนวนอน แบบที่ 2 (กลับหัว)"), (2, "แนวตั้ง กลับหัว")]
# ไฟล์เฟิร์มแวร์ของแต่ละบอร์ด ไม่แตะช่วง nvs จึงเก็บค่าความรักของน้องไว้ได้
FLASH_FILES = [("0x0", "bootloader.bin"), ("0x8000", "partitions.bin"),
               ("0xe000", "boot_app0.bin"), ("0x10000", "app.bin")]

# (ชื่อไทย, ชื่ออังกฤษที่แสดงบนจอ, lat, lon)
CITIES = [
    ("กรุงเทพมหานคร", "Bangkok", 13.7563, 100.5018),
    ("นนทบุรี", "Nonthaburi", 13.8621, 100.5144),
    ("ปทุมธานี", "Pathum Thani", 14.0208, 100.5250),
    ("สมุทรปราการ", "Samut Prakan", 13.5991, 100.5998),
    ("นครปฐม", "Nakhon Pathom", 13.8199, 100.0621),
    ("พระนครศรีอยุธยา", "Ayutthaya", 14.3532, 100.5689),
    ("ชลบุรี", "Chon Buri", 13.3611, 100.9847),
    ("ระยอง", "Rayong", 12.6814, 101.2816),
    ("นครราชสีมา", "Korat", 14.9799, 102.0977),
    ("ขอนแก่น", "Khon Kaen", 16.4322, 102.8236),
    ("อุดรธานี", "Udon Thani", 17.4138, 102.7870),
    ("อุบลราชธานี", "Ubon", 15.2448, 104.8473),
    ("นครสวรรค์", "Nakhon Sawan", 15.7047, 100.1372),
    ("พิษณุโลก", "Phitsanulok", 16.8211, 100.2659),
    ("เชียงใหม่", "Chiang Mai", 18.7883, 98.9853),
    ("เชียงราย", "Chiang Rai", 19.9105, 99.8406),
    ("ประจวบคีรีขันธ์ (หัวหิน)", "Hua Hin", 12.5684, 99.9577),
    ("สุราษฎร์ธานี", "Surat Thani", 9.1382, 99.3215),
    ("ภูเก็ต", "Phuket", 7.8804, 98.3923),
    ("สงขลา (หาดใหญ่)", "Hat Yai", 7.0084, 100.4747),
]


def resource(name):
    base = getattr(sys, "_MEIPASS", os.path.dirname(os.path.abspath(__file__)))
    return os.path.join(base, name)


def firmware_dir(board_id):
    d = resource(os.path.join("firmware", board_id))
    if not os.path.isdir(d):                       # ตอนรันเป็น .py
        d = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "build", "firmware", board_id)
    return d


def esp_ports():
    """บอร์ด Espressif ที่เสียบอยู่: [(พอร์ต, หมายเลขบอร์ด)]"""
    from serial.tools import list_ports
    return [(p.device, (p.serial_number or "").upper())
            for p in list_ports.comports() if p.vid == ESPRESSIF_VID]


class _Capture:
    """รับข้อความจาก esptool (โปรแกรมแบบหน้าต่างไม่มี stdout)"""
    encoding = "utf-8"

    def __init__(self):
        self.text = ""

    def write(self, s):
        self.text += s
        return len(s)

    def flush(self):
        pass

    def isatty(self):
        return False


def flash_board(board_id, port, log=print):
    """ลงเฟิร์มแวร์ esptool จะหยุดเองก่อนเขียน ถ้าชิปไม่ตรงกับบอร์ดที่เลือก"""
    chip = next(b[2] for b in BOARDS if b[0] == board_id)
    argv = ["--chip", chip, "--port", port, "write-flash"]
    for addr, name in FLASH_FILES:
        path = os.path.join(firmware_dir(board_id), name)
        if not os.path.exists(path):
            raise RuntimeError(f"ไม่พบไฟล์เฟิร์มแวร์: {path}")
        argv += [addr, path]

    cap, result = _Capture(), {}

    def work():
        old = sys.stdout, sys.stderr
        sys.stdout = sys.stderr = cap
        try:
            import esptool
            esptool.main(argv)
            result["ok"] = True
        except BaseException as e:                 # รวม SystemExit จาก esptool
            result["error"] = str(e)
        finally:
            sys.stdout, sys.stderr = old
        gc.collect()                               # ถ้าล้มเหลว esptool ไม่ปิดพอร์ตเอง ต้องเก็บกวาดก่อนลองใหม่

    th = threading.Thread(target=work, daemon=True)
    th.start()
    last = None
    while th.is_alive():
        pct = re.findall(r"([\d.]+)%", cap.text)
        msg = f"กำลังลงเฟิร์มแวร์ที่ {port}... " + (f"{float(pct[-1]):.0f}%" if pct else "กำลังเชื่อมต่อ")
        if msg != last or log is not print:        # หน้าต่างต้องอัปเดตตลอด ไม่งั้นจะค้าง
            log(msg)
            last = msg
        time.sleep(0.1)

    verified = cap.text.count("Hash of data verified")
    if result.get("ok") and verified == len(FLASH_FILES):
        log("ลงเฟิร์มแวร์เสร็จแล้ว")
        return
    detail = (result.get("error") or "").strip() + "\n" + cap.text[-600:]
    if re.search(r"This chip is|Wrong .*chip|not ESP32", detail, re.I):
        raise RuntimeError(f"ชิปบนบอร์ดที่ {port} ไม่ตรงกับบอร์ดที่เลือก ยังไม่ได้เขียนอะไรลงบอร์ด\n\n{detail.strip()}")
    raise RuntimeError(f"ลงเฟิร์มแวร์ที่ {port} ไม่สำเร็จ\n"
                       "ลองปิดโปรแกรมที่ใช้พอร์ตนี้อยู่ หรือกดปุ่ม BOOT ค้างไว้ตอนเสียบสาย แล้วลองใหม่\n\n"
                       + detail.strip())


def shell_folder(csidl):
    buf = ctypes.create_unicode_buffer(260)
    ctypes.windll.shell32.SHGetFolderPathW(None, csidl, None, 0, buf)
    return buf.value


def startup_dir():   return shell_folder(7)      # CSIDL_STARTUP
def programs_dir():  return shell_folder(2)      # CSIDL_PROGRAMS (Start Menu)
def desktop_dir():   return shell_folder(0x10)   # CSIDL_DESKTOPDIRECTORY


def make_shortcut(lnk, target, workdir, minimized=False, args="", icon=None):
    q = lambda s: s.replace("'", "''")
    ps = (
        f"$s=(New-Object -ComObject WScript.Shell).CreateShortcut('{q(lnk)}');"
        f"$s.TargetPath='{q(target)}';$s.WorkingDirectory='{q(workdir)}';"
        f"$s.Arguments='{q(args)}';"
        f"$s.WindowStyle={7 if minimized else 1};"
        f"$s.Description='ClaudeBuddy';"
        + (f"$s.IconLocation='{q(icon)},0';" if icon else "")
        + "$s.Save()"
    )
    subprocess.run(["powershell", "-NoProfile", "-ExecutionPolicy", "Bypass", "-Command", ps],
                   check=True, creationflags=NO_WINDOW)


def stop_running():
    subprocess.run(["taskkill", "/IM", EXE, "/F"], capture_output=True, creationflags=NO_WINDOW)


def shortcut_paths():
    return [
        os.path.join(startup_dir(), "ClaudeBuddy.lnk"),
        os.path.join(desktop_dir(), "ClaudeBuddy.lnk"),
        os.path.join(programs_dir(), "ClaudeBuddy.lnk"),
        os.path.join(programs_dir(), "Uninstall ClaudeBuddy.lnk"),
    ]


def installed_dir():
    """โฟลเดอร์ที่ติดตั้งไว้แล้ว (จาก registry) หรือ None"""
    try:
        with winreg.OpenKey(winreg.HKEY_CURRENT_USER, REG_KEY) as k:
            d = winreg.QueryValueEx(k, "InstallLocation")[0]
            return d if os.path.isdir(d) else None
    except OSError:
        return None


# ----------------------------------------------------------------------
def install(opts, log=print):
    d = opts["dir"]
    log("กำลังปิด ClaudeBuddy ที่เปิดอยู่...")
    stop_running()
    flashed_serial = None
    if opts.get("flash_port"):
        flashed_serial = dict(esp_ports()).get(opts["flash_port"], "")
        flash_board(opts["board"], opts["flash_port"], log)
    os.makedirs(d, exist_ok=True)

    log("กำลังคัดลอกไฟล์...")
    shutil.copy2(resource(EXE), os.path.join(d, EXE))
    shutil.copy2(resource("อ่านก่อน.txt"), os.path.join(d, "อ่านก่อน.txt"))
    shutil.copy2(resource("claudebuddy.ico"), os.path.join(d, "claudebuddy.ico"))
    me = sys.executable if getattr(sys, "frozen", False) else None
    if me:
        shutil.copy2(me, os.path.join(d, UNINSTALLER))

    # ตั้งค่า: เก็บค่าเดิมไว้ถ้าเคยติดตั้งแล้ว เปลี่ยนเฉพาะตำแหน่งอากาศ
    cfg_path = os.path.join(d, "claudebuddy.json")
    cfg = {"city": "Bangkok", "lat": 13.7563, "lon": 100.5018, "port": "", "serial": "",
           "sleep_after_min": 5}
    if os.path.exists(cfg_path):
        try:
            with open(cfg_path, encoding="utf-8") as f:
                cfg.update(json.load(f))
        except Exception:
            pass
    _, en, lat, lon = opts["city"]
    cfg.update({"city": en, "lat": lat, "lon": lon})
    if opts.get("board"):
        if cfg.get("board") not in (None, opts["board"]):
            cfg["serial"] = ""                     # เปลี่ยนรุ่นบอร์ด: เลิกผูกกับบอร์ดตัวเก่า
        cfg["board"] = opts["board"]
        if opts["board"] not in ROTATABLE:
            cfg.pop("rotation", None)
        elif opts.get("rotation") is not None:
            cfg["rotation"] = opts["rotation"]
    if flashed_serial is not None:                 # ผูกกับบอร์ดที่เพิ่งแฟลช ไม่ไปจับ ESP32 ตัวอื่น
        cfg["serial"], cfg["port"] = flashed_serial, ""
    with open(cfg_path, "w", encoding="utf-8") as f:
        json.dump(cfg, f, indent=2, ensure_ascii=False)

    target = os.path.join(d, EXE)
    icon = os.path.join(d, "claudebuddy.ico")
    startup, desktop, startmenu, un_lnk = shortcut_paths()
    if opts["startmenu"]:
        log("กำลังสร้างทางลัดใน Start Menu...")
        make_shortcut(startmenu, target, d, icon=icon)
        if me:
            make_shortcut(un_lnk, os.path.join(d, UNINSTALLER), d, args=f'--uninstall --dir "{d}"', icon=icon)
    if opts["desktop"]:
        log("กำลังสร้างไอคอนบนเดสก์ท็อป...")
        make_shortcut(desktop, target, d, icon=icon)
    if opts["startup"]:
        log("กำลังตั้งให้เปิดเองตอนเข้า Windows...")
        make_shortcut(startup, target, d, icon=icon)
    elif os.path.exists(startup):
        os.remove(startup)

    if opts["register"] and me:
        log("กำลังลงทะเบียนในรายการแอปของ Windows...")
        with winreg.CreateKey(winreg.HKEY_CURRENT_USER, REG_KEY) as k:
            un = f'"{os.path.join(d, UNINSTALLER)}" --uninstall --dir "{d}"'
            for name, val in [("DisplayName", APP), ("DisplayVersion", VERSION),
                              ("Publisher", "ClaudeBuddy"), ("InstallLocation", d),
                              ("DisplayIcon", icon), ("UninstallString", un)]:
                winreg.SetValueEx(k, name, 0, winreg.REG_SZ, val)
            winreg.SetValueEx(k, "NoModify", 0, winreg.REG_DWORD, 1)
            winreg.SetValueEx(k, "NoRepair", 0, winreg.REG_DWORD, 1)

    if opts["launch"]:
        log("กำลังเปิด ClaudeBuddy...")
        subprocess.Popen([target], cwd=d)
    log("ติดตั้งเสร็จแล้ว")


def uninstall(d, register=True, log=print):
    log("กำลังปิด ClaudeBuddy...")
    stop_running()
    for p in shortcut_paths():
        if os.path.exists(p):
            os.remove(p)
    if register:
        try:
            winreg.DeleteKey(winreg.HKEY_CURRENT_USER, REG_KEY)
        except FileNotFoundError:
            pass
    me = os.path.abspath(sys.executable) if getattr(sys, "frozen", False) else ""
    for name in (EXE, "claudebuddy.json", "claudebuddy.ico", "อ่านก่อน.txt", UNINSTALLER):
        p = os.path.join(d, name)
        if os.path.exists(p) and os.path.abspath(p).lower() != me.lower():
            try:
                os.remove(p)
            except OSError:
                pass
    # ตัวถอนการติดตั้งลบตัวเองขณะรันไม่ได้ ให้ cmd ลบโฟลเดอร์ทิ้งหลังปิดโปรแกรม
    if me and os.path.dirname(me).lower() == os.path.abspath(d).lower():
        subprocess.Popen(f'cmd /c ping 127.0.0.1 -n 3 >nul & rmdir /s /q "{d}"',
                         creationflags=NO_WINDOW, cwd=os.path.dirname(d))
    else:
        try:
            os.rmdir(d)
        except OSError:
            pass
    log("ถอนการติดตั้งเรียบร้อย")


# ----------------------------------------------------------------------
def gui_install(args):
    import tkinter as tk
    from tkinter import ttk, filedialog, messagebox

    root = tk.Tk()
    root.title("ติดตั้ง ClaudeBuddy")
    root.resizable(False, False)
    try:
        root.iconbitmap(resource("claudebuddy.ico"))
    except Exception:
        pass
    F = ("Tahoma", 10)
    pad = {"padx": 14, "pady": 4}

    try:
        logo = tk.PhotoImage(file=resource("claudebuddy.png")).subsample(3, 3)
        tk.Label(root, image=logo).grid(row=0, column=0, rowspan=2, padx=(14, 4), pady=10)
    except Exception:
        logo = None
    tk.Label(root, text="ClaudeBuddy", font=("Tahoma", 16, "bold")).grid(row=0, column=1, sticky="w", pady=(12, 0))
    tk.Label(root, text=f"จอแสดงสถานะ Claude + น้องมาสคอต  (v{VERSION})", font=F, fg="#555").grid(
        row=1, column=1, sticky="w")

    tk.Label(root, text="ติดตั้งที่:", font=F).grid(row=2, column=0, sticky="w", **pad)
    dir_var = tk.StringVar(value=args.dir or DEFAULT_DIR)
    tk.Entry(root, textvariable=dir_var, width=44, font=F).grid(row=2, column=1, sticky="w", pady=4)

    def browse():
        p = filedialog.askdirectory(initialdir=dir_var.get())
        if p:
            dir_var.set(os.path.join(os.path.normpath(p), APP))
    tk.Button(root, text="เลือก...", font=F, command=browse).grid(row=2, column=2, padx=(4, 14))

    tk.Label(root, text="สภาพอากาศของ:", font=F).grid(row=3, column=0, sticky="w", **pad)
    names = [c[0] for c in CITIES]
    city_var = tk.StringVar(value="กรุงเทพมหานคร")
    ttk.Combobox(root, textvariable=city_var, values=names, state="readonly", width=30, font=F).grid(
        row=3, column=1, sticky="w", pady=4)

    tk.Label(root, text="รุ่นบอร์ด:", font=F).grid(row=4, column=0, sticky="w", **pad)
    board_names = [b[1] for b in BOARDS]
    board_var = tk.StringVar(value=board_names[0])
    board_box = ttk.Combobox(root, textvariable=board_var, values=board_names, state="readonly", width=44, font=F)
    board_box.grid(row=4, column=1, columnspan=2, sticky="w", pady=4)

    tk.Label(root, text="การวางจอ:", font=F).grid(row=5, column=0, sticky="w", **pad)
    rot_names = [r[1] for r in ROTATIONS]
    rot_var = tk.StringVar(value=rot_names[0])
    rot_box = ttk.Combobox(root, textvariable=rot_var, values=rot_names, width=30, font=F)
    rot_box.grid(row=5, column=1, sticky="w", pady=4)

    def board_id():
        return next(b[0] for b in BOARDS if b[1] == board_var.get())

    def refresh_rotation(_event=None):             # จอกลมไม่ต้องหมุน
        rot_box.config(state="readonly" if board_id() in ROTATABLE else "disabled")
    board_box.bind("<<ComboboxSelected>>", refresh_rotation)

    v_flash = tk.BooleanVar(value=False)
    tk.Checkbutton(root, text="ลงเฟิร์มแวร์ให้บอร์ด (ครั้งแรก หรือเปลี่ยนรุ่น)", variable=v_flash, font=F,
                   command=lambda: refresh_ports()).grid(row=6, column=1, columnspan=2, sticky="w")
    tk.Label(root, text="พอร์ตของบอร์ด:", font=F).grid(row=7, column=0, sticky="w", **pad)
    port_var = tk.StringVar()
    port_box = ttk.Combobox(root, textvariable=port_var, state="disabled", width=30, font=F)
    port_box.grid(row=7, column=1, sticky="w", pady=4)

    def refresh_ports():
        names = [f"{dev}  ({sn})" if sn else dev for dev, sn in esp_ports()]
        port_box.config(values=names, state="readonly" if v_flash.get() else "disabled")
        if port_var.get() not in names:            # เลือกให้เองเฉพาะเมื่อมีบอร์ดเดียว
            port_var.set(names[0] if len(names) == 1 else "")
    port_btn = tk.Button(root, text="ค้นหา", font=F, command=refresh_ports)
    port_btn.grid(row=7, column=2, padx=(4, 14))

    v_start = tk.BooleanVar(value=True)
    v_desk = tk.BooleanVar(value=True)
    v_launch = tk.BooleanVar(value=True)
    tk.Checkbutton(root, text="เปิดอัตโนมัติทุกครั้งที่เข้า Windows", variable=v_start, font=F).grid(
        row=8, column=1, columnspan=2, sticky="w")
    tk.Checkbutton(root, text="สร้างไอคอนบนเดสก์ท็อป", variable=v_desk, font=F).grid(
        row=9, column=1, columnspan=2, sticky="w")
    tk.Checkbutton(root, text="เปิด ClaudeBuddy หลังติดตั้งเสร็จ", variable=v_launch, font=F).grid(
        row=10, column=1, columnspan=2, sticky="w")

    status = tk.Label(root, text="เสียบบอร์ด ClaudeBuddy ไว้ก่อนก็ได้ หรือเสียบทีหลังก็ได้", font=F, fg="#555")
    status.grid(row=11, column=0, columnspan=3, sticky="w", padx=14, pady=(10, 4))

    def log(msg):
        status.config(text=msg)
        root.update()

    def do_install():
        city = next(c for c in CITIES if c[0] == city_var.get())
        board = next(b for b in BOARDS if b[1] == board_var.get())
        flash_port = port_var.get().split(" ")[0] if v_flash.get() else None
        if v_flash.get():
            if not flash_port:
                messagebox.showwarning("ClaudeBuddy", "เสียบบอร์ด แล้วกด \"ค้นหา\" เพื่อเลือกพอร์ตก่อน")
                return
            if not messagebox.askyesno("ลงเฟิร์มแวร์",
                                       f"จะเขียนทับโปรแกรมเดิมบนบอร์ดที่ {port_var.get()}\n"
                                       f"ด้วยเฟิร์มแวร์ของ {board[1]}\n\nถูกต้องไหม?"):
                return
        opts = {"dir": dir_var.get(), "city": city, "board": board[0], "flash_port": flash_port,
                "rotation": next(r[0] for r in ROTATIONS if r[1] == rot_var.get()),
                "startup": v_start.get(), "desktop": v_desk.get(),
                "startmenu": True, "register": True, "launch": v_launch.get()}
        btn.config(state="disabled")
        try:
            install(opts, log)
        except Exception as e:
            messagebox.showerror("ติดตั้งไม่สำเร็จ", str(e))
            btn.config(state="normal")
            return
        messagebox.showinfo("ClaudeBuddy",
                            "ติดตั้งเรียบร้อยแล้ว\n\n"
                            "ClaudeBuddy จะอยู่เป็นไอคอนน้องที่มุมขวาล่างของจอ\n"
                            "(ถ้าไม่เห็น ให้กดลูกศร ^ ข้างนาฬิกา)\n"
                            "คลิกขวาที่ไอคอนเพื่อดูเมนู")
        root.destroy()

    existing = installed_dir()
    if existing:                                   # ติดตั้งทับ: เลือกค่าเดิมไว้ให้
        try:
            with open(os.path.join(existing, "claudebuddy.json"), encoding="utf-8") as f:
                old = json.load(f)
            board_var.set(next((b[1] for b in BOARDS if b[0] == old.get("board")), board_var.get()))
            rot_var.set(next((r[1] for r in ROTATIONS if r[0] == old.get("rotation")), rot_var.get()))
            city_var.set(next((c[0] for c in CITIES if c[1] == old.get("city")), city_var.get()))
        except (OSError, ValueError):
            pass

    def do_uninstall():
        if not messagebox.askyesno("ถอนการติดตั้ง ClaudeBuddy",
                                   f"ต้องการถอนการติดตั้ง ClaudeBuddy ออกจาก\n{existing}\nใช่ไหม?"):
            return
        try:
            uninstall(existing, log=log)
            messagebox.showinfo("ClaudeBuddy", "ถอนการติดตั้งเรียบร้อยแล้ว")
        except Exception as e:
            messagebox.showerror("ถอนการติดตั้งไม่สำเร็จ", str(e))
        root.destroy()

    bar = tk.Frame(root)
    bar.grid(row=12, column=0, columnspan=3, sticky="ew", padx=14, pady=(4, 14))
    btn = tk.Button(bar, text="ติดตั้ง" if not existing else "ติดตั้งทับ / อัปเดต",
                    font=("Tahoma", 10, "bold"), width=16, command=do_install)
    btn.pack(side="right")
    tk.Button(bar, text="ยกเลิก", font=F, width=10, command=root.destroy).pack(side="right", padx=8)
    if existing:
        tk.Button(bar, text="ถอนการติดตั้ง", font=F, width=12, fg="#B00020",
                  command=do_uninstall).pack(side="left")
        status.config(text=f"ติดตั้งไว้แล้วที่ {existing}")

    refresh_ports()
    refresh_rotation()
    if args.selftest_gui:
        root.after(1500, root.destroy)
    root.mainloop()


def gui_uninstall(d):
    import tkinter as tk
    from tkinter import messagebox
    root = tk.Tk()
    root.withdraw()
    if messagebox.askyesno("ถอนการติดตั้ง ClaudeBuddy",
                           f"ต้องการถอนการติดตั้ง ClaudeBuddy ออกจาก\n{d}\nใช่ไหม?"):
        try:
            uninstall(d)
            messagebox.showinfo("ClaudeBuddy", "ถอนการติดตั้งเรียบร้อยแล้ว")
        except Exception as e:
            messagebox.showerror("ถอนการติดตั้งไม่สำเร็จ", str(e))
    root.destroy()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--uninstall", action="store_true")
    ap.add_argument("--silent", action="store_true")
    ap.add_argument("--dir")
    ap.add_argument("--city", default="Bangkok")
    ap.add_argument("--board", choices=[b[0] for b in BOARDS])
    ap.add_argument("--rotation", type=int, choices=[0, 1, 2, 3])
    ap.add_argument("--flash", action="store_true")
    ap.add_argument("--port")
    for flag in ("startup", "desktop", "startmenu", "register", "launch"):
        ap.add_argument(f"--no-{flag}", action="store_true")
    ap.add_argument("--selftest-gui", action="store_true")
    args = ap.parse_args()

    if args.uninstall:
        d = args.dir or (os.path.dirname(sys.executable) if getattr(sys, "frozen", False) else DEFAULT_DIR)
        if args.silent:
            uninstall(d, register=not args.no_register)
        else:
            gui_uninstall(d)
        return

    if args.silent:
        if args.flash and not (args.board and args.port):
            ap.error("--flash ต้องระบุ --board และ --port ด้วย")
        city = next((c for c in CITIES if c[1].lower() == args.city.lower()), CITIES[1])
        install({"dir": args.dir or DEFAULT_DIR, "city": city, "board": args.board, "rotation": args.rotation,
                 "flash_port": args.port if args.flash else None,
                 "startup": not args.no_startup, "desktop": not args.no_desktop,
                 "startmenu": not args.no_startmenu, "register": not args.no_register,
                 "launch": not args.no_launch})
        return
    gui_install(args)


if __name__ == "__main__":
    main()

# ClaudeBuddy 🟧

จอตั้งโต๊ะบน **ESP32-C3 (จอกลม 1.28")** หรือ **ESP32-S3-LCD-1.47 (จอเหลี่ยม 172×320)** ที่มี "น้อง" มาสคอตพิกเซลคอยบอกว่า **Claude กำลังทำอะไรอยู่**
พร้อมสถานะเครื่อง สภาพอากาศ กราฟโทเค็น และเล่นกับน้องได้ด้วยการแตะจอ

<p align="center">
  <img src="docs/images/main_idle.png" width="200">
  <img src="docs/images/done.gif" width="200">
  <img src="docs/images/page_weather_rain.png" width="200">
  <img src="docs/images/play.gif" width="200">
</p>

*(ทุกภาพถ่ายจากหน้าจอจริงของบอร์ดผ่าน USB ด้วย [`tools/screenshot.py`](tools/screenshot.py) ใช้ข้อมูลตัวอย่าง)*

> English summary: a desk gadget (ESP32-C3 + 1.28" round GC9A01 touch display) with a pixel mascot that shows what Claude Code / the Claude desktop app is doing, plus PC stats, weather, a 7-day token graph and a little pet you can play with. Windows tray app + one-click installer included.

---

## ทำอะไรได้บ้าง

### 1. บอกสถานะของ Claude
| <img src="docs/images/main_idle.png" width="150"> | <img src="docs/images/main_think.png" width="150"> | <img src="docs/images/main_tool.png" width="150"> | <img src="docs/images/main_done.png" width="150"> | <img src="docs/images/main_sleep.png" width="150"> |
|:-:|:-:|:-:|:-:|:-:|
| **READY** ว่าง | **THINKING** กำลังคิด | **WORKING** กำลังใช้เครื่องมือ | **DONE!** เสร็จแล้ว | **SLEEPING** ไม่มีงาน 5 นาที |

- ใช้ได้กับ **Claude Code** (CLI / แท็บ Code ในแอป) และ **แท็บ Chat / Cowork ในแอป Claude Desktop**
- วงแหวนซ้าย = CPU, ขวา = RAM (เขียว → เหลือง → แดง), CPU เกิน 85% น้องเหงื่อตก 💦
- แสดงโทเค็นที่ใช้วันนี้ + นาฬิกา

### 2. พื้นหลังตามเวลาและฤดูกาลจริงของไทย
| <img src="docs/images/season_hot.png" width="160"> | <img src="docs/images/season_rain.png" width="160"> | <img src="docs/images/season_cool.png" width="160"> | <img src="docs/images/season_rain_night.png" width="160"> |
|:-:|:-:|:-:|:-:|
| ☀️ ฤดูร้อน — ราชพฤกษ์ออกดอก | 🌧️ ฤดูฝน — บ่อบัวกับกบจิ๋ว | 🍂 ฤดูหนาว — ใบไม้ร่วง | 🌙 คืนหน้าฝน — หิ่งห้อย |

ท้องฟ้าเปลี่ยนตามเวลา (เช้ามืด / กลางวัน / เย็น / กลางคืนมีดาว)

### 3. หน้าจออื่นๆ (ปัดซ้าย/ขวา)
| <img src="docs/images/page_system.png" width="160"> | <img src="docs/images/page_claude_graph.png" width="160"> | <img src="docs/images/page_weather_clear.png" width="160"> | <img src="docs/images/page_play.png" width="160"> |
|:-:|:-:|:-:|:-:|
| **SYSTEM** CPU/RAM/ดิสก์/เน็ต | **กราฟโทเค็น 7 วัน** (แตะตัวเลขในหน้า CLAUDE) | **สภาพอากาศ** + PM2.5 | **PLAY** ให้ขนม เล่นบอล |

สภาพอากาศ: แดดออกน้องใส่แว่นกันแดด 😎, ฝนตกกางร่ม ☂️, ฟ้าแลบตกใจ, กลางคืนมองพระจันทร์

### 4. เล่นกับน้อง 🧸
<p>
  <img src="docs/images/react_heart.png" width="130">
  <img src="docs/images/react_giggle.png" width="130">
  <img src="docs/images/react_dizzy.png" width="130">
  <img src="docs/images/dance.gif" width="130">
</p>

| ทำอะไร | น้องทำอะไร |
|---|---|
| แตะตัว | ดีใจ / ตกใจ / หัวเราะ / โบกมือ (สุ่ม) |
| จิ้มรัวๆ 5 ครั้ง | มึนหัว ตาเป็นก้นหอย |
| ลูบไปมาบนตัว | เขิน แก้มแดง มีหัวใจ |
| กดค้างบนตัว | กอด 🤗 |
| กดค้างแล้วลาก | หิ้วน้องไปไหนก็ได้ ปล่อยแล้วตกพื้น (สูงๆ จะมึน) |
| แตะค้างที่อื่น | น้องมองตามนิ้ว |
| หน้า PLAY: 🍪 / ⚽ | ให้ขนม (เคี้ยวหงับๆ) / ปล่อยลูกบอล (น้องเตะคืน) |
| กดค้างที่ว่าง | ปรับความสว่าง 100 / 40 / 10% |

ว่างๆ น้องจะโบกมือ เต้น หาว บิดขี้เกียจเอง และมี**ค่าความรัก**ที่เก็บไว้ในบอร์ด ไม่ได้เล่นด้วยนานๆ น้องจะเหงา 🥺

### บอร์ดที่ไม่มีทัช (ESP32-S3-LCD-1.47) ใช้ปุ่ม BOOT
| ปุ่ม BOOT | ผล |
|---|---|
| กด 1 ครั้ง | หน้าถัดไป |
| กด 2 ครั้ง | เล่นกับน้อง / หน้า CLAUDE เปิด-ปิดกราฟ 7 วัน / หน้า PLAY สลับให้ขนมกับลูกบอล |
| กด 3 ครั้ง | กอด 🤗 |
| กด 4 ครั้ง | หมุนจอ 90° (แนวตั้ง ↔ แนวนอน) |
| กดรัวๆ 5 ครั้งขึ้นไป | มึนหัว |
| กดค้าง | ปรับความสว่าง |

### แนวตั้ง / แนวนอน (ESP32-S3-LCD-1.47)
ถ้าเสียบบอร์ดที่ช่อง USB ด้านข้างโน้ตบุ๊ก ให้ใช้แนวนอน มีสองทิศสำหรับช่องซ้ายกับช่องขวา
เปลี่ยนได้ 3 ทาง และจำค่าไว้ให้: ช่อง **การวางจอ** ในตัวติดตั้ง, คลิกขวาไอคอนน้อง → **การวางจอ**, หรือกดปุ่ม BOOT 4 ครั้ง

ลูบกับลากน้องไม่มีในบอร์ดนี้ เพราะต้องใช้จอทัช

---

## ฮาร์ดแวร์

เลือกได้ 2 บอร์ด ภาพและมาสคอตชุดเดียวกัน จัดตำแหน่งตามรูปจอ

**1) ESP32-C3 จอกลม**
- บอร์ด **ESP32-C3 + จอกลม 1.28" GC9A01 (240×240) + ทัช CST816D** — รุ่นที่ใช้ทดสอบคือ **ESP32-2424S012**
- สาย USB-C (ใช้ทั้งไฟเลี้ยงและส่งข้อมูล)

| | ขา |
|---|---|
| จอ (SPI) | SCLK 6, MOSI 7, CS 10, DC 2, Backlight 3 |
| ทัช (I2C) | SDA 4, SCL 5, INT 0, RST 1 |

**2) Waveshare ESP32-S3-LCD-1.47** (ST7789 172×320, flash 16MB, PSRAM 8MB, ไม่มีทัช)

| | ขา |
|---|---|
| จอ (SPI) | SCLK 40, MOSI 45, CS 42, DC 41, RST 39, Backlight 48 |
| ปุ่ม BOOT / ไฟ RGB | 0 / 38 |

ถ้าบอร์ดของคุณใช้ขาต่างจากนี้ แก้ที่ [`firmware/ClaudeBuddy/board.h`](firmware/ClaudeBuddy/board.h)

---

## ติดตั้ง

### แบบง่าย: ใช้ `ClaudeBuddySetup.exe` ตัวเดียว
1. เสียบบอร์ด แล้วเปิด `ClaudeBuddySetup.exe` (ถ้า SmartScreen เตือน กด *More info* → *Run anyway* เพราะไฟล์ไม่มีลายเซ็นดิจิทัล)
2. เลือกจังหวัด และเลือก**รุ่นบอร์ด**
3. ครั้งแรกหรือเปลี่ยนรุ่น ให้ติ๊ก **ลงเฟิร์มแวร์ให้บอร์ด** แล้วเลือกพอร์ต (เขียนทับโปรแกรมเดิมในบอร์ด)
4. กด **ติดตั้ง** (ไม่ต้องใช้สิทธิ์ Administrator) ถ้าชิปไม่ตรงกับรุ่นที่เลือก ตัวติดตั้งจะหยุดก่อนเขียน

ติดตั้งแบบไม่เปิดหน้าต่าง:
```
ClaudeBuddySetup.exe --silent --board s3-lcd147 --flash --port COM5 --city Bangkok
```

ClaudeBuddy จะอยู่เป็น **ไอคอนน้องที่มุมขวาล่าง** (ถ้าไม่เห็น กดลูกศร ^ ข้างนาฬิกา)
ไอคอนสีส้ม = ต่อบอร์ดแล้ว, สีเทา = ยังไม่ต่อ — คลิกขวาเพื่อดูเมนู: แก้การตั้งค่า, รีสตาร์ท, เปิดอัตโนมัติ, ถอนการติดตั้ง, ออก

**ถอนการติดตั้ง:** คลิกขวาที่ไอคอน → ถอนการติดตั้ง หรือ Settings → Apps → ClaudeBuddy

### ลงเฟิร์มแวร์เอง (ไม่จำเป็นถ้าใช้ตัวติดตั้ง)

**ESP32-C3 ผ่านเว็บ:**
1. ดาวน์โหลด `ClaudeBuddy-firmware-esp32c3.bin` จากหน้า [Releases](../../releases/latest)
2. เปิด https://espressif.github.io/esptool-js/ ด้วย Chrome หรือ Edge แล้วเสียบบอร์ด
3. กด **Connect** เลือกพอร์ตของบอร์ด → Flash Address `0x0` → เลือกไฟล์ `.bin` → **Program**

หรือใช้ esptool:
```
esptool --chip esp32c3 write_flash 0x0 ClaudeBuddy-firmware-esp32c3.bin
```

**แบบคอมไพล์เอง:** Arduino IDE 2 หรือ arduino-cli
- Board: **esp32 by Espressif** (3.x) → ESP32C3 Dev Module, เปิด **USB CDC On Boot: Enabled**
- Library: **GFX Library for Arduino** (1.6.x)
```
arduino-cli compile --fqbn esp32:esp32:esp32c3:CDCOnBoot=cdc --upload -p COM? firmware/ClaudeBuddy
arduino-cli compile --fqbn esp32:esp32:esp32s3:CDCOnBoot=cdc,FlashSize=16M,PSRAM=opi,PartitionScheme=app3M_fat9M_16MB --upload -p COM? firmware/ClaudeBuddy
```

### ตั้งค่า (`claudebuddy.json` ในโฟลเดอร์ที่ติดตั้ง หรือเมนู "แก้การตั้งค่า")
| ค่า | ความหมาย |
|---|---|
| `city`, `lat`, `lon` | ตำแหน่งสำหรับสภาพอากาศ (ชื่อเมืองภาษาอังกฤษ) |
| `port` | ว่าง = หาบอร์ดอัตโนมัติ หรือระบุ เช่น `"COM5"` |
| `serial` | หมายเลขบอร์ดที่ตัวติดตั้งแฟลชไว้ (มี ESP32 หลายตัวก็ไม่จับผิดตัว) ว่าง = ตัวแรกที่เจอ |
| `rotation` | ทิศทางจอของ ESP32-S3-LCD-1.47: 0 / 2 = แนวตั้ง, 1 / 3 = แนวนอน (ไม่มีค่านี้ = ใช้ค่าที่บอร์ดจำไว้) |
| `sleep_after_min` | น้องหลับเมื่อ Claude ไม่มีกิจกรรมกี่นาที (ค่าเริ่มต้น 5) |

---

## ทำงานยังไง

```
 Claude Code  ──(log .jsonl ในเครื่อง)──┐
 Claude Desktop ──(ปุ่ม Stop บนหน้าจอ)──┤
 CPU / RAM / ดิสก์ / เน็ต ─────────────┼──> ClaudeBuddy.exe ──USB serial──> ESP32-C3 / ESP32-S3
 Open-Meteo (อากาศ, PM2.5) ────────────┘
```

- **Claude Code:** อ่านไฟล์ log ที่ Claude Code บันทึกไว้ใน `%USERPROFILE%\.claude\projects` เพื่อดูสถานะและนับโทเค็น
- **แท็บ Chat / Cowork:** ดูว่าในหน้าต่างแอปมีปุ่ม **Stop** หรือไม่ ผ่าน Windows UI Automation (วิธีเดียวกับโปรแกรมอ่านหน้าจอ) — ได้เฉพาะสถานะ ไม่นับโทเค็น
- **สภาพอากาศ:** [Open-Meteo](https://open-meteo.com) ฟรี ไม่ต้องใช้ API key (PM2.5 จากแบบจำลอง CAMS)

### ความเป็นส่วนตัว
- **ไม่มีการส่งข้อมูลของ Claude ออกนอกเครื่อง** อ่าน log ในเครื่องแล้วส่งแค่สถานะ/ตัวเลขไปที่บอร์ดทาง USB
- สิ่งเดียวที่ส่งออกอินเทอร์เน็ตคือ **พิกัดเมือง** ที่ส่งให้ Open-Meteo เพื่อดึงสภาพอากาศ
- ไม่ต้องล็อกอิน ไม่ต้องใช้ API key

### ข้อจำกัด
- โทเค็นนับเฉพาะ Claude Code ในเครื่องนั้น (รวม cache read ด้วย จึงสูงกว่าที่คิดเงินจริง)
- แท็บ Chat: แยก "คิด" กับ "ใช้เครื่องมือ" ไม่ได้ และจับได้เฉพาะแชตที่เปิดแสดงอยู่
- WAITING (รออนุญาต) เป็นการเดา: เครื่องมือที่ทำงานนานเกิน 20 วินาทีจะขึ้น WAITING
- รองรับฝั่งคอมเฉพาะ Windows (ใช้ `pc/pc_monitor.py --console` บน Mac/Linux ได้ แต่ไม่มีไอคอนที่ถาดและการจับแท็บ Chat)

---

## โครงสร้าง repo

```
firmware/ClaudeBuddy/      เฟิร์มแวร์ทั้งสองบอร์ด (Arduino) ขาและตำแหน่งภาพอยู่ใน board.h
firmware/examples/         โปรแกรมทดสอบจอ / ทัช
pc/pc_monitor.py           โปรแกรมฝั่งคอม (แอปที่ถาด)
installer/                 ตัวติดตั้ง + ไอคอน
tools/screenshot.py        ถ่ายภาพหน้าจอจริงจากบอร์ด (ใช้ทำรูปใน README)
build-firmware.ps1         คอมไพล์เฟิร์มแวร์ทั้งสองบอร์ด
build.ps1                  สร้าง ClaudeBuddy.exe + ClaudeBuddySetup.exe
docs/images/               ภาพตัวอย่าง
```

### Build เอง
```powershell
.\build.ps1                 # คอมไพล์เฟิร์มแวร์ + ได้ dist\ClaudeBuddySetup.exe
.\build.ps1 -SkipFirmware   # ใช้เฟิร์มแวร์ที่คอมไพล์ไว้แล้ว
```
รันจากซอร์สโดยไม่สร้าง exe: `pip install -r pc/requirements.txt` แล้ว `python pc/pc_monitor.py --console`

---

## หมายเหตุ

โปรเจกต์นี้เป็นงานทำเล่นของชุมชน **ไม่ได้เกี่ยวข้องหรือได้รับการรับรองจาก Anthropic**
"Claude" เป็นเครื่องหมายการค้าของ Anthropic

สัญญาอนุญาต: [MIT](LICENSE)

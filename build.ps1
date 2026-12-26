# build.ps1 - สร้าง ClaudeBuddy.exe (แอปที่ถาด) และ ClaudeBuddySetup.exe (ตัวติดตั้ง)
# ใช้: เปิด PowerShell ในโฟลเดอร์ repo แล้วรัน  .\build.ps1
# ต้องมี Python 3.10+ บน Windows และ arduino-cli (ใช้คอมไพล์เฟิร์มแวร์)
#   .\build.ps1 -SkipFirmware   ใช้เฟิร์มแวร์ที่คอมไพล์ไว้แล้วใน build\firmware

param([switch]$SkipFirmware)

$ErrorActionPreference = 'Stop'
Set-Location $PSScriptRoot

if (-not $SkipFirmware) { & .\build-firmware.ps1 }
foreach ($b in 'c3-round128', 's3-lcd147') {
  if (-not (Test-Path "build\firmware\$b\app.bin")) { throw "ไม่พบเฟิร์มแวร์ $b - รัน .\build-firmware.ps1 ก่อน" }
}

python -m pip install --upgrade -r pc\requirements.txt pyinstaller esptool

# comtypes สร้างโค้ดสำหรับ UI Automation ตอนใช้งานครั้งแรก ต้องสร้างก่อนแพ็กเป็น exe
python -c "import comtypes.client; comtypes.client.GetModule('UIAutomationCore.dll')"

python installer\make_icon.py

$ico = (Resolve-Path installer\claudebuddy.ico).Path
$png = (Resolve-Path installer\claudebuddy.png).Path
$common = @('--noconfirm', '--workpath', 'build\work', '--specpath', 'build')

# 1) แอปที่ถาด
python -m PyInstaller @common --onefile --windowed --name ClaudeBuddy --icon $ico `
  --distpath build\payload `
  --add-data "$png;." `
  --hidden-import pystray._win32 `
  --hidden-import comtypes.client `
  --hidden-import comtypes.gen.UIAutomationClient `
  --hidden-import comtypes.gen._944DE083_8FB8_45CF_BCB7_C477ACB2F897_0_1_0 `
  --exclude-module comtypes.test `
  pc\pc_monitor.py

# 2) ตัวติดตั้ง (ฝัง ClaudeBuddy.exe + เฟิร์มแวร์ทุกบอร์ด + esptool ไว้ข้างใน)
$readme = (Resolve-Path installer\อ่านก่อน.txt).Path
python -m PyInstaller @common --onefile --windowed --name ClaudeBuddySetup --icon $ico `
  --distpath dist `
  --add-data "$((Resolve-Path build\payload\ClaudeBuddy.exe).Path);." `
  --add-data "$readme;." `
  --add-data "$ico;." `
  --add-data "$png;." `
  --add-data "$((Resolve-Path build\firmware).Path);firmware" `
  --collect-all esptool `
  --hidden-import serial.tools.list_ports `
  installer\setup_claudebuddy.py

Write-Host "`nเสร็จแล้ว: dist\ClaudeBuddySetup.exe"

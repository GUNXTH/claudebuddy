# build.ps1 - สร้าง ClaudeBuddy.exe (แอปที่ถาด) และ ClaudeBuddySetup.exe (ตัวติดตั้ง)
# ใช้: เปิด PowerShell ในโฟลเดอร์ repo แล้วรัน  .\build.ps1
# ต้องมี Python 3.10+ บน Windows

$ErrorActionPreference = 'Stop'
Set-Location $PSScriptRoot

python -m pip install --upgrade -r pc\requirements.txt pyinstaller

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

# 2) ตัวติดตั้ง (ฝัง ClaudeBuddy.exe ไว้ข้างใน)
$readme = (Resolve-Path installer\อ่านก่อน.txt).Path
python -m PyInstaller @common --onefile --windowed --name ClaudeBuddySetup --icon $ico `
  --distpath dist `
  --add-data "$((Resolve-Path build\payload\ClaudeBuddy.exe).Path);." `
  --add-data "$readme;." `
  --add-data "$ico;." `
  --add-data "$png;." `
  installer\setup_claudebuddy.py

Write-Host "`nเสร็จแล้ว: dist\ClaudeBuddySetup.exe"

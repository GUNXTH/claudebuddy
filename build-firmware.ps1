# build-firmware.ps1 - คอมไพล์เฟิร์มแวร์ทั้งสองบอร์ดไว้ใน build\firmware\<รุ่นบอร์ด>
# ต้องมี arduino-cli + core esp32 3.x + ไลบรารี "GFX Library for Arduino"

$ErrorActionPreference = 'Stop'
Set-Location $PSScriptRoot

$boards = [ordered]@{
  'c3-round128' = 'esp32:esp32:esp32c3:CDCOnBoot=cdc'
  's3-lcd147'   = 'esp32:esp32:esp32s3:CDCOnBoot=cdc,FlashSize=16M,PSRAM=opi,PartitionScheme=app3M_fat9M_16MB'
}

foreach ($b in $boards.Keys) {
  Write-Host "คอมไพล์ $b ..."
  $tmp = "build\fw-work\$b"
  arduino-cli compile --fqbn $boards[$b] --build-path "$tmp\work" --output-dir "$tmp\out" firmware\ClaudeBuddy
  if ($LASTEXITCODE -ne 0) { throw "คอมไพล์ $b ไม่สำเร็จ" }

  $dst = "build\firmware\$b"
  New-Item -ItemType Directory -Force $dst | Out-Null
  Copy-Item "$tmp\out\ClaudeBuddy.ino.bin" "$dst\app.bin"
  Copy-Item "$tmp\out\ClaudeBuddy.ino.bootloader.bin" "$dst\bootloader.bin"
  Copy-Item "$tmp\out\ClaudeBuddy.ino.partitions.bin" "$dst\partitions.bin"
  $data = arduino-cli config get directories.data
  $boot = Get-ChildItem "$data\packages\esp32\hardware\esp32\*\tools\partitions\boot_app0.bin" |
    Sort-Object FullName | Select-Object -Last 1
  Copy-Item $boot.FullName "$dst\boot_app0.bin"
}
Write-Host "เสร็จแล้ว: build\firmware"

<#
.SYNOPSIS
  ACID-LOOP One-Click Firmware Flasher for uTemps / Teensy 3.2 (Windows 10/11)
#>
param(
  [string]$Hex = "",
  [string]$Port = "",
  [switch]$Yes
)

$ErrorActionPreference = "Stop"
$ScriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path

if ([string]::IsNullOrWhiteSpace($Hex)) {
  $Hex = Join-Path $ScriptDir "firmware.hex"
  if (-not (Test-Path $Hex)) {
    $Hex = Join-Path $ScriptDir "..\.pio\build\teensy31\firmware.hex"
  }
}

if (-not (Test-Path $Hex)) {
  Write-Error "Firmware .hex file not found at: $Hex"
  exit 1
}

function Find-Tool([string]$name, [string[]]$patterns) {
  $cmd = Get-Command $name -ErrorAction SilentlyContinue
  if ($cmd) { return $cmd.Source }
  foreach ($p in $patterns) {
    $hit = Get-ChildItem -Path $p -ErrorAction SilentlyContinue | Select-Object -First 1
    if ($hit) { return $hit.FullName }
  }
  return $null
}

$TeensyCli = Find-Tool "teensy_loader_cli" @(
  "$env:USERPROFILE\.platformio\packages\tool-teensy\teensy_loader_cli.exe",
  "$env:LOCALAPPDATA\Arduino15\packages\teensy\tools\teensy-tools\*\teensy_loader_cli.exe",
  "$env:ProgramFiles\Teensy\teensy_loader_cli.exe",
  "$env:USERPROFILE\scoop\apps\teensy_loader_cli\current\teensy_loader_cli.exe"
)

$TeensyGui = Find-Tool "teensy" @(
  "$env:USERPROFILE\.platformio\packages\tool-teensy\teensy.exe",
  "$env:LOCALAPPDATA\Arduino15\packages\teensy\tools\teensy-tools\*\teensy.exe",
  "$env:ProgramFiles\Teensy\teensy.exe",
  "${env:ProgramFiles(x86)}\Arduino\hardware\tools\teensy.exe"
)

Write-Host "============================================================" -ForegroundColor Cyan
Write-Host " ACID-LOOP Firmware Flasher — Sarmiento Audio Bazar" -ForegroundColor Cyan
Write-Host "============================================================" -ForegroundColor Cyan
Write-Host " Target   : uTemps (Teensy 3.2 / MK20DX256)"
Write-Host " Firmware : $Hex"
Write-Host "============================================================" -ForegroundColor Cyan

if (-not $Yes) {
  Write-Host ""
  Write-Host "POWER NOTICE (VUSB): If your uTemps Teensy VUSB trace is cut," -ForegroundColor Yellow
  Write-Host "keep Eurorack case power (+12V/-12V) ON while flashing via USB." -ForegroundColor Yellow
  Read-Host "Press ENTER to flash (or Ctrl+C to cancel)"
}

# Trigger 134-baud soft-reboot if a Teensy USB Serial COM port exists
if ([string]::IsNullOrWhiteSpace($Port)) {
  $ports = [System.IO.Ports.SerialPort]::GetPortNames() | Sort-Object
  if ($ports.Count -eq 1) {
    $Port = $ports[0]
  }
}

if (-not [string]::IsNullOrWhiteSpace($Port)) {
  try {
    Write-Host "Sending 134-baud bootloader trigger on $Port..."
    $sp = New-Object System.IO.Ports.SerialPort $Port, 134
    $sp.Open()
    $sp.Close()
    $sp.Dispose()
    Start-Sleep -Milliseconds 600
  } catch {
    # Ignore if board is already in HalfKay HID mode
  }
}

if ($TeensyCli) {
  Write-Host "Flashing with $TeensyCli (press PROGRAM button on Teensy if waiting)..." -ForegroundColor Green
  & $TeensyCli --mcu=TEENSY32 -w -s -v $Hex
  if ($LASTEXITCODE -ne 0) {
    Write-Error "teensy_loader_cli exited with code $LASTEXITCODE."
    exit 1
  }
  Write-Host ""
  Write-Host "SUCCESS: ACID-LOOP flashed to uTemps (Teensy 3.2)!" -ForegroundColor Green
  exit 0
}

if ($TeensyGui) {
  Write-Host "Opening Teensy Loader GUI ($TeensyGui)..." -ForegroundColor Green
  Start-Process -FilePath $TeensyGui -ArgumentList "`"$Hex`""
  Write-Host "Click Auto (or press PROGRAM button on Teensy) to complete flashing." -ForegroundColor Cyan
  exit 0
}

Write-Host ""
Write-Host "Neither teensy_loader_cli.exe nor teensy.exe was found on this PC." -ForegroundColor Yellow
Write-Host "Download Teensy Loader (~2 MB, single .exe) from:" -ForegroundColor White
Write-Host "  https://www.pjrc.com/teensy/loader_win.html" -ForegroundColor Cyan
Write-Host "Then open '$Hex' in Teensy Loader and press the PROGRAM button on uTemps." -ForegroundColor White
exit 1

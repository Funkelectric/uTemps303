@echo off
setlocal
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0flash.ps1" %*
if errorlevel 1 (
  echo.
  echo Flashing did not complete. See message above.
  pause
  exit /b 1
)
echo.
pause

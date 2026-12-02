@echo off
setlocal
where node.exe >nul 2>nul
if errorlevel 1 (
  echo Node.js 20 or newer is required to open the BabyDoll editor.
  pause
  exit /b 1
)
powershell.exe -NoProfile -STA -ExecutionPolicy RemoteSigned -File "%~dp0Editor.ps1" %*
if errorlevel 1 pause

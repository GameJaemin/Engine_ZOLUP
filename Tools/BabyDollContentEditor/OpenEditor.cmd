@echo off
setlocal
if "%~1"=="" (
  call "%~dp0SceneView.cmd"
  exit /b
)
if /i "%~1"=="-Properties" shift
where node.exe >nul 2>nul
if errorlevel 1 (
  echo Node.js 20 or newer is required to open the BabyDoll editor.
  pause
  exit /b 1
)
if /i "%~1"=="-SmokeTest" (
  powershell.exe -NoProfile -STA -ExecutionPolicy RemoteSigned -File "%~dp0Editor.ps1" -SmokeTest
) else (
  powershell.exe -NoProfile -STA -ExecutionPolicy RemoteSigned -File "%~dp0Editor.ps1"
)
if errorlevel 1 pause

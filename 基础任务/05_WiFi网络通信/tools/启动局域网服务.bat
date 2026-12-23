@echo off
cd /d "%~dp0"
py -3 --version >nul 2>&1
if errorlevel 1 (
  python lan_server.py
) else (
  py -3 lan_server.py
)
pause

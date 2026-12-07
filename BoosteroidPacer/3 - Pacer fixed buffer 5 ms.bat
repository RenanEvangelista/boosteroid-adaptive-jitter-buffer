@echo off
cd /d "%~dp0"
net session >nul 2>&1 || (powershell -NoProfile -Command "Start-Process -FilePath '%~f0' -Verb RunAs" & exit /b)
if not exist WinDivert.dll (echo WinDivert.dll is missing from this folder. See the README. & pause & exit /b 1)
if not exist WinDivert64.sys (echo WinDivert64.sys is missing from this folder. See the README. & pause & exit /b 1)
pacer.exe fixed=5000
pause

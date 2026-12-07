@echo off
cd /d "%~dp0"
net session >nul 2>&1 || (powershell -NoProfile -Command "Start-Process -FilePath '%~f0' -Verb RunAs" & exit /b)
if not exist WinDivert.dll (echo Falta WinDivert.dll nesta pasta. Veja o README. & pause & exit /b 1)
if not exist WinDivert64.sys (echo Falta WinDivert64.sys nesta pasta. Veja o README. & pause & exit /b 1)
pacer.exe fixo=3000
pause

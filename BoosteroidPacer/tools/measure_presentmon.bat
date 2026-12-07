@echo off
rem Records 60 s of display timings with Intel PresentMon and prints a summary.
rem Put PresentMon-<version>-x64.exe in this folder. Requires administrator.
cd /d "%~dp0"
net session >nul 2>&1 || (powershell -NoProfile -Command "Start-Process -FilePath '%~f0' -Verb RunAs" & exit /b)
set PM=
for %%f in (PresentMon*-x64.exe) do set PM=%%f
if "%PM%"=="" (echo Put PresentMon-...-x64.exe in this folder: %~dp0 & pause & exit /b)
set PROC=Boosteroid.exe
set /p PROC=Process (Enter = Boosteroid.exe; GeForce Now = GeForceNOW.exe; browser = chrome.exe): 
set /p NAME=Test name (e.g. no_pacer): 
echo Recording 60 s of %PROC% - keep the game running in fullscreen...
"%PM%" --process_name %PROC% --output_file "pacing_%NAME%.csv" --timed 60 --terminate_after_timed
echo.
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0analyze_presentmon.ps1" "pacing_%NAME%.csv"
pause

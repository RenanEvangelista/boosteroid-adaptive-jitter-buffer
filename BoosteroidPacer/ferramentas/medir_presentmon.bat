@echo off
rem Grava 60 s de tempos de exibicao do Boosteroid com o PresentMon (Intel).
rem Coloque o PresentMon-<versao>-x64.exe nesta pasta. Precisa de administrador.
cd /d "%~dp0"
net session >nul 2>&1 || (powershell -NoProfile -Command "Start-Process -FilePath '%~f0' -Verb RunAs" & exit /b)
set PM=
for %%f in (PresentMon*-x64.exe) do set PM=%%f
if "%PM%"=="" (echo Coloque o PresentMon-...-x64.exe nesta pasta: %~dp0 & pause & exit /b)
set PROC=Boosteroid.exe
set /p PROC=Processo (Enter = Boosteroid.exe; GeForce Now = GeForceNOW.exe; navegador = chrome.exe): 
set /p NOME=Nome do teste (ex: sem_pacer): 
echo Gravando 60 s de %PROC% - deixe o jogo rodando em tela cheia...
"%PM%" --process_name %PROC% --output_file "pacing_%NOME%.csv" --timed 60 --terminate_after_timed
echo.
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0analisar_presentmon.ps1" "pacing_%NOME%.csv"
pause

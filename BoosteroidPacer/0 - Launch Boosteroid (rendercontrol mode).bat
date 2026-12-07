@echo off
rem Launches Boosteroid in RenderControl mode (one present per video frame)
rem with a 1-frame presentation queue (Qt default is 2) to reduce latency with VSync on.
set QT_D3D_MAX_FRAME_LATENCY=1
set "BOOST=%ProgramFiles%\Boosteroid Games S.R.L\Boosteroid\Bin\Boosteroid.exe"
if not exist "%BOOST%" (
  echo Boosteroid.exe not found at:
  echo   %BOOST%
  echo Edit this file and set the path of your installation.
  pause & exit /b 1
)
start "" "%BOOST%" -rendercontrol

@echo off
rem Abre o Boosteroid forcando o modo RenderControl (1 imagem por frame de video)
rem e com fila de apresentacao de 1 frame (o padrao do Qt e 2), para reduzir o atraso com VSync.
set QT_D3D_MAX_FRAME_LATENCY=1
set "BOOST=%ProgramFiles%\Boosteroid Games S.R.L\Boosteroid\Bin\Boosteroid.exe"
if not exist "%BOOST%" (
  echo Boosteroid.exe nao encontrado em:
  echo   %BOOST%
  echo Edite este arquivo e ajuste o caminho da sua instalacao.
  pause & exit /b 1
)
start "" "%BOOST%" -rendercontrol

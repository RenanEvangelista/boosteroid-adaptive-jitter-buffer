# Monitor do log do Boosteroid em tempo real (bstr_client.log).
# Mostra, a cada 5 s, fps de video, atraso entre decodificar e exibir, VSync,
# pedidos de keyframe e rajadas de rede. Ctrl+C para parar e ver o resumo.
$log = Join-Path $env:LOCALAPPDATA "Boosteroid Games S.R.L\bstr_client.log"
if (-not (Test-Path $log)) { Write-Host "Log nao encontrado: $log" -ForegroundColor Red; exit }
$frameMs = 1000.0 / 120
$n = 0; $warn = 0; $bad = 0; $fpsLow = 0; $rs = 0
Write-Host "Monitorando $log" -ForegroundColor Cyan
Write-Host "Cada linha = janela de 5 s. 'pico' = maior atraso entre frame decodificado e exibido."
Write-Host "Verde: ok | Amarelo: 1-2 frames | Vermelho: travada visivel (> 2 frames)`n"
try {
  Get-Content -Path $log -Tail 0 -Wait | ForEach-Object {
    $l = $_
    if ($l -match 'video "([\d.]+)"/s \(publish.{1,3}present avg "([\d.]+)" ms, max "([\d.]+)".*vsync (\w+)') {
      $fps = [double]$matches[1]; $avg = [double]$matches[2]; $max = [double]$matches[3]; $vs = $matches[4]
      if ($fps -lt 1) { return }
      $n++; $t = $l.Substring(12, 8); $c = 'Green'; $tag = 'ok'
      if ($max -gt $frameMs)   { $c = 'Yellow'; $tag = 'micro-tranco'; $warn++ }
      if ($max -gt 2*$frameMs) { $c = 'Red'; $tag = 'TRAVADA'; $bad++ }
      if ($fps -lt 119.5) { $fpsLow++; $tag += ' fps-baixo' }
      Write-Host ("{0}  fps {1,6:N1}  media {2,5:N1} ms  pico {3,6:N1} ms  vsync {4,-3}  {5}" -f $t,$fps,$avg,$max,$vs,$tag) -ForegroundColor $c
    }
    elseif ($l -match '_marks group') { $rs++ ; if ($rs % 200 -eq 1) { Write-Host ("{0}  >> erros de montagem de frame (RS): {1} ate agora" -f $l.Substring(12,8),$rs) -ForegroundColor Magenta } }
    elseif ($l -match 'Request keyframe') { Write-Host ("{0}  >> keyframe pedido (perda de pacote / imagem corrompida)" -f $l.Substring(12,8)) -ForegroundColor Magenta }
    elseif ($l -match 'Streaming over "(\w+)"') { Write-Host ("  >> Conexao: {0}" -f $matches[1]) -ForegroundColor Cyan }
    elseif ($l -match 'Sending refresh rate.*"value":([\d.]+)') { Write-Host ("  >> Monitor reportado: {0} Hz" -f $matches[1]) -ForegroundColor Cyan }
    elseif ($l -match 'VSync (on|off) requested') { Write-Host ("  >> VSync {0}" -f $matches[1]) -ForegroundColor Cyan }
    elseif ($l -match 'RHI: "([^"]+)"') { Write-Host ("  >> Modo de exibicao: {0}" -f $matches[1]) -ForegroundColor Cyan }
    elseif ($l -match 'rx gap max ([\d.]+) ms') { $g=[double]$matches[1]; if ($g -gt 40) { Write-Host ("{0}  >> rede: rajada/atraso de pacotes ate {1} ms" -f $l.Substring(12,8),$g) -ForegroundColor Magenta } }
  }
}
finally {
  if ($n -gt 0) {
    Write-Host "`n===== RESUMO =====" -ForegroundColor Cyan
    Write-Host ("Janelas de 5 s: {0} | com micro-tranco: {1} ({2:N0}%) | com travada > 2 frames: {3} ({4:N0}%) | fps < 119.5: {5} | erros RS: {6}" -f $n,$warn,(100*$warn/$n),$bad,(100*$bad/$n),$fpsLow,$rs)
  }
}

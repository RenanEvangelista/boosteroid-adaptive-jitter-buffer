# Live monitor for Boosteroid's own log (bstr_client.log).
# Every 5 s shows video fps, decode-to-present delay, VSync, keyframe requests
# and network bursts. Ctrl+C to stop and see the summary.
$log = Join-Path $env:LOCALAPPDATA "Boosteroid Games S.R.L\bstr_client.log"
if (-not (Test-Path $log)) { Write-Host "Log not found: $log" -ForegroundColor Red; exit }
$frameMs = 1000.0 / 120
$n = 0; $warn = 0; $bad = 0; $fpsLow = 0; $rs = 0
Write-Host "Watching $log" -ForegroundColor Cyan
Write-Host "Each line = 5 s window. 'peak' = largest delay between a frame being decoded and presented."
Write-Host "Green: ok | Yellow: 1-2 frames | Red: visible hitch (> 2 frames)`n"
try {
  Get-Content -Path $log -Tail 0 -Wait | ForEach-Object {
    $l = $_
    if ($l -match 'video "([\d.]+)"/s \(publish.{1,3}present avg "([\d.]+)" ms, max "([\d.]+)".*vsync (\w+)') {
      $fps = [double]$matches[1]; $avg = [double]$matches[2]; $max = [double]$matches[3]; $vs = $matches[4]
      if ($fps -lt 1) { return }
      $n++; $t = $l.Substring(12, 8); $c = 'Green'; $tag = 'ok'
      if ($max -gt $frameMs)   { $c = 'Yellow'; $tag = 'micro-stutter'; $warn++ }
      if ($max -gt 2*$frameMs) { $c = 'Red'; $tag = 'HITCH'; $bad++ }
      if ($fps -lt 119.5) { $fpsLow++; $tag += ' low-fps' }
      Write-Host ("{0}  fps {1,6:N1}  avg {2,5:N1} ms  peak {3,6:N1} ms  vsync {4,-3}  {5}" -f $t,$fps,$avg,$max,$vs,$tag) -ForegroundColor $c
    }
    elseif ($l -match '_marks group') { $rs++ ; if ($rs % 200 -eq 1) { Write-Host ("{0}  >> frame reassembly (RS) errors so far: {1}" -f $l.Substring(12,8),$rs) -ForegroundColor Magenta } }
    elseif ($l -match 'Request keyframe') { Write-Host ("{0}  >> keyframe requested (packet loss / corrupted picture)" -f $l.Substring(12,8)) -ForegroundColor Magenta }
    elseif ($l -match 'Streaming over "(\w+)"') { Write-Host ("  >> Connection: {0}" -f $matches[1]) -ForegroundColor Cyan }
    elseif ($l -match 'Sending refresh rate.*"value":([\d.]+)') { Write-Host ("  >> Reported monitor refresh: {0} Hz" -f $matches[1]) -ForegroundColor Cyan }
    elseif ($l -match 'VSync (on|off) requested') { Write-Host ("  >> VSync {0}" -f $matches[1]) -ForegroundColor Cyan }
    elseif ($l -match 'RHI: "([^"]+)"') { Write-Host ("  >> Presentation mode: {0}" -f $matches[1]) -ForegroundColor Cyan }
    elseif ($l -match 'rx gap max ([\d.]+) ms') { $g=[double]$matches[1]; if ($g -gt 40) { Write-Host ("{0}  >> network: packet burst/delay up to {1} ms" -f $l.Substring(12,8),$g) -ForegroundColor Magenta } }
  }
}
finally {
  if ($n -gt 0) {
    Write-Host "`n===== SUMMARY =====" -ForegroundColor Cyan
    Write-Host ("5 s windows: {0} | with micro-stutter: {1} ({2:N0}%) | with hitch > 2 frames: {3} ({4:N0}%) | fps < 119.5: {5} | RS errors: {6}" -f $n,$warn,(100*$warn/$n),$bad,(100*$bad/$n),$fpsLow,$rs)
  }
}

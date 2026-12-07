# Analyzes a PresentMon CSV and shows how regularly frames reach the screen.
# Usage: analyze_presentmon.ps1 file.csv [process]
param([Parameter(Mandatory=$true)][string]$File, [string]$Process = "")
$inv = [Globalization.CultureInfo]::InvariantCulture
$rows = Import-Csv $File
if ($Process -eq "") {
  $Process = ($rows | Where-Object { $_.Application -in @('Boosteroid.exe','GeForceNOW.exe','chrome.exe','msedge.exe') } |
    Group-Object Application | Sort-Object Count -Descending | Select-Object -First 1).Name
}
$rows = @($rows | Where-Object { $_.Application -eq $Process })
if ($rows.Count -eq 0) { Write-Host "No frames from '$Process' in this file." -ForegroundColor Red; exit }
$mode = $rows | Group-Object PresentMode, SyncInterval, AllowsTearing | Sort-Object Count -Descending | Select-Object -First 1
$rows = @($rows | Where-Object { "$($_.PresentMode), $($_.SyncInterval), $($_.AllowsTearing)" -eq $mode.Name })
# intervals between display changes; merge UI-only re-presents (< 4 ms)
$m = New-Object System.Collections.Generic.List[double]; $acc = 0.0; $sum = 0.0
foreach ($r in $rows) {
  if ($r.MsBetweenDisplayChange -in @('NA','')) { continue }
  $x = [double]::Parse($r.MsBetweenDisplayChange, $inv)
  if ($x -ge 40) { continue }
  $sum += $x; $acc += $x
  if ($acc -ge 4) { $m.Add($acc); $acc = 0 }
}
if ($m.Count -lt 50) { Write-Host "Not enough frames to analyze." -ForegroundColor Red; exit }
$s = $m.ToArray(); [Array]::Sort($s); $k = $s.Length; $dur = $sum / 1000
$off = ($s | Where-Object { [math]::Abs($_ - 8.33) -gt 2 }).Count
$rep = ($s | Where-Object { $_ -gt 14 -and $_ -lt 20 }).Count
$u = @($rows | Where-Object { $_.MsUntilDisplayed -notin @('NA','') } | ForEach-Object { [double]::Parse($_.MsUntilDisplayed, $inv) }); [Array]::Sort($u)
Write-Host ""
Write-Host ("Process: {0}  |  mode: {1}  |  {2:N0} s, {3:N1} display changes/s" -f $Process, $mode.Name, $dur, ($k / $dur)) -ForegroundColor Cyan
Write-Host ([string]::Format($inv, "Frame interval (p5 / median / p95): {0:N2} / {1:N2} / {2:N2} ms   (ideal at 120 fps: 8.33)", $s[[int]($k*0.05)], $s[[int]($k*0.5)], $s[[int]($k*0.95)]))
Write-Host ([string]::Format($inv, "Frames off-cadence (> 2 ms off): {0:N2}%", 100.0*$off/$k))
Write-Host ([string]::Format($inv, "Repeated frames (~16 ms on screen): {0:N2} per second", $rep/$dur))
if ($u.Length) { Write-Host ([string]::Format($inv, "App present to screen (median): {0:N1} ms", $u[[int]($u.Length*0.5)])) }
Write-Host ""
Write-Host "Measured reference: GeForce Now ~0.03% off-cadence; Boosteroid stock ~8.6%; Boosteroid with pacer + VSync at 120 Hz ~0.1%."

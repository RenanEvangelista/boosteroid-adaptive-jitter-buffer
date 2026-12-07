# Analisa um CSV do PresentMon e mostra a regularidade com que os frames
# aparecem na tela. Uso: analisar_presentmon.ps1 arquivo.csv [processo]
param([Parameter(Mandatory=$true)][string]$Arquivo, [string]$Processo = "")
$rows = Import-Csv $Arquivo
if ($Processo -eq "") {
  $Processo = ($rows | Where-Object { $_.Application -in @('Boosteroid.exe','GeForceNOW.exe','chrome.exe','msedge.exe') } |
    Group-Object Application | Sort-Object Count -Descending | Select-Object -First 1).Name
}
$rows = @($rows | Where-Object { $_.Application -eq $Processo })
if ($rows.Count -eq 0) { Write-Host "Nenhum frame de '$Processo' no arquivo." -ForegroundColor Red; exit }
$modo = $rows | Group-Object PresentMode, SyncInterval, AllowsTearing | Sort-Object Count -Descending | Select-Object -First 1
$rows = @($rows | Where-Object { "$($_.PresentMode), $($_.SyncInterval), $($_.AllowsTearing)" -eq $modo.Name })
# intervalos entre trocas de imagem; junta reapresentacoes da interface (< 4 ms)
$m = New-Object System.Collections.Generic.List[double]; $acc = 0.0; $soma = 0.0
foreach ($r in $rows) {
  if ($r.MsBetweenDisplayChange -in @('NA','')) { continue }
  $x = [double]::Parse($r.MsBetweenDisplayChange, [Globalization.CultureInfo]::InvariantCulture)
  if ($x -ge 40) { continue }
  $soma += $x; $acc += $x
  if ($acc -ge 4) { $m.Add($acc); $acc = 0 }
}
if ($m.Count -lt 50) { Write-Host "Poucos frames para analisar." -ForegroundColor Red; exit }
$s = $m.ToArray(); [Array]::Sort($s); $k = $s.Length; $dur = $soma / 1000
$fora = ($s | Where-Object { [math]::Abs($_ - 8.33) -gt 2 }).Count
$rep  = ($s | Where-Object { $_ -gt 14 -and $_ -lt 20 }).Count
$u = @($rows | Where-Object { $_.MsUntilDisplayed -notin @('NA','') } | ForEach-Object { [double]::Parse($_.MsUntilDisplayed, [Globalization.CultureInfo]::InvariantCulture) }); [Array]::Sort($u)
$ci = [Globalization.CultureInfo]::GetCultureInfo('pt-BR')
Write-Host ""
Write-Host ("Processo: {0}  |  modo: {1}  |  {2:N0} s, {3:N1} trocas de imagem/s" -f $Processo, $modo.Name, $dur, ($k / $dur)) -ForegroundColor Cyan
Write-Host ([string]::Format($ci, "Intervalo entre frames (p5 / mediana / p95): {0:N2} / {1:N2} / {2:N2} ms   (ideal a 120 fps: 8,33)", $s[[int]($k*0.05)], $s[[int]($k*0.5)], $s[[int]($k*0.95)]))
Write-Host ([string]::Format($ci, "Frames fora do ritmo (> 2 ms de diferenca): {0:N2}%", 100.0*$fora/$k))
Write-Host ([string]::Format($ci, "Frames repetidos (~16 ms na tela): {0:N2} por segundo", $rep/$dur))
if ($u.Length) { Write-Host ([string]::Format($ci, "Do pedido do app ate a tela (mediana): {0:N1} ms", $u[[int]($u.Length*0.5)])) }
Write-Host ""
Write-Host "Referencia medida: GeForce Now ~0,03% fora do ritmo; Boosteroid sem ajustes ~8,6%; Boosteroid com pacer + VSync 120 Hz ~0,1%."

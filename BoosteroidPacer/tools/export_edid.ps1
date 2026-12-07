# Reads (read-only) your monitors' EDIDs from the Windows registry and shows
# whether the monitor advertises FreeSync over the current connection and its VRR range.
$dest = Join-Path $PSScriptRoot "edid"
New-Item -ItemType Directory -Force -Path $dest | Out-Null
Get-ChildItem "HKLM:\SYSTEM\CurrentControlSet\Enum\DISPLAY" | ForEach-Object {
  $model = $_.PSChildName
  Get-ChildItem $_.PSPath | ForEach-Object {
    $e = (Get-ItemProperty -Path (Join-Path $_.PSPath "Device Parameters") -ErrorAction SilentlyContinue).EDID
    if (-not $e) { return }
    [IO.File]::WriteAllBytes((Join-Path $dest ("{0}_{1}.bin" -f $model, $_.PSChildName.Replace('&','_'))), $e)
    $name = ""; $lim = ""
    for ($o = 54; $o -le 108; $o += 18) {
      if ($e[$o] -eq 0 -and $e[$o+1] -eq 0 -and $e[$o+2] -eq 0) {
        if ($e[$o+3] -eq 0xFC) { $name = ([Text.Encoding]::ASCII.GetString($e, $o+5, 13)).Split("`n")[0].Trim() }
        if ($e[$o+3] -eq 0xFD) { $lim = "{0}-{1} Hz" -f $e[$o+5], $e[$o+6] }
      }
    }
    $fs = "not advertised"
    for ($b = 1; ($b + 1) * 128 -le $e.Length; $b++) {
      $base = $b * 128
      if ($e[$base] -ne 2) { continue }
      $dtd = $e[$base + 2]; $i = 4
      while ($i -lt $dtd -and $i -lt 127) {
        $tag = $e[$base + $i] -shr 5; $len = $e[$base + $i] -band 31
        if ($tag -eq 3 -and $len -ge 7) {
          $oui = $e[$base+$i+1] + ($e[$base+$i+2] -shl 8) + ($e[$base+$i+3] -shl 16)
          if ($oui -eq 0x00001A) { $fs = "FreeSync v{0}, range {1}-{2} Hz" -f $e[$base+$i+4], $e[$base+$i+6], $e[$base+$i+7] }
        }
        $i += 1 + $len
      }
    }
    Write-Host ("{0,-10} {1,-18} limits {2,-12} | FreeSync: {3}" -f $model, $name, $lim, $fs)
  }
}
Write-Host "`n(Monitors connected in the past are listed too. Raw EDIDs copied to: $dest)"

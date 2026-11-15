# A time series of one game's memory, every two seconds, as CSV: working set, private commit, dedicated and shared
# video memory of the game, the card's total, the machine's free RAM and commit. Ends when the game has exited.
#   powershell -File mem_watch.ps1 -Match Games.WaybillTest -Out C:\ttd\tmp\mem_<label>.csv [-Seconds 1800]
param([int]$Seconds = 1800, [string]$Match = "WaybillTest", [string]$Out = "C:\ttd\tmp\mem.csv")
"t_s,ws_mb,private_mb,peak_ws_mb,gpu_ded_mb,gpu_shared_mb,card_ded_mb,free_ram_mb,sys_commit_mb" | Set-Content $Out
$t0 = Get-Date; $seen = 0; $gone = 0
while (((Get-Date) - $t0).TotalSeconds -lt $Seconds) {
  $ids = @(Get-CimInstance Win32_Process | Where-Object { $_.Name -match "^(Waybill|UnrealEditor)" -and ("" + $_.CommandLine) -match $Match } | ForEach-Object { $_.ProcessId })
  if ($ids.Count) {
    $seen++; $gone = 0
    $p = Get-Process -Id $ids -ErrorAction SilentlyContinue
    $ws = ($p | Measure-Object WorkingSet64 -Sum).Sum; $pr = ($p | Measure-Object PrivateMemorySize64 -Sum).Sum; $pk = ($p | Measure-Object PeakWorkingSet64 -Sum).Sum
    $d = (Get-Counter "\GPU Process Memory(*)\Dedicated Usage", "\GPU Process Memory(*)\Shared Usage" -ErrorAction SilentlyContinue).CounterSamples
    $ded = 0; $sh = 0; $all = 0
    foreach ($s in $d) {
      $id = [int](($s.InstanceName -split "_")[1]); $mine = $ids -contains $id
      if ($s.Path -match "dedicated") { $all += $s.CookedValue; if ($mine) { $ded += $s.CookedValue } } elseif ($mine) { $sh += $s.CookedValue }
    }
    $os = Get-CimInstance Win32_OperatingSystem
    $line = "{0},{1},{2},{3},{4},{5},{6},{7},{8}" -f [int]((Get-Date) - $t0).TotalSeconds, [int]($ws/1MB), [int]($pr/1MB), [int]($pk/1MB), [int]($ded/1MB), [int]($sh/1MB), [int]($all/1MB), [int]($os.FreePhysicalMemory/1KB), [int](($os.TotalVirtualMemorySize - $os.FreeVirtualMemory)/1KB)
    Add-Content $Out $line
  } elseif ($seen -gt 0) { $gone++; if ($gone -gt 5) { break } }
  Start-Sleep 2
}

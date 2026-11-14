# GPU soak on a packaged build (look engineer): a perf run of the game with a GPU memory and load sampler beside it.
#   tdr_run.ps1 -Label <l> -Seconds <s> -GameDir <dir> -Extra "<game args>"
param([Parameter(Mandatory)][string]$Label, [int]$Seconds = 2100, [string]$GameDir = "C:\Games\WaybillTdr", [string]$Extra = "", [int]$ResX = 2560, [int]$ResY = 1440)
$env:WB_GAME_DIR = $GameDir
$env:WB_CAPTURE_DIR = "C:\ttd\captures-look"
$out = "C:\ttd\captures-look\$Label"
New-Item -ItemType Directory -Force $out | Out-Null
$sampler = Start-Job -ScriptBlock {
  param($File)
  "time,adapter_dedicated_gb,adapter_shared_gb,process_dedicated_gb,gpu3d_pct,commit_free_gb,signalrgb_commit_gb" | Out-File $File -Encoding ascii
  while ($true) {
    try {
      $c = (Get-Counter '\GPU Adapter Memory(*)\Dedicated Usage', '\GPU Adapter Memory(*)\Shared Usage', '\GPU Process Memory(*)\Dedicated Usage', '\GPU Engine(*engtype_3D)\Utilization Percentage' -ErrorAction SilentlyContinue).CounterSamples
      $ded = ($c | Where-Object { $_.Path -like '*adapter memory*dedicated*' } | Measure-Object CookedValue -Maximum).Maximum / 1GB
      $sha = ($c | Where-Object { $_.Path -like '*adapter memory*shared*' } | Measure-Object CookedValue -Maximum).Maximum / 1GB
      $pro = ($c | Where-Object { $_.Path -like '*process memory*' } | Measure-Object CookedValue -Maximum).Maximum / 1GB
      $u3d = ($c | Where-Object { $_.Path -like '*engine*' } | Measure-Object CookedValue -Sum).Sum
      $free = (Get-CimInstance Win32_OperatingSystem).FreeVirtualMemory / 1MB
      $srgb = ((Get-Process SignalRgb -ErrorAction SilentlyContinue | Measure-Object PagedMemorySize64 -Sum).Sum) / 1GB
      $inv = [Globalization.CultureInfo]::InvariantCulture
      [string]::Format($inv, "{0},{1:F2},{2:F2},{3:F2},{4:F0},{5:F1},{6:F2}", (Get-Date -Format "HH:mm:ss"), $ded, $sha, $pro, [Math]::Min($u3d, 100), $free, $srgb) | Out-File $File -Append -Encoding ascii
    } catch { }
    Start-Sleep -Seconds 2
  }
} -ArgumentList "$out\gpu_sampler.csv"
& C:\dev\ttd-next-look\game\Tools\Pc\run.ps1 -Label $Label -Mode perf -Seconds $Seconds -ResX $ResX -ResY $ResY -Extra $Extra
Stop-Job $sampler; Remove-Job $sampler -Force
# the CSV profile of the run (per-pass GPU times per frame)
$csv = Get-ChildItem "$GameDir\Windows\Waybill\Saved\Profiling\CSV" -Filter *.csv -ErrorAction SilentlyContinue | Sort-Object LastWriteTime -Descending | Select-Object -First 1
if ($csv) { Copy-Item $csv.FullName "$out\profile.csv"; "profile: $($csv.Name) $([int]($csv.Length/1MB)) MB" } else { "no CSV profile found" }
# what Windows logged about the display driver while it ran
Get-WinEvent -FilterHashtable @{ LogName = 'System'; StartTime = (Get-Date).AddSeconds(-($Seconds + 900)) } -ErrorAction SilentlyContinue | Where-Object { $_.Id -in 4101, 141, 117, 41, 6008 -or $_.ProviderName -match 'Display|amdkmdag|LiveKernel' } | ForEach-Object { "EVENT " + $_.TimeCreated.ToString('HH:mm:ss') + " " + $_.Id + " " + $_.ProviderName }
Get-ChildItem C:\Windows\LiveKernelReports -Recurse -File -ErrorAction SilentlyContinue | Where-Object { $_.LastWriteTime -gt (Get-Date).AddSeconds(-($Seconds + 900)) } | ForEach-Object { "DUMP " + $_.FullName }

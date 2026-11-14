# The black-screen hunt (look engineer): the packaged game windowed on the desktop as the player runs it, the zoom stress
# driving the camera, the desktop recorded beside it (desktop duplication), GPU memory sampled. Runs in the
# interactive session through a scheduled task. Leaves done.txt when finished.
param([string]$Label = "tdr-win", [int]$Seconds = 900, [string]$GameDir = "C:\Games\WaybillTdr", [string]$Extra = "")
$out = "C:\ttd\captures-look\$Label"
New-Item -ItemType Directory -Force $out | Out-Null
Remove-Item "$out\done.txt", "$out\desktop.mkv", "$out\Waybill.log", "$out\report.json" -ErrorAction SilentlyContinue
Remove-Item "$GameDir\Windows\Waybill\Saved\Profiling\CSV\*.csv" -ErrorAction SilentlyContinue
"start $(Get-Date -Format HH:mm:ss)" | Out-File "$out\timeline.txt" -Encoding ascii
$sampler = Start-Job -ScriptBlock {
  param($File)
  "time,adapter_dedicated_gb,process_dedicated_gb,gpu3d_pct,commit_free_gb,signalrgb_vram_gb,other_gpu_procs" | Out-File $File -Encoding ascii
  $inv = [Globalization.CultureInfo]::InvariantCulture
  while ($true) {
    try {
      $c = (Get-Counter '\GPU Adapter Memory(*)\Dedicated Usage', '\GPU Process Memory(*)\Dedicated Usage', '\GPU Engine(*engtype_3D)\Utilization Percentage' -ErrorAction SilentlyContinue).CounterSamples
      $ded = ($c | Where-Object { $_.Path -like '*adapter memory*' } | Measure-Object CookedValue -Maximum).Maximum / 1GB
      $pro = ($c | Where-Object { $_.Path -like '*process memory*' } | Measure-Object CookedValue -Maximum).Maximum / 1GB
      $u3d = ($c | Where-Object { $_.Path -like '*engine*' } | Measure-Object CookedValue -Sum).Sum
      $free = (Get-CimInstance Win32_OperatingSystem).FreeVirtualMemory / 1MB
      $srgbPid = (Get-Process SignalRgb -ErrorAction SilentlyContinue | Select-Object -First 1).Id
      $srgb = 0; $others = @()
      foreach ($s in ($c | Where-Object { $_.Path -like '*process memory*' -and $_.CookedValue -gt 300MB })) {
        if ($s.InstanceName -match 'pid_(\d+)') { $id = [int]$Matches[1]; if ($id -eq $srgbPid) { $srgb = $s.CookedValue / 1GB } else { $pn = (Get-Process -Id $id -ErrorAction SilentlyContinue).ProcessName; if ($pn -and $pn -notmatch 'Waybill|dwm') { $others += $pn } } }
      }
      [string]::Format($inv, "{0},{1:F2},{2:F2},{3:F0},{4:F1},{5:F2},{6}", (Get-Date -Format "HH:mm:ss.f"), $ded, $pro, [Math]::Min($u3d, 100), $free, $srgb, ($others -join ' ')) | Out-File $File -Append -Encoding ascii
    } catch { }
    Start-Sleep -Milliseconds 1000
  }
} -ArgumentList "$out\gpu_sampler.csv"
# the desktop, as the monitor shows it: 30 frames a second, the clock burned in so frames can be matched to the log
$ff = Start-Process ffmpeg -ArgumentList "-y -loglevel warning -f lavfi -i ddagrab=output_idx=0:framerate=30 -vf hwdownload,format=bgra,scale=1720:-2 -c:v h264_amf -usage transcoding -quality speed -rc cqp -qp_i 26 -qp_p 28 `"$out\desktop.mkv`"" -PassThru -WindowStyle Hidden -RedirectStandardError "$out\ffmpeg.txt"
Start-Sleep -Seconds 2
"desktop recording from $(Get-Date -Format HH:mm:ss.fff)" | Out-File "$out\timeline.txt" -Append -Encoding ascii
$exe = Join-Path $GameDir "Windows\Waybill\Binaries\Win64\Waybill.exe"
$a = @("Waybill", "-windowed", "-ResX=2560", "-ResY=1440", "-WinX=440", "-WinY=0", "-map=marlvale", "-wbmode=perf", "-wbseconds=$Seconds", "-wbout=$out",
       "-shots=$out\shots.txt", "-log", "-abslog=$out\Waybill.log", "-gpucrashdebugging", "-csvGpuStats", "-csvCaptureFrames=600000", "-dpcvars=r.GPUStatsEnabled=1,r.GPUCsvStatsEnabled=1")
if ($Extra) { $a += $Extra.Split(" ", [StringSplitOptions]::RemoveEmptyEntries) }
$g = Start-Process $exe -ArgumentList $a -PassThru
"game pid $($g.Id) at $(Get-Date -Format HH:mm:ss.fff)" | Out-File "$out\timeline.txt" -Append -Encoding ascii
$null = $g.WaitForExit(($Seconds + 600) * 1000)
if (-not $g.HasExited) { $g.Kill(); "TIMEOUT: game killed" | Out-File "$out\timeline.txt" -Append -Encoding ascii }
"game exit $($g.ExitCode) at $(Get-Date -Format HH:mm:ss.fff)" | Out-File "$out\timeline.txt" -Append -Encoding ascii
Start-Sleep -Seconds 2
Stop-Process -Id $ff.Id -ErrorAction SilentlyContinue
Stop-Job $sampler; Remove-Job $sampler -Force
$csv = Get-ChildItem "$GameDir\Windows\Waybill\Saved\Profiling\CSV" -Filter *.csv -ErrorAction SilentlyContinue | Sort-Object LastWriteTime -Descending | Select-Object -First 1
if ($csv) { Copy-Item $csv.FullName "$out\profile.csv" }
Get-WinEvent -FilterHashtable @{ LogName = 'System'; StartTime = (Get-Date).AddSeconds(-($Seconds + 600)) } -ErrorAction SilentlyContinue | Where-Object { $_.Id -in 4101, 141, 117, 41, 6008 -or $_.ProviderName -match 'Display|amdkmdag|LiveKernel|dxgkrnl' } | ForEach-Object { "EVENT " + $_.TimeCreated.ToString('HH:mm:ss') + " " + $_.Id + " " + $_.ProviderName } | Out-File "$out\timeline.txt" -Append -Encoding ascii
"done $(Get-Date -Format HH:mm:ss)" | Out-File "$out\done.txt" -Encoding ascii

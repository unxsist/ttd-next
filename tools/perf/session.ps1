# One measured game on the build PC's desktop, as the player plays it (perf-gpu, quality pass): borderless at the monitor's size,
# the interface on, the graphics settings as made (Ultra) unless -Settings names a file. Started by tools/perf/gate.sh
# through a scheduled task in the interactive session (elevated, for PresentMon), never by hand while the player plays.
#
# Beside the game: PresentMon (every present: what the monitor is given, what FreeSync sees), the memory sampler
# (tools/mem/mem_watch.ps1), and with -Csv Unreal's CSV profile with per-pass GPU times (not in a Shipping build).
# the player's own GameUserSettings.ini and settings.json are moved aside for the run and put back after, always.
# Leaves done.txt in the out folder.
param(
  [string]$Label = "perf",
  [string]$GameDir = "C:\Games\WaybillPerf",
  [string]$Load = "",            # a save to load (-load=)
  [string]$Shots = "",           # a director shot list (-wbmode=perf -shots=)
  [string]$Mode = "perf",        # perf: frame times; shots: a still per shot
  [string]$Script = "",          # an interface script instead (-wbuiscript=)
  [int]$Seconds = 120,           # the director's measured seconds (the shot list's length)
  [string]$Res = "3440x1440",
  [int]$VSync = 0,               # 0: uncapped, to see the headroom; 1: as the player plays (vsync on, 60 Hz)
  [string]$Settings = "",        # a settings.json for the game (a preset), else none: the game as made
  [switch]$Csv,
  [string]$Extra = "",
  [int]$TimeoutSec = 900
)
$ErrorActionPreference = "Continue"
$out = "C:\ttd\perf\$Label"
New-Item -ItemType Directory -Force $out | Out-Null
Remove-Item "$out\done.txt", "$out\present.csv", "$out\profile.csv", "$out\report.json", "$out\mem.csv", "$out\Waybill.log" -ErrorAction SilentlyContinue
function Log([string]$s) { "$(Get-Date -Format HH:mm:ss.fff) $s" | Out-File "$out\timeline.txt" -Append -Encoding ascii }
"" | Out-File "$out\timeline.txt" -Encoding ascii
$win = Join-Path $GameDir "Windows"
$exe = Get-ChildItem (Join-Path $win "Waybill\Binaries\Win64") -Filter "Waybill*.exe" | Where-Object { $_.Name -in @("Waybill.exe", "Waybill-Win64-Shipping.exe", "Waybill-Win64-Test.exe") } | Sort-Object LastWriteTime -Descending | Select-Object -First 1
if (-not $exe) { Log "no game in $GameDir"; "done (no game)" | Out-File "$out\done.txt"; exit 1 }
$shipping = $exe.Name -match "Shipping"
# A Shipping game keeps its Saved folder in %LOCALAPPDATA%\Waybill (the player's own); the others beside the game.
$saved = if ($shipping) { Join-Path $env:LOCALAPPDATA "Waybill\Saved" } else { Join-Path $win "Waybill\Saved" }
$ini = Join-Path $saved "Config\Windows\GameUserSettings.ini"
$ui = Join-Path $saved "Ui\settings.json"
$uis = Join-Path $saved "Ui\settings.script.json"   # what a scripted run reads instead
$aside = "$out\aside"; New-Item -ItemType Directory -Force $aside | Out-Null
foreach ($f in @($ini, $ui, $uis)) { if (Test-Path $f) { Copy-Item $f (Join-Path $aside ((Split-Path $f -Leaf) + ".orig")) -Force } }
$had = @{ ini = (Test-Path $ini); ui = (Test-Path $ui); uis = (Test-Path $uis) }
Log "game $($exe.FullName) (shipping $shipping), saved $saved, had ini $($had.ini) ui $($had.ui)"
try {
  $rx, $ry = $Res -split "x"
  # borderless takes the desktop's size (3440 x 1440 on the build PC); any other size is a window of that size
  $wm = if ($Res -eq "3440x1440") { 1 } else { 2 }
  New-Item -ItemType Directory -Force (Split-Path $ini) | Out-Null
  @"
[/Script/Engine.GameUserSettings]
bUseVSync=$(if ($VSync) { 'True' } else { 'False' })
bUseDynamicResolution=False
ResolutionSizeX=$rx
ResolutionSizeY=$ry
LastUserConfirmedResolutionSizeX=$rx
LastUserConfirmedResolutionSizeY=$ry
FullscreenMode=$wm
LastConfirmedFullscreenMode=$wm
PreferredFullscreenMode=$wm
FrameRateLimit=0.000000
Version=5

[ScalabilityGroups]
sg.ResolutionQuality=100
sg.ViewDistanceQuality=3
sg.AntiAliasingQuality=3
sg.ShadowQuality=3
sg.GlobalIlluminationQuality=3
sg.ReflectionQuality=3
sg.PostProcessQuality=3
sg.TextureQuality=3
sg.EffectsQuality=3
sg.FoliageQuality=3
sg.ShadingQuality=3
sg.LandscapeQuality=3
"@ | Set-Content $ini -Encoding ascii
  Remove-Item $ui, $uis -ErrorAction SilentlyContinue
  if ($Settings) { New-Item -ItemType Directory -Force (Split-Path $ui) | Out-Null; Copy-Item $Settings $ui -Force; Copy-Item $Settings $uis -Force }
  if ($Csv) { Remove-Item (Join-Path $win "Waybill\Saved\Profiling\CSV\*.csv") -ErrorAction SilentlyContinue }

  $a = @("-log", "-abslog=$out\Waybill.log", "-wbout=$out", "-nosplash", "-ResX=$rx", "-ResY=$ry", "-WinX=0", "-WinY=0")
  if ($Load) { $a += "-load=$Load" }
  if ($Shots) { $a += @("-wbmode=$Mode", "-wbseconds=$Seconds", "-shots=$Shots") }
  if ($Script) { $a += "-wbuiscript=$Script" }
  if ($Csv) { $a += @("-csvGpuStats", "-csvCaptureFrames=600000", "-dpcvars=r.GPUStatsEnabled=1,r.GPUCsvStatsEnabled=1") }
  if ($Extra) { $a += $Extra.Split(" ", [StringSplitOptions]::RemoveEmptyEntries) }
  $mem = Start-Process powershell -ArgumentList @("-NoProfile", "-ExecutionPolicy", "Bypass", "-File", "$out\mem_watch.ps1", "-Seconds", "$($TimeoutSec + 60)", "-Match", (Split-Path $GameDir -Leaf), "-Out", "$out\mem.csv") -PassThru -WindowStyle Hidden
  $pm = Start-Process "C:\ttd\tools\presentmon\PresentMon.exe" -ArgumentList @("--process_name", $exe.Name, "--output_file", "$out\present.csv", "--qpc_time_ms", "--no_console_stats", "--terminate_on_proc_exit", "--session_name", "WbPerf_$Label", "--stop_existing_session") -PassThru -WindowStyle Hidden -RedirectStandardOutput "$out\presentmon.out.txt" -RedirectStandardError "$out\presentmon.err.txt"
  Start-Sleep -Seconds 1
  $t0 = Get-Date
  $g = Start-Process $exe.FullName -ArgumentList $a -PassThru
  Log "game pid $($g.Id): $($a -join ' ')"
  Log "presentmon pid $($pm.Id), running $(-not $pm.HasExited); elevated $(([Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator))"
  if (-not $g.WaitForExit($TimeoutSec * 1000)) { $g.Kill(); Log "TIMEOUT: game killed" }
  Log "game exit $($g.ExitCode) after $([int]((Get-Date) - $t0).TotalSeconds) s"
  Start-Sleep -Seconds 3
  if (-not $pm.HasExited) { Stop-Process -Id $pm.Id -ErrorAction SilentlyContinue }
  if (-not $mem.HasExited) { Stop-Process -Id $mem.Id -ErrorAction SilentlyContinue }
  if ($Csv) {
    $c = Get-ChildItem (Join-Path $win "Waybill\Saved\Profiling\CSV") -Filter *.csv -ErrorAction SilentlyContinue | Sort-Object LastWriteTime -Descending | Select-Object -First 1
    if ($c) { Move-Item $c.FullName "$out\profile.csv" -Force }
  }
  Get-ChildItem $out -Recurse -Filter "perf_*.json" -ErrorAction SilentlyContinue | Out-Null
  Get-WinEvent -FilterHashtable @{ LogName = 'System'; StartTime = $t0 } -ErrorAction SilentlyContinue | Where-Object { $_.Id -in 4101, 141, 117 -or $_.ProviderName -match 'amdkmdag|dxgkrnl' } | ForEach-Object { Log ("EVENT " + $_.TimeCreated.ToString('HH:mm:ss') + " " + $_.Id + " " + $_.ProviderName) }
}
finally {
  # the player's own settings back, exactly as they were.
  if ($had.ini) { Copy-Item (Join-Path $aside "GameUserSettings.ini.orig") $ini -Force } else { Remove-Item $ini -ErrorAction SilentlyContinue }
  if ($had.ui) { Copy-Item (Join-Path $aside "settings.json.orig") $ui -Force } else { Remove-Item $ui -ErrorAction SilentlyContinue }
  if ($had.uis) { Copy-Item (Join-Path $aside "settings.script.json.orig") $uis -Force } else { Remove-Item $uis -ErrorAction SilentlyContinue }
  Log "settings put back"
  # the gate's player lock goes with the measurement, whatever happened to the gate on the small machine
  $pl = "C:\ttd\locks\player.lock"
  if ((Test-Path $pl) -and ((Get-Content $pl -Raw) -match "^perf ")) { Remove-Item $pl -ErrorAction SilentlyContinue; Log "player.lock removed" }
  "done $(Get-Date -Format HH:mm:ss)" | Out-File "$out\done.txt" -Encoding ascii
}

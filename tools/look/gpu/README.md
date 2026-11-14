# GPU and stall hunting on the build PC (look engineer)

These are the tools of the black-screen investigation of 14 November 2026 (the working notes, section 3).
They run a packaged build on the build PC under a camera that moves like a player's, only harder, and record
every frame's game, render and GPU time, per-pass GPU times, and the GPU memory of every process.

| File | What |
|---|---|
| `windowed.ps1` | The packaged game windowed on the real desktop, as a player runs it, with the interface on, in perf mode under a shot list. Beside it: a sampler of GPU memory per process (the game, SignalRGB, any other user of the GPU) and free commit. It must run in the interactive session, so start it through a scheduled task (below). Leaves `done.txt`. |
| `offscreen.ps1` | The same offscreen (`-RenderOffscreen`), straight over SSH. Cannot show what the swap chain and the compositor do. |
| `zoomgen.py` | The zoom stress, as a director shot list: from the closest view out to the whole county and back, whip turns, pans to and along the map's edges. Shots of 1.5 to 3 s. `python3 zoomgen.py <seconds> <out.txt>` |
| `tourgen.py` | A slower tour of the county (shots of 20 to 40 s) and a rail script that lays and lifts runs of track and reshapes land all through it. `python3 tourgen.py <map.wbmap> <seconds> <rail.txt> <shots.txt>` |
| `hitches.py` | The slow frames of an Unreal CSV profile and what filled them, per thread. `python3 hitches.py profile.csv <ms> [skip frames] [print over ms]` |
| `passes.py` | Per-pass GPU time (mean, p99, max) and GPU memory from a CSV profile. |

A windowed run (the profile needs `-csvGpuStats -csvCaptureFrames=600000 -dpcvars=r.GPUStatsEnabled=1,r.GPUCsvStatsEnabled=1`,
which `windowed.ps1` passes):

```sh
python3 tools/look/gpu/zoomgen.py 900 /tmp/zoom.txt
scp /tmp/zoom.txt buildpc:C:/ttd/captures-look/<label>/shots.txt
scp tools/look/gpu/windowed.ps1 buildpc:C:/ttd/tdr/windowed.ps1
# a one-line wrapper, C:\ttd\tdr\run_<label>.ps1:  & C:\ttd\tdr\windowed.ps1 -Label <label> -Seconds 900 [-Extra "-tune=..."]
ssh buildpc 'schtasks /create /tn WbGpu /tr "powershell -NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -File C:\ttd\tdr\run_<label>.ps1" /sc once /st /ru %USERNAME% /it /f && schtasks /run /tn WbGpu'
```

Measure only on a quiet the build PC: a Blender job beside the game turned a 114 fps run with no frame over
113 ms into a 34 fps run with frames of 2.6 s. The sampler's last column names any other process
holding more than 300 MB of GPU memory.

The desktop recorder in `windowed.ps1` (ffmpeg `ddagrab`) has not produced a file yet: started by the
scheduled task it wrote nothing and logged nothing. Fixing it would show the black frames themselves.

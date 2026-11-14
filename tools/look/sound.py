#!/usr/bin/env python3
"""Mixes the film's soundtrack on the build PC and puts it under the picture.

    tools/look/sound.py <take label> [--audio C:/ttd/audio-look] [--silent-only] [--mix-only] [--print]
                        [--shots <shot list or reel>] [--cues <cue sheet>] [--video <file in the take's folder>] [--name <output base>]

Reads tools/look/sound_cues.txt (which recording plays where, by shot name) and the film's shot
list (when each shot begins), builds one ffmpeg command, and runs it on the build PC:

    C:\\ttd\\captures-look\\<label>\\capture.mp4                the picture, as recorded (silent)
-> C:\\ttd\\captures-look\\<label>\\<name>.mp4       the film (name: waybill_showcase unless --name), trimmed to its length, faded in and out, silent
-> C:\\ttd\\captures-look\\<label>\\<name>_sound.mp4 the same with the soundtrack

The recordings are not in git (the working notes lists every one with its source and
licence); they live on the build PC in C:\\ttd\\audio-look.
"""
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, "..", ".."))


def shots(path):
    """Where each shot (or reel segment) starts in the film, and the film's length. A reel's segments that join
    by a dissolve start that many seconds early (tools/look/reel.py)."""
    out, t = {}, 0.0
    join = "cut"
    for line in open(path, encoding="utf-8"):
        tok = line.split("#")[0].split()
        if not tok:
            continue
        if tok[0] == "segment":
            join = next((k[5:] for k in tok[3:] if k.startswith("join=")), "cut")
        if len(tok) >= 2 and tok[0] == "shot":
            dur = 5.0
            for k in tok[2:]:
                if k.startswith("dur="):
                    dur = float(k[4:])
            if join != "cut" and t > 0.0:
                t -= float(join)
            out[tok[1]] = t
            t += dur
            join = "cut"
    return out, t


def cues(path, starts):
    res = []
    for n, line in enumerate(open(path, encoding="utf-8"), 1):
        tok = line.split("#")[0].split()
        if not tok:
            continue
        cue = {"file": tok[0], "from": 0.0, "for": 10.0, "at": 0.0, "gain": 0.0, "in": 0.05, "out": 0.3, "lowpass": 0.0, "highpass": 0.0}
        i = 1
        while i + 1 < len(tok):
            key, val = tok[i], tok[i + 1]
            if key == "at":
                m = re.fullmatch(r"([A-Za-z_][A-Za-z0-9_]*)([+-][0-9.]+)?", val)
                if not m or m.group(1) not in starts:
                    sys.exit(f"sound_cues.txt line {n}: no shot named in '{val}'")
                cue["at"] = starts[m.group(1)] + float(m.group(2) or 0.0)
            elif key in cue:
                cue[key] = float(val)
            else:
                sys.exit(f"sound_cues.txt line {n}: unknown key '{key}'")
            i += 2
        res.append(cue)
    return res


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    if not args:
        sys.exit(__doc__)
    label = args[0]
    audio = "C:/ttd/audio-look"
    if "--audio" in sys.argv:
        audio = sys.argv[sys.argv.index("--audio") + 1]
    capture = os.environ.get("UE_CAPTURE_DIR", "C:/ttd/captures-look")
    opt = lambda k, d: sys.argv[sys.argv.index(k) + 1] if k in sys.argv else d   # noqa: E731
    starts, total = shots(opt("--shots", os.path.join(REPO, "game", "Content", "Data", "shots", "film.txt")))
    cs = cues(opt("--cues", os.path.join(HERE, "sound_cues.txt")), starts)
    video = opt("--video", "capture.mp4")
    base = opt("--name", "waybill_showcase")
    folder = f"{capture}/{label}"
    inputs, graph, mix = [], [], []
    for i, c in enumerate(cs):
        at = max(c["at"], 0.0)
        skip = max(-c["at"], 0.0)                     # a cue that would begin before the film: cut its head instead
        dur = max(min(c["for"] - skip, total - at), 0.1)
        inputs.append(f"-ss {c['from'] + skip:.3f} -t {dur:.3f} -i '{audio}/{c['file']}'")
        f = ["aresample=48000", "aformat=sample_fmts=fltp:channel_layouts=stereo"]
        if c["highpass"] > 0:
            f.append(f"highpass=f={c['highpass']:.0f}")
        if c["lowpass"] > 0:
            f.append(f"lowpass=f={c['lowpass']:.0f}")
        f.append(f"volume={c['gain']:.1f}dB")
        f.append(f"afade=t=in:st=0:d={min(c['in'], dur / 2):.3f}")
        f.append(f"afade=t=out:st={max(dur - c['out'], 0):.3f}:d={min(c['out'], dur / 2):.3f}")
        f.append(f"adelay={int(at * 1000)}:all=1")
        f.append(f"apad=whole_dur={total:.3f}")       # every cue as long as the film: the mix cannot end early
        graph.append(f"[{i + 1}:a]{','.join(f)}[a{i}]")
        mix.append(f"[a{i}]")
    graph.append(f"{''.join(mix)}amix=inputs={len(cs)}:normalize=0:dropout_transition=0:duration=longest,atrim=0:{total:.3f},"
                 f"afade=t=in:st=0:d=0.8,afade=t=out:st={total - 2.5:.3f}:d=2.5,loudnorm=I=-19:TP=-3:LRA=14,alimiter=limit=0.7:level=false[mix]")
    fade = f"fade=t=in:st=0:d=0.7,fade=t=out:st={total - 1.6:.3f}:d=1.6"
    silent = (
        f"$ErrorActionPreference='Continue'; Set-Location '{folder}'; "
        # The silent film: the recording trimmed to its length with a fade in and out (visually lossless re-encode on the GPU).
        f"& ffmpeg -y -loglevel error -i {video} -t {total:.3f} -vf \"{fade}\" -c:v h264_amf -usage transcoding -quality quality -rc cqp -qp_i 15 -qp_p 17 -qp_b 19 "
        f"-colorspace bt709 -color_primaries bt709 -color_trc bt709 -movflags +faststart -an {base}.mp4; "
    )
    mixed = (
        f"& ffmpeg -y -loglevel error -i {base}.mp4 {' '.join(inputs)} -filter_complex \"{';'.join(graph)}\" -map 0:v -map '[mix]' -c:v copy -c:a aac -b:a 256k "
        f"-movflags +faststart {base}_sound.mp4; "
    )
    report = (
        f"Get-ChildItem {base}*.mp4 | ForEach-Object {{ $_.Name + '  ' + [int]($_.Length / 1MB) + ' MB  ' + (& ffprobe -v error -show_entries format=duration -of csv=p=0 $_.FullName) + ' s' }}; "
    )
    loud = (
        f"& ffmpeg -hide_banner -nostats -i {base}_sound.mp4 -vn -af ebur128=peak=true -f null - 2>&1 | Select-String -Pattern 'I:|LRA:|Peak:' | Select-Object -Last 3 | ForEach-Object {{ $_.Line.Trim() }}"
    )
    only_silent = "--silent-only" in sys.argv
    if "--mix-only" in sys.argv:      # the silent film is already there: only the soundtrack is made again
        ps = f"$ErrorActionPreference='Continue'; Set-Location '{folder}'; " + mixed + report + loud
    else:
        ps = silent + (f"Remove-Item {base}_sound.mp4 -ErrorAction SilentlyContinue; " + report if only_silent else mixed + report + loud)
    if "--print" in sys.argv:
        print(ps)
        return
    # Too long for a command line: the script goes over as a file.
    import tempfile
    with tempfile.NamedTemporaryFile("w", suffix=".ps1", delete=False, encoding="utf-8-sig") as f:
        f.write("$ProgressPreference='SilentlyContinue'\n" + ps.replace("; & ", "\n& ").replace("; Get-ChildItem", "\nGet-ChildItem") + "\n")
        local = f.name
    remote = f"C:/ttd/tmp/look-sound-{label}.ps1"
    subprocess.run(["ssh", "-o", "ConnectTimeout=10", "buildpc", "if not exist C:\\ttd\\tmp mkdir C:\\ttd\\tmp"], capture_output=True)
    subprocess.run(["scp", "-q", local, f"buildpc:{remote}"], capture_output=True)
    os.unlink(local)
    r = subprocess.run(["ssh", "-o", "ConnectTimeout=10", "-o", "ServerAliveInterval=30", "buildpc", f"powershell -NoProfile -ExecutionPolicy Bypass -File {remote}"], capture_output=True, text=True)
    for line in (r.stdout + r.stderr).splitlines():
        if not re.search(r"post-quantum|store now|server may need|CLIXML|Objs Version", line, re.I):
            print(line)
    print(f"film: the build PC {folder}/{base}.mp4 (silent) and {base}_sound.mp4; {total:.0f} s, {len(cs)} sound cues")


main()

#!/usr/bin/env python3
"""The film of two years: a reel of segments, each one camera move, recorded in 1905, in 2050, or in both.

    tools/look/reel.py split <reel file> <out dir>          one shot list per clip, and clips.txt
    tools/look/reel.py assemble <reel file> <take> <capture dir> <out .ps1> [--fps N] [--res WxH]

The reel (game/Content/Data/shots/beyond.txt):

    # comment
    segment <name> <years> [dissolve=<start>,<length>] [join=cut|<seconds>]
    shot <name> dur=<s> ...          the director's shot line (Source/Waybill/Public/WbDirector.h)
    at <s> <event>                   its events
    1905: <director keys>            keys for the 1905 recording only (clock=, track=1 ...)
    2050: <director keys>            keys for the 2050 recording only (mt=, track=m ...)

<years> is 1905, 2050, or 1905>2050: the same move recorded in both years, the 1905 picture
dissolving into the 2050 one from <start> seconds into the shot over <length> seconds. join= is how
the segment follows the one before: a cut (default) or a dissolve of that many seconds.

split writes <out dir>/<NN>_<segment>_<year>.txt (a one-shot list) and clips.txt (one line per clip:
file, year, duration). assemble writes a PowerShell script that joins the clips recorded at
<capture dir>/<take>-<NN>_<segment>_<year>/capture.mp4 into <capture dir>/<take>/reel.mp4.
"""
import os
import sys


def parse(path):
    segs = []
    cur = None
    for raw in open(path, encoding="utf-8"):
        line = raw.split("#", 1)[0].rstrip()
        tok = line.split()
        if not tok:
            continue
        if tok[0] == "segment":
            cur = {"name": tok[1], "years": tok[2], "dissolve": None, "join": "cut", "shot": None, "events": [], "only": {"1905": [], "2050": []}}
            for t in tok[3:]:
                k, _, v = t.partition("=")
                if k == "dissolve":
                    a, b = v.split(",")
                    cur["dissolve"] = (float(a), float(b))
                elif k == "join":
                    cur["join"] = v
            segs.append(cur)
        elif tok[0] == "shot":
            cur["shot"] = tok
        elif tok[0] == "at":
            cur["events"].append(line.strip())
        elif tok[0] in ("1905:", "2050:"):
            cur["only"][tok[0][:4]] += tok[1:]
        else:
            sys.exit(f"{path}: cannot read: {line}")
    for s in segs:
        if not s["shot"]:
            sys.exit(f"segment {s['name']} has no shot line")
        s["dur"] = next((float(t[4:]) for t in s["shot"][2:] if t.startswith("dur=")), 5.0)
        s["year_list"] = ["1905", "2050"] if s["years"] == "1905>2050" else [s["years"]]
    return segs


def clip_name(i, seg, year):
    return f"{i + 1:02d}_{seg['name']}_{year}"


def split(path, out):
    os.makedirs(out, exist_ok=True)
    rows = []
    for i, seg in enumerate(parse(path)):
        for year in seg["year_list"]:
            name = clip_name(i, seg, year)
            keys = {t.split("=", 1)[0]: t for t in seg["shot"][2:]}
            for t in seg["only"][year]:
                keys[t.split("=", 1)[0]] = t
            line = " ".join(["shot", seg["name"]] + list(keys.values()))
            with open(os.path.join(out, name + ".txt"), "w", encoding="utf-8") as f:
                f.write(line + "\n" + "".join(e + "\n" for e in seg["events"]))
            rows.append(f"{name} {year} {seg['dur']:g}")
    with open(os.path.join(out, "clips.txt"), "w", encoding="utf-8") as f:
        f.write("\n".join(rows) + "\n")
    print("\n".join(rows))


def assemble(path, take, capture, out_ps1, fps=60, res="2560x1440"):
    segs = parse(path)
    w, h = res.split("x")
    inputs, graph, total = [], [], 0.0
    norm = f"fps={fps},scale={w}:{h}:flags=lanczos,format=yuv420p,setsar=1,settb=AVTB"
    seg_streams = []
    for i, seg in enumerate(segs):
        idx = []
        for year in seg["year_list"]:
            inputs.append(f"{capture}/{take}-{clip_name(i, seg, year)}/capture.mp4")
            idx.append(len(inputs) - 1)
        d = seg["dur"]
        if len(idx) == 1:
            graph.append(f"[{idx[0]}:v]trim=0:{d:.4f},setpts=PTS-STARTPTS,{norm}[s{i}]")
        else:
            start, length = seg["dissolve"] or (d * 0.4, 2.0)
            # The 2050 picture continues the same move: its first frame is the move at <start>.
            graph.append(f"[{idx[0]}:v]trim=0:{d:.4f},setpts=PTS-STARTPTS,{norm}[a{i}]")
            graph.append(f"[{idx[1]}:v]trim={start:.4f}:{d:.4f},setpts=PTS-STARTPTS,{norm}[b{i}]")
            graph.append(f"[a{i}][b{i}]xfade=transition=fade:duration={length:.4f}:offset={start:.4f}[s{i}]")
        seg_streams.append((f"s{i}", d, seg["join"]))
    # Join the segments: cuts by concatenation, dissolves by xfade (which shortens the film by their length).
    cur, cur_len = seg_streams[0][0], seg_streams[0][1]
    for j, (name, d, join) in enumerate(seg_streams[1:], 1):
        outn = f"j{j}"
        if join == "cut":
            graph.append(f"[{cur}][{name}]concat=n=2:v=1:a=0[{outn}]")
            cur_len += d
        else:
            x = float(join)
            # xfade wants both inputs on one time base; concat's output has its own.
            graph.append(f"[{cur}]settb=AVTB,fps={fps}[{outn}a]")
            graph.append(f"[{name}]settb=AVTB,fps={fps}[{outn}b]")
            graph.append(f"[{outn}a][{outn}b]xfade=transition=fade:duration={x:.4f}:offset={cur_len - x:.4f}[{outn}]")
            cur_len += d - x
        cur = outn
    total = cur_len
    graph.append(f"[{cur}]fade=t=in:st=0:d=0.8,fade=t=out:st={total - 1.6:.4f}:d=1.6[v]")
    folder = f"{capture}/{take}"
    filt = os.path.join(os.path.dirname(out_ps1), "reel_filter.txt")
    with open(filt, "w", encoding="utf-8") as f:
        f.write(";\n".join(graph))
    ps = [
        "$ErrorActionPreference='Continue'",
        f"New-Item -ItemType Directory -Force '{folder}' | Out-Null",
        "& ffmpeg -y -loglevel error " + " ".join(f"-i '{p}'" for p in inputs)
        + f" -/filter_complex '{folder}/reel_filter.txt' -map '[v]' -c:v h264_amf -usage transcoding -quality quality -rc cqp -qp_i 15 -qp_p 17 -qp_b 19"
        + f" -colorspace bt709 -color_primaries bt709 -color_trc bt709 -movflags +faststart -an '{folder}/reel.mp4'",
        f"Get-Item '{folder}/reel.mp4' | ForEach-Object {{ $_.Name + '  ' + [int]($_.Length / 1MB) + ' MB  ' + (& ffprobe -v error -show_entries format=duration -of csv=p=0 $_.FullName) + ' s' }}",
    ]
    with open(out_ps1, "w", encoding="utf-8-sig") as f:
        f.write("\n".join(ps) + "\n")
    print(f"{len(inputs)} clips, {len(segs)} segments, {total:.1f} s; filter in {filt}")


def main():
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    if sys.argv[1] == "split":
        split(sys.argv[2], sys.argv[3])
    elif sys.argv[1] == "assemble":
        args = sys.argv[2:]
        fps = int(args[args.index("--fps") + 1]) if "--fps" in args else 60
        res = args[args.index("--res") + 1] if "--res" in args else "2560x1440"
        assemble(args[0], args[1], args[2], args[3], fps, res)
    else:
        sys.exit(__doc__)


main()

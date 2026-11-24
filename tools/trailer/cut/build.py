#!/usr/bin/env python3
"""Builds the trailer from edit.txt with ffmpeg (tr-cut, 2026-11-24). Standard library only; runs on the build PC.

    python build.py [--only-audio] [--no-small] [--version v1]

Run in its working folder (C:\\ttd\\trailer\\cut on the build PC), which holds edit.txt, cards/ (the overlays, cards.py),
audio/ (the music take and the game's own sounds), fonts/ (Archivo, for the stand-ins of missing clips). The clips are
read from CLIPS (never written); results go to OUT.

1. Every shot becomes a segment (segs/NN_<clip>.mp4, x264 crf 12, exactly its frames at 60 a second): the clip
   trimmed at its in point, its speed, crop, push-in, blur, dim; a dissolve from the shot before when it has xf. A clip
   that has not landed is a plain stand-in naming it. A segment is made again only when its recipe changed.
2. The sound: the music, the clips' own sound under it, the game's sounds at their beats; levelled to -14 LUFS with
   the true peak under -1 dBTP (gain, then a limiter at 4x the sample rate), measured and reported.
3. The film: the segments in a row, the cards and prints laid over, faded from and to black; H.264 high crf 17,
   AAC 320 kb/s, faststart. Then the small copy for chat (1920x804, two-pass, under 40 MB).
"""
import hashlib
import json
import os
import re
import shlex
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
CLIPS = os.environ.get("TR_CLIPS", r"C:\ttd\trailer\clips")
OUT = os.environ.get("TR_OUT", r"C:\ttd\trailer\out")
W, H, FPS = 3440, 1440, 60
VERSION = sys.argv[sys.argv.index("--version") + 1] if "--version" in sys.argv else "v1"


def log(*a):
    print(*a, flush=True)


def run(cmd, **kw):
    log("  $", " ".join(shlex.quote(str(c)) for c in cmd)[:400])
    r = subprocess.run([str(c) for c in cmd], capture_output=True, text=True, **kw)
    if r.returncode:
        log(r.stderr[-3000:])
        raise SystemExit(f"ffmpeg failed ({r.returncode})")
    return r


# ------------------------------------------------------------------------------------------------- the edit list
def parse(path):
    ev = []
    for ln in open(path, encoding="utf-8"):
        ln = ln.strip()
        if not ln or ln.startswith("#"):
            continue
        parts = shlex.split(ln)
        kind, args = parts[0], parts[1:]
        d = {"kind": kind, "pos": [a for a in args if "=" not in a]}
        for a in args:
            if "=" in a:
                k, v = a.split("=", 1)
                d[k] = v
        ev.append(d)
    return ev


class Grid:
    def __init__(self, grid, beat):
        self.g, self.b = grid, beat

    def t(self, s):
        s = str(s)
        if s.endswith("s"):
            return float(s[:-1])
        b = float(s)
        return 0.0 if b == 0 else self.g + b * self.b

    def span(self, s):
        a, b = s.split("-")
        return self.t(a), self.t(b)


def frame(t):
    return int(round(t * FPS))


# ------------------------------------------------------------------------------------------------- the clips
def board():
    """{clip: (in, out)} from the footage helper's board.md, read loosely: a markdown table with columns named like
    in / out (or best in / best out), or lines with the clip's ID and 'in 2.3' / 'out 9.1'."""
    p = os.path.join(CLIPS, "board.md")
    best = {}
    if not os.path.exists(p):
        return best
    lines = open(p, encoding="utf-8", errors="replace").read().splitlines()
    head = None
    for ln in lines:
        if ln.strip().startswith("|"):
            cells = [c.strip().strip("`*") for c in ln.strip().strip("|").split("|")]
            low = [c.lower() for c in cells]
            if any(re.fullmatch(r"(best )?in( point)?( \(s\))?", c) for c in low):
                head = low
                continue
            if head and len(cells) == len(head) and not set(ln) <= set("|-: "):
                idc = next((c for c in cells if re.fullmatch(r"[A-Z]\d+b?(_b)?", c)), None)
                ii = next(i for i, c in enumerate(head) if re.fullmatch(r"(best )?in( point)?( \(s\))?", c))
                oi = next((i for i, c in enumerate(head) if re.fullmatch(r"(best )?out( point)?( \(s\))?", c)), None)
                try:
                    best[idc] = (float(re.findall(r"[\d.]+", cells[ii])[0]),
                                 float(re.findall(r"[\d.]+", cells[oi])[0]) if oi is not None else None)
                except (IndexError, ValueError, StopIteration):
                    pass
            continue
        m = re.search(r"\b([A-Z]\d+b?(?:_b)?)\b", ln)
        mi = re.search(r"\bin\s*[:=]?\s*(\d+(?:\.\d+)?)", ln)
        if m and mi:
            mo = re.search(r"\bout\s*[:=]?\s*(\d+(?:\.\d+)?)", ln)
            best.setdefault(m.group(1), (float(mi.group(1)), float(mo.group(1)) if mo else None))
    return best


def probe(path):
    r = subprocess.run(["ffprobe", "-v", "error", "-select_streams", "v:0", "-show_entries",
                        "stream=width,height,r_frame_rate:format=duration", "-of", "json", path],
                       capture_output=True, text=True)
    j = json.loads(r.stdout or "{}")
    s = (j.get("streams") or [{}])[0]
    return {"w": s.get("width"), "h": s.get("height"), "dur": float(j.get("format", {}).get("duration", 0))}


def find_clip(cid):
    """The clip's file, exactly as the edit list names it (W2_b, B6_pass ...); None when it has not landed."""
    p = os.path.join(CLIPS, cid + ".mp4")
    # a file still being written (the footage helper's take in progress) is not a clip yet
    if os.path.exists(p) and os.path.getsize(p) > 100000 and time.time() - os.path.getmtime(p) > 90:
        return cid, p
    return None, None


# ------------------------------------------------------------------------------------------------- segments
def chain(sh, info, src_in, length, label_in, label_out):
    """The filter chain of one shot: trim to [src_in, src_in + length*speed), retime, crop, push-in, blur, dim."""
    sp = float(sh.get("speed", 1))
    f = [f"trim=start={src_in:.4f}:duration={length * sp + 0.2:.4f}", "setpts=(PTS-STARTPTS)/%g" % sp]
    if sh.get("crop"):
        x, y, w, h = [int(v) for v in sh["crop"].split(",")]
        f.append(f"crop={w}:{h}:{x}:{y}")
    if info["w"] != W or info["h"] != H or sh.get("crop"):
        f.append(f"scale={W}:{H}:flags=lanczos")
    if sh.get("zoom"):
        z0, z1 = [float(v) for v in sh["zoom"].split(">")]
        fx, fy = [float(v) for v in sh.get("focus", "0.5,0.5").split(",")]
        u = f"min(t/{length:.4f},1)"
        z = f"({z0}+({z1}-{z0})*(3*pow({u},2)-2*pow({u},3)))"        # eased in and out
        f.append(f"scale=w='trunc({W}*{z}/2)*2':h='trunc({H}*{z}/2)*2':eval=frame:flags=bicubic")
        f.append(f"crop={W}:{H}:x='(in_w-{W})*{fx}':y='(in_h-{H})*{fy}'")
    if sh.get("blur"):
        f.append(f"gblur=sigma={float(sh['blur']) / 2:.1f}")
    if sh.get("dim"):
        d = float(sh["dim"])
        f.append(f"colorchannelmixer=rr={d}:gg={d}:bb={d}")
    f += [f"fps={FPS}", "format=yuv420p"]
    return f"[{label_in}]" + ",".join(f) + f"[{label_out}]"


def standin(sh, cid, n, out):
    what = sh.get("what", "").replace(":", "\\:").replace("'", "")
    font = "fonts/ArchivoTicket-CondSemiBold.ttf"
    body = "fonts/ArchivoTicket-Medium.ttf"
    vf = (f"drawtext=fontfile={font}:text='CLIP {cid}':fontsize=150:fontcolor=0xC9BC9C:x=(w-tw)/2:y=h/2-170,"
          f"drawtext=fontfile={body}:text='not landed yet\\: {what}':fontsize=56:fontcolor=0x8C8A7B:"
          f"x=(w-tw)/2:y=h/2+40,format=yuv420p")
    return ["ffmpeg", "-y", "-v", "error", "-f", "lavfi", "-i", f"color=c=0x26302A:s={W}x{H}:r={FPS}",
            "-vf", vf, "-frames:v", n, "-c:v", "libx264", "-preset", "veryfast", "-crf", "12", out]


def segments(ev, grid, best):
    os.makedirs("segs", exist_ok=True)
    shots = [e for e in ev if e["kind"] == "shot"]
    made, last_out, prev = [], {}, None
    report = []
    for i, sh in enumerate(shots):
        cid = sh["pos"][0]
        t0, t1 = grid.span(sh["b"])
        n = frame(t1) - frame(t0)
        length = n / FPS
        name, path = find_clip(cid)
        out = os.path.join("segs", f"{i:02d}_{cid}.mp4")
        sp = float(sh.get("speed", 1))
        if path:
            info = probe(path)
            bi, bo = best.get(name, best.get(cid, (None, None)))
            iv = sh.get("in", "best")
            if iv == "cont":
                src_in = last_out.get(cid, 2.0)
            elif iv.startswith("best"):
                src_in = (bi if bi is not None else 2.0) + (float(iv[4:]) if len(iv) > 4 else 0.0)
            else:
                src_in = float(iv)
            src_out = src_in + length * sp
            if src_out > info["dur"] - 0.05:
                log(f"  ! {name}: needs {src_in:.2f}-{src_out:.2f} s, the clip is {info['dur']:.2f} s: held short")
            last_out[cid] = src_out
            note = f"{name} {src_in:.2f}-{src_out:.2f}" + (f" (best {bi}-{bo})" if bi is not None else " (no board in)")
            xf = float(sh.get("xf", 0))
            if xf > 0 and prev and prev["path"]:
                p = prev
                fc = (chain(p["sh"], p["info"], p["src_out"], xf, "0:v", "a") + ";"
                      + chain(sh, info, src_in, length, "1:v", "b") + ";"
                      + f"[a][b]xfade=transition=fade:duration={xf}:offset=0,format=yuv420p[v]")
                cmd = ["ffmpeg", "-y", "-v", "error", "-i", p["path"], "-i", path, "-filter_complex", fc,
                       "-map", "[v]", "-frames:v", n, "-an", "-c:v", "libx264", "-preset", "veryfast", "-crf", "12",
                       "-g", "60", out]
            else:
                fc = chain(sh, info, src_in, length, "0:v", "v")
                cmd = ["ffmpeg", "-y", "-v", "error", "-i", path, "-filter_complex", fc, "-map", "[v]",
                       "-frames:v", n, "-an", "-c:v", "libx264", "-preset", "veryfast", "-crf", "12", "-g", "60", out]
            key_src = f"{path}|{os.path.getsize(path)}|{os.path.getmtime(path)}"
            prev = {"sh": sh, "info": info, "path": path, "src_out": src_out}
            sh["_audio"] = (name, src_in + float(sh.get("slip", 0)), sp)     # slip: the sound runs that much late
        else:
            cmd = standin(sh, cid, n, out)
            key_src, note = "standin", "MISSING"
            prev = {"path": None}
            sh["_audio"] = None
        sh["_t0"], sh["_len"] = frame(t0) / FPS, length
        key = hashlib.sha1((" ".join(map(str, cmd)) + key_src).encode()).hexdigest()
        if not (os.path.exists(out) and os.path.exists(out + ".key") and open(out + ".key").read() == key):
            log(f"segment {i:02d} {cid} b={sh['b']} ({length:.3f} s, {n} frames): {note}")
            run(cmd)
            open(out + ".key", "w").write(key)
        else:
            log(f"segment {i:02d} {cid}: unchanged")
        made.append(out)
        report.append(f"{i:02d} {cid:4s} {frame(t0) / FPS:7.3f}-{frame(t1) / FPS:7.3f} s  {note}")
    with open("segs.txt", "w") as f:
        for m in made:
            f.write(f"file '{m.replace(os.sep, '/')}'\n")
    return shots, report


# ------------------------------------------------------------------------------------------------- sound
def measure(path):
    r = subprocess.run(["ffmpeg", "-nostats", "-i", path, "-af", "ebur128=peak=true", "-f", "null", "-"],
                       capture_output=True, text=True)
    s = r.stderr[r.stderr.rfind("Summary:"):]
    i = float(re.search(r"I:\s+(-?[\d.]+) LUFS", s).group(1))
    tp = float(re.search(r"Peak:\s+(-?[\d.]+) dBFS", s).group(1))
    lra = float(re.search(r"LRA:\s+(-?[\d.]+) LU", s).group(1))
    return i, tp, lra


def sound(ev, grid, shots, end):
    m = next(e for e in ev if e["kind"] == "music")
    ins, fl, k = ["-i", os.path.join("audio", m["pos"][0])], [], 1
    mv = float(m.get("vol", 0))
    lift = ""
    if m.get("lift"):
        lb, ldb = m["lift"].split(":")
        lt = grid.t(lb)
        lift = f",volume='if(gte(t,{lt:.3f}),{10 ** (float(ldb) / 20):.4f},1)':eval=frame"
    fl.append(f"[0:a]aresample=48000,aformat=channel_layouts=stereo,volume={mv}dB{lift}[m0]")
    mix = ["[m0]"]
    for sh in shots:
        a = sh.get("_audio")
        if not a or sh.get("vol", "mute") == "mute" or float(a[2]) != 1.0:
            continue
        wav = os.path.join(CLIPS, a[0] + ".wav")
        if not os.path.exists(wav):
            continue
        ins += ["-i", wav]
        d = int(round(sh["_t0"] * 1000))
        fl.append(f"[{k}:a]atrim=start={a[1]:.4f}:duration={sh['_len']:.4f},asetpts=PTS-STARTPTS,aresample=48000,"
                  f"aformat=channel_layouts=stereo,afade=t=in:d=0.04,afade=t=out:st={max(0, sh['_len'] - 0.08):.4f}:"
                  f"d=0.08,volume={sh['vol']}dB,adelay={d}|{d}[c{k}]")
        mix.append(f"[c{k}]")
        k += 1
    for e in ev:
        if e["kind"] != "sfx":
            continue
        ins += ["-i", os.path.join("audio", e["pos"][0])]
        d = int(round(grid.t(e["b"]) * 1000))
        fl.append(f"[{k}:a]aresample=48000,aformat=channel_layouts=stereo,volume={e.get('vol', -12)}dB,"
                  f"adelay={d}|{d}[s{k}]")
        mix.append(f"[s{k}]")
        k += 1
    fl.append("".join(mix) + f"amix=inputs={len(mix)}:normalize=0:duration=longest,atrim=duration={end:.4f}[mx]")
    run(["ffmpeg", "-y", "-v", "error", *ins, "-filter_complex", ";".join(fl), "-map", "[mx]", "-c:a", "pcm_f32le",
         "mix_raw.wav"])
    i0, tp0, _ = measure("mix_raw.wav")
    log(f"sound before levelling: {i0:.1f} LUFS, true peak {tp0:.1f} dBTP")
    g = -14.0 - i0
    for _ in range(3):
        af = (f"volume={g:.2f}dB,aresample=192000,alimiter=limit={10 ** (-1.6 / 20):.4f}:attack=1:release=80:level=0,"
              f"aresample=48000")
        run(["ffmpeg", "-y", "-v", "error", "-i", "mix_raw.wav", "-af", af, "-c:a", "pcm_s24le", "mix.wav"])
        i, tp, lra = measure("mix.wav")
        log(f"  gain {g:+.2f} dB: {i:.1f} LUFS, true peak {tp:.1f} dBTP, LRA {lra:.1f} LU")
        if abs(i + 14.0) <= 0.2:
            break
        g += -14.0 - i
    return i, tp, lra


# ------------------------------------------------------------------------------------------------- the film
def film(ev, grid, end, fade_in, fade_out):
    os.makedirs(OUT, exist_ok=True)
    ins = ["-f", "concat", "-safe", "0", "-i", "segs.txt"]
    fl, cur, k = [], "0:v", 1
    for e in ev:
        if e["kind"] not in ("card", "over"):
            continue
        png = os.path.join("cards", ("card_%s.png" % e["pos"][0]) if e["kind"] == "card" else e["pos"][0])
        t0, t1 = grid.span(e["b"])
        t0, t1 = frame(t0) / FPS, frame(t1) / FPS
        d = t1 - t0
        fd = float(e.get("fade", 0.12))
        ins += ["-loop", "1", "-framerate", str(FPS), "-t", f"{d:.4f}", "-i", png]
        fo = "" if e["kind"] == "over" and t1 >= end - 0.05 else f",fade=t=out:st={d - fd:.4f}:d={fd}:alpha=1"
        fl.append(f"[{k}:v]format=rgba,fade=t=in:st=0:d={fd}:alpha=1{fo},setpts=PTS-STARTPTS+{t0:.4f}/TB[o{k}]")
        fl.append(f"[{cur}][o{k}]overlay=eof_action=pass:format=auto[v{k}]")
        cur = f"v{k}"
        k += 1
    fl.append(f"[{cur}]fade=t=in:st=0:d={fade_in},fade=t=out:st={end - fade_out:.4f}:d={fade_out},format=yuv420p[vout]")
    ins += ["-i", "mix.wav"]
    out = os.path.join(OUT, f"freightbound_trailer_{VERSION}.mp4")
    run(["ffmpeg", "-y", "-v", "error", *ins, "-filter_complex", ";".join(fl), "-map", "[vout]", "-map", f"{k}:a",
         "-t", f"{end:.4f}", "-r", str(FPS), "-c:v", "libx264", "-profile:v", "high", "-preset", "slow", "-crf", "17",
         "-pix_fmt", "yuv420p", "-c:a", "aac", "-b:a", "320k", "-movflags", "+faststart", out])
    return out


def small(src, end):
    out = src.replace(".mp4", "_small.mp4")
    kbps = int((36.5 * 8 * 1024) / end - 192)        # 36.5 MB over the film, the sound at 192 kb/s
    vf = "scale=1920:804:flags=lanczos"
    base = ["ffmpeg", "-y", "-v", "error", "-i", src, "-vf", vf, "-c:v", "libx264", "-profile:v", "high", "-preset",
            "slow", "-b:v", f"{kbps}k", "-pix_fmt", "yuv420p", "-passlogfile", "small2pass"]
    run(base + ["-pass", "1", "-an", "-f", "null", "NUL" if os.name == "nt" else "/dev/null"])
    run(base + ["-pass", "2", "-c:a", "aac", "-b:a", "192k", "-movflags", "+faststart", out])
    return out


def main():
    os.chdir(HERE)
    ev = parse("edit.txt")
    m = next(e for e in ev if e["kind"] == "music")
    grid = Grid(float(m["grid"]), float(m["beat"]))
    end = frame(grid.t(next(e for e in ev if e["kind"] == "end")["pos"][0])) / FPS
    fd = next((e for e in ev if e["kind"] == "fade"), {})
    best = board()
    log(f"board: {len(best)} clips with an in point; film {end:.3f} s")
    shots, report = segments(ev, grid, best)
    i, tp, lra = sound(ev, grid, shots, end)
    if "--only-audio" in sys.argv:
        return
    out = film(ev, grid, end, float(fd.get("in", 0.8)), float(fd.get("out", 1.5)))
    fi, ftp, flra = measure(out)
    sm = None if "--no-small" in sys.argv else small(out, end)
    res = {"film": out, "small": sm, "length": end, "lufs": fi, "true_peak": ftp, "lra": flra,
           "small_mb": round(os.path.getsize(sm) / 1048576, 1) if sm else None, "shots": report}
    json.dump(res, open(os.path.join(OUT, f"freightbound_trailer_{VERSION}.json"), "w"), indent=1)
    log(json.dumps(res, indent=1))
    log("done")


if __name__ == "__main__":
    main()

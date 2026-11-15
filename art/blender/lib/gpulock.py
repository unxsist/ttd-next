"""One GPU, many Blender processes: take turns, fairly, and hold no video memory while waiting.

Several jobs run headless Blender on the build PC at once. Cycles renders and bakes on the one RX 9070 XT crawl when they
overlap (a 2 s render took 6 minutes with six processes), so every GPU render and bake goes through this lock and
they queue instead. Held only for the render or bake itself, never for a whole script.

**Render and bake through render() and bake() (from 15 November):**

    from lib import gpulock
    gpulock.render(label="(my sheet)")                    # instead of bpy.ops.render.render(write_still=True)
    gpulock.render(animation=True)                        # frames to scene.render.filepath
    a = gpulock.bake(kw, image="_bake_ao_1024")           # bpy.ops.object.bake(**kw) into an image: its pixels
    v = gpulock.bake(kw, vertex=(obj, "_ao"))              # ... into a colour attribute: its values per element
    with gpulock.turn(label="(nine bakes)"):              # several in a row: the lock once, ONE child for all of them
        ...                                                # (any render(), bake(), lib.bake call inside)

A Blender process that has rendered on the GPU once keeps about 2.5 GB of video memory until it exits (the HIP
context; measured 15 November: 2,464 MB after one 320 x 180 Cycles render, 2,781 MB after Eevee as well, and nothing
frees it: not a CPU render, not _cycles.exit(), not a factory reset). Six jobs waiting at the lock held 11 GB and the
game measured 4 fps. So on the build PC render() and bake() do the GPU work in a short-lived child Blender: the scene is
saved to a temporary copy, the child opens it, renders or bakes under this lock, writes the result and exits, taking
its video memory with it. The script's own process never touches the card. It costs a few seconds a call (saving the
copy, starting Blender). TTD_GPU_CHILD=0 renders in this process instead (the old way). On the small machine (no lock
folder) both run in-process. A still is written by the child: read it from its file, not from "Render Result".

The bare lock is still there for anything else (`with gpu_lock(): ...`), but whatever renders inside it keeps its
video memory: use render() and bake().

Fairness: a process that renders many frames in a row would otherwise take the lock back microseconds after releasing
it and starve everyone else. So waiters mark that they are waiting, and a process that has just released the lock
stands back for a few seconds when somebody else is waiting.

the player plays the game on this machine, and the performance jobs measure it. Cycles kernels on the display GPU
stall a game's frames for seconds, so the lock is not taken while a Waybill.exe runs that is not one of the 
offscreen runs (no -RenderOffscreen on its command line), or while the file player.lock next to the GPU lock exists;
it is checked while waiting and again once the lock is taken, and a long wait never goes ahead while the player plays.
"""
import contextlib
import json
import os
import random
import subprocess
import sys
import time

LOCK_PATH = os.environ.get("TTD_GPU_LOCK", r"C:\ttd\locks\gpu.lock")
WAIT_PATH = LOCK_PATH + ".waiting"
STAND_BACK = 3.0     # seconds a process waits before re-taking the lock while others are waiting
WAIT_FRESH = 1.5     # a waiting mark younger than this means somebody is waiting now
CHILD_DIR = os.environ.get("TTD_GPU_CHILD_DIR", r"C:\ttd\tmp\gpuchild")

_last_release = 0.0
_child_count = 0
_held = False        # this process holds the lock (gpu_lock is re-entrant: an inner one is a no-op)
_session = None      # the child Blender of an open turn()
_in_turn = False     # a turn() is open in this process
PLAYER_FLAG = os.path.join(os.path.dirname(LOCK_PATH), "player.lock")
PLAYER_POLL = 20.0   # seconds between checks while the player plays


FLAG_MAX_AGE = 960.0  # a job's player.lock older than this is stale (a measurement is at most 15 minutes)


def _flag_fresh():
    """player.lock exists and is younger than FLAG_MAX_AGE (one left behind by a run that ended must not stop the GPU)."""
    try:
        return time.time() - os.path.getmtime(PLAYER_FLAG) < FLAG_MAX_AGE
    except OSError:
        return False


def _player_playing(flag_only=False):
    """True while the player is playing: a Waybill.exe on screen (not a job's -RenderOffscreen run), or a fresh flag file."""
    if _flag_fresh():
        return True
    if flag_only:
        return False
    try:
        out = subprocess.run(
            ["powershell", "-NoProfile", "-Command",
             "Get-CimInstance Win32_Process -Filter \"Name LIKE 'Waybill%.exe'\" | ForEach-Object { $_.CommandLine }"],
            capture_output=True, text=True, timeout=20).stdout
    except Exception:  # noqa: BLE001  (never let the check itself break a render)
        return False
    return any(line.strip() and "-renderoffscreen" not in line.lower() for line in out.splitlines())


def _wait_for_player(label=""):
    t0 = time.time()
    said = False
    while _player_playing():
        if not said:
            print(f"gpu_lock: the player is playing (or a measurement runs); waiting before using the GPU {label}", flush=True)
            said = True
        time.sleep(PLAYER_POLL)
    if said:
        print(f"gpu_lock: waited {time.time() - t0:.0f} s for the game to stop {label}", flush=True)
    return time.time() - t0


def _mark_waiting():
    try:
        with open(WAIT_PATH, "a"):
            os.utime(WAIT_PATH, None)
    except OSError:
        pass


def _someone_waiting():
    try:
        return time.time() - os.path.getmtime(WAIT_PATH) < WAIT_FRESH
    except OSError:
        return False


SEATS_PATH = os.path.join(os.path.dirname(LOCK_PATH), "gpu.seats")   # how many render turns at once (a number, 1-4)
LOG_PATH = os.path.join(os.path.dirname(LOCK_PATH), "gpu.log")       # who took the GPU, how long they waited and held
TURN_SHARE = 60.0    # a turn that has held the GPU this long gives it up between calls while somebody waits
_lock = None         # (file, seat, time taken, label) while this process holds a seat


def _seats():
    try:
        with open(SEATS_PATH, encoding="utf-8") as f:
            return max(1, min(4, int(f.read().strip())))
    except (OSError, ValueError):
        return 2


def _log(event, label, **kw):
    try:
        extra = " ".join(f"{k}={v:.1f}" if isinstance(v, float) else f"{k}={v}" for k, v in kw.items())
        with open(LOG_PATH, "a", encoding="utf-8") as f:
            f.write(f"{time.strftime('%H:%M:%S')} {os.getpid()} {os.environ.get('TTD_LABEL', '-')} {event} {extra} {label}\n")
    except OSError:
        pass


def _acquire(label="", timeout=1200.0, poll=0.2):
    """Waits for one of the GPU's seats (seat 0 is gpu.lock, the others gpu.lock.<n>; gpu.seats says how many) and
    holds it. Never while a game runs on screen or player.lock exists. True when a seat was taken."""
    global _lock
    import msvcrt
    os.makedirs(os.path.dirname(LOCK_PATH), exist_ok=True)
    t0 = time.time()
    t0 += _wait_for_player(label)
    last_player = time.time()
    # just released and somebody else is waiting: let them in first
    if _last_release and time.time() - _last_release < STAND_BACK and _someone_waiting():
        time.sleep(STAND_BACK + random.uniform(0.0, 1.0))
    files = {}
    try:
        while True:
            if _player_playing(flag_only=time.time() - last_player < PLAYER_POLL):
                t0 += _wait_for_player(label)
                last_player = time.time()
            for seat in range(_seats()):
                f = files.get(seat) or open(LOCK_PATH if seat == 0 else f"{LOCK_PATH}.{seat}", "a+b")
                files[seat] = f
                try:
                    f.seek(0)
                    msvcrt.locking(f.fileno(), msvcrt.LK_NBLCK, 1)
                except OSError:
                    continue
                if _flag_fresh():       # a measurement began while we waited: give it back
                    f.seek(0)
                    msvcrt.locking(f.fileno(), msvcrt.LK_UNLCK, 1)
                    break
                files.pop(seat)
                _lock = (f, seat, time.time(), label)
                waited = time.time() - t0
                if waited > 2.0:
                    print(f"gpu_lock: waited {waited:.1f} s for the GPU (seat {seat}) {label}", flush=True)
                _log("take", label, seat=seat, waited=waited)
                return True
            if time.time() - t0 > timeout:
                print(f"gpu_lock: waited {timeout:.0f} s, going ahead without it")
                _log("timeout", label, waited=time.time() - t0)
                return False
            _mark_waiting()
            time.sleep(poll + random.uniform(0.0, 0.1))
    finally:
        for f in files.values():
            f.close()


def _release():
    global _lock, _last_release
    if _lock is None:
        return
    f, seat, t, label = _lock
    _lock = None
    try:
        import msvcrt
        f.seek(0)
        msvcrt.locking(f.fileno(), msvcrt.LK_UNLCK, 1)
    except OSError:
        pass
    f.close()
    _last_release = time.time()
    _log("give", label, seat=seat, held=time.time() - t)


@contextlib.contextmanager
def gpu_lock(timeout=1200.0, poll=0.2, label=""):
    """Blocks until this process holds a seat at the GPU, for at most `timeout` seconds of waiting on other jobs (then
    goes ahead anyway; time spent waiting for the game does not count). Yields True if a seat was taken. Released on
    exit, and by Windows if the process dies. Re-entrant."""
    global _held
    if os.name != "nt":
        yield False
        return
    if _held:            # already ours (a turn, or an outer lock): nothing to take
        yield True
        return
    try:
        got = _acquire(label, timeout, poll)
    except Exception as e:  # noqa: BLE001  (never let the lock itself break a render)
        print(f"gpu_lock: unavailable ({e}); rendering without it")
        got = False
    _held = got
    try:
        yield got
    finally:
        _held = False
        if got:
            _release()


def _turn_yield(label):
    """Inside a turn, between two calls: when the turn has held the GPU for TURN_SHARE seconds and somebody waits, or a
    measurement or the player's game began, give it up (and the child's memory) and queue again."""
    global _held
    if not _held or _lock is None:
        return
    held = time.time() - _lock[2]
    if _flag_fresh() or (held > TURN_SHARE and _someone_waiting()):
        _stop_session()
        _release()
        _held = False
        time.sleep(STAND_BACK + random.uniform(0.0, 1.0))
        _held = _acquire(label)


# ---------------------------------------------------------------- GPU work in a child process

def _use_child():
    return os.name == "nt" and os.environ.get("TTD_GPU_CHILD", "1") != "0"


def _pack_memory_images(bpy, skip=()):
    """Images that exist only in this process's memory (made or changed by a script, never saved) would open empty in
    the child: pack them into the copy."""
    for im in bpy.data.images:
        if im.users == 0 or im.packed_file or im.name in skip or im.source not in ("GENERATED", "FILE"):
            continue
        if im.is_dirty:
            try:
                im.pack()
            except Exception as e:  # noqa: BLE001
                print(f"gpulock: could not pack image {im.name} for the child ({e})")


@contextlib.contextmanager
def turn(label=""):
    """One turn at the GPU for several renders and bakes: the lock is taken once, and on the build PC one child Blender does
    every render() and bake() inside (it opens each scene copy in turn and exits when the turn ends: its video memory
    is held only during the turn). Re-entrant: a turn or gpu_lock inside a turn is a no-op."""
    global _in_turn
    if _held:
        yield
        return
    with gpu_lock(label=label):
        _in_turn = _use_child()
        try:
            yield
        finally:
            _in_turn = False
            _stop_session()


SESSION_IDLE = 10.0  # a turn's child that has had no work this long exits (its video memory with it)
_session_busy = False
_session_last = 0.0
_watch = None
import threading as _threading  # noqa: E402
_session_mutex = _threading.Lock()   # the watchdog and a starting job never touch the child at the same moment


def _watchdog():
    """Stops the turn's child when it has been idle SESSION_IDLE seconds or a measurement begins: a job may do minutes
    of CPU work between two bakes, and the child would hold its ~2 GB all that time (perf-gpu saw 1.8 GB for 20 min)."""
    while True:
        time.sleep(1.0)
        with _session_mutex:
            if _session is None or _session_busy:
                continue
            if time.time() - _session_last > SESSION_IDLE or _flag_fresh():
                _stop_session()


def _stop_session():
    global _session
    if _session is None:
        return
    p, _session = _session, None
    try:
        p.stdin.close()
        p.wait(timeout=60)
    except Exception:  # noqa: BLE001
        p.kill()


def _session_job(job_path, label):
    """Runs one job in the turn's child (started on first use). Returns (ok, output lines)."""
    import bpy
    import threading
    global _session, _session_busy, _session_last, _watch
    if _watch is None:
        _watch = threading.Thread(target=_watchdog, daemon=True)
        _watch.start()
    with _session_mutex:
        _session_busy = True
    try:
        return _session_job_run(job_path, label, bpy)
    finally:
        _session_busy = False
        _session_last = time.time()


def _session_job_run(job_path, label, bpy):
    global _session
    if _session is None or _session.poll() is not None:
        cmd = [bpy.app.binary_path, "-b", "--factory-startup", "--python", os.path.abspath(__file__), "--", "--serve"]
        _session = subprocess.Popen(cmd, cwd=os.getcwd(), stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                    stderr=subprocess.STDOUT, text=True, errors="replace", bufsize=1)
    p = _session
    p.stdin.write(job_path + "\n")
    p.stdin.flush()
    lines = []
    for line in p.stdout:
        line = line.rstrip("\n")
        if line.startswith("gpuchild-done "):
            return line.endswith(" ok"), lines
        lines.append(line)
    _session = None
    return False, lines + ["(the turn's child Blender ended)"]


def _run_child(job, label=""):
    """Saves a copy of the open file, runs this module in a child Blender on it with `job`, and returns the job's
    result (dict). Raises RuntimeError when the child fails."""
    import bpy
    global _child_count
    _child_count += 1
    os.makedirs(CHILD_DIR, exist_ok=True)
    stem = os.path.join(CHILD_DIR, f"{os.getpid()}_{_child_count}")
    blend, job_path, result_path = stem + ".blend", stem + ".json", stem + ".result.json"
    job = dict(job, result=result_path, blend=blend, scene=job.get("scene") or bpy.context.scene.name)
    if job["kind"] == "bake":
        job["npy"] = stem + ".npy"
    sc = bpy.data.scenes[job["scene"]]
    job["gpu"] = getattr(getattr(sc, "cycles", None), "device", "CPU") == "GPU" or sc.render.engine != "CYCLES"
    t0 = time.time()
    _pack_memory_images(bpy, skip=(job.get("image"),))
    bpy.ops.wm.save_as_mainfile(filepath=blend, copy=True, compress=False, relative_remap=False, check_existing=False)
    with open(job_path, "w", encoding="utf-8") as f:
        json.dump(job, f)
    t_save = time.time() - t0
    try:
        if _in_turn:
            _turn_yield(label)
        t1 = time.time()
        if _in_turn:
            ok, out = _session_job(job_path, label)
            how = "the turn's child"
        else:
            cmd = [bpy.app.binary_path, "-b", blend, "--factory-startup", "--python-exit-code", "1",
                   "--python", os.path.abspath(__file__), "--", job_path]
            p = subprocess.run(cmd, cwd=os.getcwd(), capture_output=True, text=True, errors="replace")
            ok, out = p.returncode == 0, (p.stdout + p.stderr).splitlines()
            how = "a child"
        ok = ok and os.path.exists(result_path)
        if not ok:
            tail = "\n".join(out[-25:])
            raise RuntimeError(f"gpu child {job['kind']} failed {label}:\n{tail}")
        with open(result_path, encoding="utf-8") as f:
            res = json.load(f)
        for line in out:
            if line.startswith(("gpuchild:", "Error", "Warning: ")):
                print("  " + line)
        print(f"gpulock: {job['kind']} in {how} {time.time() - t0:.1f} s (copy {t_save:.1f} s) {label}", flush=True)
        _log("work", label, kind=job["kind"], secs=time.time() - t1, copy=t_save, how=how.replace(" ", "_"))
        return res
    finally:
        for path in (blend, blend + "1", job_path, result_path):
            try:
                os.remove(path)
            except OSError:
                pass


def render(write_still=True, animation=False, scene=None, label=""):
    """bpy.ops.render.render(write_still=..., animation=...) on the scene (default: the context's), through the lock,
    in a child Blender on the build PC. Paths in scene.render.filepath are made absolute first. Returns {'FINISHED'}."""
    import bpy
    sc = bpy.data.scenes[scene] if isinstance(scene, str) else (scene or bpy.context.scene)
    if not _use_child():
        with gpu_lock(label=label):
            kw = {"write_still": write_still, "animation": animation}
            if sc != bpy.context.scene:
                kw["scene"] = sc.name
            return bpy.ops.render.render(**kw)
    old = sc.render.filepath
    sc.render.filepath = os.path.abspath(bpy.path.abspath(old)) + (os.sep if old.endswith(("/", "\\")) else "")
    try:
        with gpu_lock(label=label):
            _run_child({"kind": "render", "scene": sc.name, "write_still": write_still, "animation": animation}, label)
    finally:
        sc.render.filepath = old
    return {"FINISHED"}


def bake(kw, image=None, vertex=None, label=""):
    """bpy.ops.object.bake(**kw) with the scene's selection and active object, through the lock, in a child Blender on
    the build PC. image: the name of the target image -> its pixels as a flat float32 array (Blender's order, as
    image.pixels). vertex: (object, colour attribute name) -> the attribute's colours as a flat float32 array. Raises
    RuntimeError if the bake does not finish. The caller's image or attribute is left as it was (read the result)."""
    import bpy
    import numpy as np
    if not _use_child():
        with gpu_lock(label=label):
            res = bpy.ops.object.bake(**kw)
        if res != {"FINISHED"}:
            raise RuntimeError(f"bake returned {res}")
        if image:
            im = bpy.data.images[image]
            a = np.empty(len(im.pixels), np.float32)
            im.pixels.foreach_get(a)
            return a
        ob, name = vertex
        attr = ob.data.color_attributes[name]
        a = np.empty(len(attr.data) * 4, np.float32)
        attr.data.foreach_get("color", a)
        return a
    job = {"kind": "bake", "kw": {k: (v.name if hasattr(v, "name") else v) for k, v in kw.items()}}
    if image:
        job["image"] = image
    else:
        job["object"], job["attr"] = vertex[0].name, vertex[1]
    with gpu_lock(label=label):
        res = _run_child(job, label)
    try:
        return np.load(res["npy"])
    finally:
        try:
            os.remove(res["npy"])
        except OSError:
            pass


# ---------------------------------------------------------------- the child's side

def _child_main():
    arg = sys.argv[sys.argv.index("--") + 1]
    if arg != "--serve":
        _child_job(arg)
        return
    import bpy
    for line in sys.stdin:          # a turn's child: one job path a line, until the parent closes stdin
        path = line.strip()
        if not path:
            continue
        ok = False
        try:
            with open(path, encoding="utf-8") as f:
                blend = json.load(f)["blend"]
            bpy.ops.wm.open_mainfile(filepath=blend, load_ui=False)
            ok = _child_job(path, exit_on_fail=False)
        except Exception as e:  # noqa: BLE001
            import traceback
            traceback.print_exc()
            print(f"gpuchild: {e}")
        print(f"gpuchild-done {path} {'ok' if ok else 'fail'}", flush=True)


def _child_job(job_path, exit_on_fail=True):
    import bpy
    import numpy as np
    with open(job_path, encoding="utf-8") as f:
        job = json.load(f)
    sc = bpy.data.scenes[job["scene"]]
    if job.get("gpu"):
        prefs = bpy.context.preferences.addons["cycles"].preferences
        prefs.compute_device_type = "HIP"
        prefs.get_devices()
        for d in prefs.devices:
            d.use = d.type == "HIP" and "RX" in d.name
    with bpy.context.temp_override(scene=sc):
        if job["kind"] == "render":
            res = bpy.ops.render.render(write_still=job["write_still"], animation=job["animation"], scene=sc.name)
        else:
            res = bpy.ops.object.bake(**job["kw"])
    if res != {"FINISHED"}:
        print(f"gpuchild: {job['kind']} returned {res}")
        if exit_on_fail:
            sys.exit(1)
        return False
    if job["kind"] == "bake":
        if job.get("image"):
            im = bpy.data.images[job["image"]]
            a = np.empty(len(im.pixels), np.float32)
            im.pixels.foreach_get(a)
        else:
            attr = bpy.data.objects[job["object"]].data.color_attributes[job["attr"]]
            a = np.empty(len(attr.data) * 4, np.float32)
            attr.data.foreach_get("color", a)
        np.save(job["npy"], a)
    with open(job["result"], "w", encoding="utf-8") as f:
        json.dump({"ok": True, "npy": job.get("npy")}, f)
    return True


if __name__ == "__main__":
    _child_main()

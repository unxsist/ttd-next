"""One GPU, many Blender processes: take turns, fairly.

Several jobs run headless Blender on the build PC at once. Cycles renders and bakes on the one RX 9070 XT crawl when they
overlap (a 2 s render took 6 minutes with six processes), so every GPU render and bake in the shared helpers goes
through this lock and they queue instead. Held only for the render or bake itself, never for a whole script.

    from lib.gpulock import gpu_lock
    with gpu_lock():
        bpy.ops.render.render(write_still=True)

Fairness: a process that renders many frames in a row would otherwise take the lock back microseconds after releasing
it and starve everyone else. So waiters mark that they are waiting, and a process that has just released the lock
stands back for a few seconds when somebody else is waiting.

On machines without the lock folder's drive (the small machine) it does nothing.

the player plays the game on this machine. Cycles kernels on the display GPU stall a game's frames for seconds and the
window goes black (found 2026-11-14), so before taking the lock a process also waits while the player is playing: while a
Waybill.exe runs that is not one of the offscreen runs (no -RenderOffscreen on its command line), or while
the file player.lock next to the GPU lock exists (the player can create it for any other game).
"""
import contextlib
import os
import random
import time

LOCK_PATH = os.environ.get("TTD_GPU_LOCK", r"C:\ttd\locks\gpu.lock")
WAIT_PATH = LOCK_PATH + ".waiting"
STAND_BACK = 3.0     # seconds a process waits before re-taking the lock while others are waiting
WAIT_FRESH = 1.5     # a waiting mark younger than this means somebody is waiting now

_last_release = 0.0
PLAYER_FLAG = os.path.join(os.path.dirname(LOCK_PATH), "player.lock")
PLAYER_POLL = 20.0   # seconds between checks while the player plays


def _player_playing():
    """True while the player is playing: a Waybill.exe on screen (not a job's -RenderOffscreen run), or the flag file."""
    if os.path.exists(PLAYER_FLAG):
        return True
    try:
        import subprocess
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
            print(f"gpu_lock: the player is playing; waiting before using the GPU {label}")
            said = True
        time.sleep(PLAYER_POLL)
    if said:
        print(f"gpu_lock: waited {time.time() - t0:.0f} s for the player to stop playing {label}")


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


@contextlib.contextmanager
def gpu_lock(timeout=1200.0, poll=0.2, label=""):
    """Blocks until this process holds the GPU, for at most `timeout` seconds (then goes ahead anyway).
    Yields True if the lock was taken. Released on exit, and by Windows if the process dies."""
    global _last_release
    if os.name != "nt":
        yield False
        return
    try:
        import msvcrt
        os.makedirs(os.path.dirname(LOCK_PATH), exist_ok=True)
        f = open(LOCK_PATH, "a+b")
    except Exception as e:  # noqa: BLE001  (never let the lock itself break a render)
        print(f"gpu_lock: unavailable ({e}); rendering without it")
        yield False
        return
    got = False
    _wait_for_player(label)
    t0 = time.time()
    try:
        # just released and somebody else is waiting: let them in first
        if _last_release and time.time() - _last_release < STAND_BACK and _someone_waiting():
            time.sleep(STAND_BACK + random.uniform(0.0, 1.0))
        while True:
            try:
                f.seek(0)
                msvcrt.locking(f.fileno(), msvcrt.LK_NBLCK, 1)
                got = True
                break
            except OSError:
                if time.time() - t0 > timeout:
                    print(f"gpu_lock: waited {timeout:.0f} s, going ahead without it")
                    break
                _mark_waiting()
                time.sleep(poll + random.uniform(0.0, 0.1))
        waited = time.time() - t0
        if waited > 2.0:
            print(f"gpu_lock: waited {waited:.1f} s for the GPU {label}")
        yield got
    finally:
        if got:
            try:
                f.seek(0)
                msvcrt.locking(f.fileno(), msvcrt.LK_UNLCK, 1)
            except OSError:
                pass
            _last_release = time.time()
        f.close()

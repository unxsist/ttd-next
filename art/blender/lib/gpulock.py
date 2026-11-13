"""One GPU, many Blender processes: take turns.

Several jobs run headless Blender on the build PC at once. Cycles renders and bakes on the one RX 9070 XT crawl when they
overlap (a 2 s render took 6 minutes with six processes), so every GPU render and bake in the shared helpers goes
through this lock and they queue instead. Held only for the render or bake itself, never for a whole script.

    from lib.gpulock import gpu_lock
    with gpu_lock():
        bpy.ops.render.render(write_still=True)

On machines without the lock folder's drive (the small machine) it does nothing.
"""
import contextlib
import os
import time

LOCK_PATH = os.environ.get("TTD_GPU_LOCK", r"C:\ttd\locks\gpu.lock")


@contextlib.contextmanager
def gpu_lock(timeout=1200.0, poll=0.2, label=""):
    """Blocks until this process holds the GPU, for at most `timeout` seconds (then goes ahead anyway).
    Yields True if the lock was taken. Released on exit, and by Windows if the process dies."""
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
    t0 = time.time()
    try:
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
                time.sleep(poll)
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
        f.close()

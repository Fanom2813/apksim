#!/usr/bin/env python3
"""A window that was still for some seconds, with its display link paused and its spare surfaces and pictures freed
(simwindow.m `vsync:` and nativeTrim, NativeWindows.trim), shows and counts the next frames.

Opens APK (the test app by default) in a window in the background, once as it is and once with --max-fps 60, where no frame
asks for a vsync. Each time: 6 s of rest, then a scroll. `frames` must count new frames on the screen, and after another
rest and a tap the window's own pixels (`wshot`) must be a screen's, not a blank one's. Mac only, by hand.

Usage: window-rest-check.py [APK] [--port PORT]
"""
import argparse, os, re, socket, subprocess, sys, tempfile, time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
ap.add_argument("apk", nargs="?", default=str(ROOT / "testapks/composeapp/app/build/outputs/apk/debug/app-debug.apk"))
ap.add_argument("--port", type=int, default=7495)
args = ap.parse_args()
failed = False


def check(good, what):
    global failed
    failed |= not good
    print(("ok    " if good else "FAIL  ") + what, flush=True)


for name, options in (("as it is", []), ("--max-fps 60", ["--max-fps", "60"])):
    with tempfile.TemporaryDirectory() as d:
        app = subprocess.Popen([str(ROOT / "apksim"), "--window", "background", "--control", str(args.port), *options, args.apk],
                               stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, env={**os.environ, "APKSIM_STANDBY": "0"})
        try:
            for _ in range(240):
                try:
                    s = socket.create_connection(("127.0.0.1", args.port), timeout=60)
                    break
                except OSError:
                    time.sleep(0.25)
            else:
                sys.exit("the app never answered on the control channel")
            f = s.makefile("rw")

            def say(cmd):
                f.write(cmd + "\n")
                f.flush()
                return f.readline().strip()

            say("settle")
            time.sleep(6)
            say("frames")  # counts from here
            for k in range(2):
                say("swipe 411 1300 411 500 300")
                time.sleep(0.6)
            line = say("frames")
            m = re.search(r"shown=(\d+) repeated=\d+\), replaced before shown=(\d+)", line)
            # Some are: a scripted swipe moves 120 times a second, on a 60 Hz screen too.
            shown, replaced = map(int, m.groups()) if m else (0, 0)
            check(shown >= 15 and replaced <= shown // 2, f"{name}: after a rest the screen showed {shown} new frames, {replaced} were replaced")
            say("settle")
            time.sleep(6)
            say("tap 515 1690")
            say("settle")
            time.sleep(1)
            say(f"wshot {d}/w.ppm")
            size = os.path.getsize(f"{d}/w.ppm") if os.path.exists(f"{d}/w.ppm") else 0
            colours = 0
            if size:
                b = Path(f"{d}/w.ppm").read_bytes()
                px = b[-(size - size % 3) + 3:]
                colours = len({px[i:i + 3] for i in range(0, len(px) - 3, 3 * 97)})
            check(colours >= 16, f"{name}: after another rest the window shows a screen ({colours} colours)")
            say("quit")
        finally:
            try:
                app.wait(15)
            except subprocess.TimeoutExpired:
                app.terminate()
sys.exit(failed)

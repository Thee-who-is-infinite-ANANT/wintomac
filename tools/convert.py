#!/usr/bin/env python3
"""wintomac: add Windows games, turn them into Mac programs, and play them.

    wintomac add <game.exe or folder>    add a game (its files stay where they are)
    wintomac                             your games
    wintomac convert <game>              make the Mac program
    wintomac play <game>
    wintomac info <game>
    wintomac set <game> [--graphics G] [--args "..."] [--name N] [--cover picture] [--favorite | --no-favorite]
    wintomac clean <game>                free the space conversion used, keep the game playable
    wintomac remove <game>               remove it from wintomac; the original files are never touched
    wintomac app                         open the app

<game> is its name or id, or the start of one. --json gives output for programs (the app uses it).
The library is ~/.wintomac/library (WINTOMAC_LIBRARY overrides). Input files are only read. Run with python3 -I.
"""
import argparse
import glob
import importlib.util
import json
import os
import re
import shlex
import shutil
import signal
import struct
import subprocess
import sys
import tempfile
import threading
import time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LIBRARY = os.environ.get("WINTOMAC_LIBRARY") or os.path.expanduser("~/.wintomac/library")
DXVK = os.path.join(ROOT, "third_party/dxvk-macos/dxvk-macOS-async-v1.10.3-20230507/x64")
DXMT = os.path.join(ROOT, "third_party/dxmt/v0.81/x86_64-windows")
MULLION = os.path.join(ROOT, "third_party/mullion/v0.5.1/x86_64-windows")
GRAPHICS = ("auto", "dxvk", "dxmt", "mullion", "vkd3d", "none")
# Windows' own libraries (the runtime provides these) and graphics libraries (chosen by --graphics): never taken from
# the game's folder.
SKIP_DLL = re.compile(r"^(d3d[0-9a-z_]*|dxgi|dxil|dxcompiler|winemetal|api-ms-.*|ext-ms-.*|ucrtbase|msvcrt|vcruntime.*"
                      r"|kernel32|user32|gdi32|ntdll|advapi32|dbghelp|xaudio2.*)\.dll$", re.I)
# Optional vendor add-ons that engines ship and run without.
VENDOR_DLL = re.compile(r"^(gfsdk_.*|gfnruntimesdk|winpixeventruntime|openimagedenoise|openxr_loader)\.dll$", re.I)


def library_dirs(exe):
    """Folders with the program's own libraries: its own and, for an Unreal game, the engine's third-party ones."""
    folder = os.path.dirname(exe)
    dirs = [folder]
    if folder.replace("\\", "/").lower().endswith("/binaries/win64"):
        engine = os.path.join(os.path.dirname(os.path.dirname(os.path.dirname(folder))), "Engine/Binaries/ThirdParty")
        dirs += sorted(base for base, _, files in os.walk(engine) if any(f.lower().endswith(".dll") for f in files))
    return dirs


class Problem(Exception):
    pass


def pe_info(path):
    """(machine, is_dotnet) of a PE file, or None if it is not one."""
    try:
        with open(path, "rb") as f:
            head = f.read(0x40)
            if head[:2] != b"MZ":
                return None
            f.seek(struct.unpack_from("<I", head, 0x3C)[0])
            pe = f.read(24 + 240)
        if pe[:4] != b"PE\0\0":
            return None
        machine = struct.unpack_from("<H", pe, 4)[0]
        dirs = 24 + (112 if struct.unpack_from("<H", pe, 24)[0] == 0x20B else 96)
        clr = struct.unpack_from("<I", pe, dirs + 14 * 8)[0] if len(pe) >= dirs + 15 * 8 else 0
        return machine, clr != 0
    except (OSError, struct.error):
        return None


def mentions(path, names):
    """Which library names appear in the file, as imported or loaded at run time (ASCII or UTF-16)."""
    with open(path, "rb") as f:
        data = f.read().lower()
    return {n for n in names if (n + ".dll").encode() in data or (n + ".dll").encode("utf-16le") in data}


def inspect(exe):
    exe = os.path.abspath(exe)
    info = pe_info(exe)
    r = {"exe": exe, "name": os.path.splitext(os.path.basename(exe))[0], "ok": False, "problem": "", "dlls": [], "apis": []}
    if info is None:
        r["problem"] = "This is not a Windows program."
        return r
    machine, dotnet = info
    if dotnet:
        r["problem"] = "This is a .NET program, which cannot be converted."
    elif machine != 0x8664:
        r["problem"] = "This is a 32-bit program. Only 64-bit programs can be converted." if machine == 0x14C else \
                       "This program is not built for x86-64."
    if r["problem"]:
        return r
    for folder in library_dirs(exe):
        for f in sorted(os.listdir(folder)):
            p = os.path.join(folder, f)
            if f.lower().endswith(".dll") and not SKIP_DLL.match(f) and not VENDOR_DLL.match(f) \
                    and (pe_info(p) or (0,))[0] == 0x8664:
                r["dlls"].append(p)
    apis = set()
    for p in [exe] + r["dlls"]:
        apis |= mentions(p, ("d3d9", "d3d10", "d3d11", "d3d12", "dxgi", "vulkan-1", "opengl32"))
    r["apis"] = sorted(apis)
    r["ok"] = True
    return r


def graphics_dlls(choice, apis):
    """The graphics path to use and the libraries it adds."""
    apis = set(apis)
    if choice == "auto":
        choice = "mullion" if "d3d12" in apis else "dxvk" if apis & {"d3d9", "d3d10", "d3d11", "dxgi"} else "none"
    if choice == "dxvk":
        names = [n for n in ("d3d9", "d3d11", "dxgi") if n in apis or (n == "dxgi" and apis & {"d3d10", "d3d11"})]
        dlls = [os.path.join(DXVK, n + ".dll") for n in names]
    elif choice == "dxmt":
        dlls = [os.path.join(DXMT, n + ".dll") for n in ("d3d11", "dxgi", "winemetal")]
    elif choice == "mullion":
        names = ["d3d12", "d3d12core", "dxgi", "winemetal"] + (["d3d11"] if "d3d11" in apis else [])
        dlls = [os.path.join(MULLION, n + ".dll") for n in names]
    elif choice == "vkd3d":
        dlls = [os.path.join(DXVK, "dxgi.dll")]
    else:
        dlls = []
    return choice, dlls


# ---------------------------------------------------------------------------------------------------- library
def entry_dir(gid):
    if not re.fullmatch(r"[a-z0-9-]+", gid):
        raise Problem("bad game id")
    return os.path.join(LIBRARY, gid)


def load(gid):
    try:
        with open(os.path.join(entry_dir(gid), "game.json")) as f:
            return json.load(f)
    except OSError:
        raise Problem(f"no game '{gid}' in the library")


def save(g):
    d = entry_dir(g["id"])
    os.makedirs(d, exist_ok=True)
    with open(os.path.join(d, "game.json.tmp"), "w") as f:
        json.dump(g, f, indent=2)
    os.replace(os.path.join(d, "game.json.tmp"), os.path.join(d, "game.json"))


def size_of(path):
    total = 0
    for base, _, files in os.walk(path):
        for f in files:
            try:
                total += os.lstat(os.path.join(base, f)).st_blocks * 512
            except OSError:
                pass
    return total


def describe(g):
    d = entry_dir(g["id"])
    pictures = {k: os.path.join(d, k + ".png") for k in ("icon", "cover")}
    g = dict({"favorite": False, "added": 0, "played": 0}, **g)
    return dict(g, **{k: p if os.path.exists(p) else "" for k, p in pictures.items()}, converted=os.path.exists(os.path.join(d, "game.bin")), size=size_of(d),
                cache=size_of(os.path.join(d, "gen")), missing=not os.path.exists(g["exe"]))


def find_program(folder):
    """The game's program in a folder: the only convertible .exe, or a complaint naming the choices."""
    found = []
    for base, dirs, files in os.walk(folder):
        if base[len(folder):].count(os.sep) >= 2:
            dirs[:] = []
        found += [os.path.join(base, f) for f in files
                  if f.lower().endswith(".exe") and not re.search(r"unins|crash|setup|redist", f, re.I)]
    good = [p for p in found if inspect(p)["ok"]]
    if len(good) == 1:
        return good[0]
    if not good:
        raise Problem("no 64-bit Windows game program was found in that folder")
    raise Problem("that folder has several programs; add one of them:\n  " + "\n  ".join(sorted(good)))


def extract_icon(exe, d):
    """The program's own icon as <entry>/icon.png, if it has one."""
    spec = importlib.util.spec_from_file_location("package_app", os.path.join(ROOT, "tools/package_app.py"))
    package_app = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(package_app)
    try:
        icon = package_app.pe_icon(exe)
    except (OSError, ValueError, struct.error, StopIteration, KeyError):
        return
    if not icon:
        return
    out = os.path.join(d, "icon.png")
    if icon[1]:
        with open(out, "wb") as f:
            f.write(icon[0])
        return
    with tempfile.TemporaryDirectory() as tmp:
        ico = os.path.join(tmp, "icon.ico")
        with open(ico, "wb") as f:
            f.write(icon[0])
        subprocess.run(["sips", "-s", "format", "png", ico, "--out", out], capture_output=True)


def set_cover(g, picture):
    d = entry_dir(g["id"])
    out = os.path.join(d, "cover.png")
    if picture == "none":
        if os.path.exists(out):
            os.remove(out)
    elif subprocess.run(["sips", "-s", "format", "png", "-Z", "1200", picture, "--out", out], capture_output=True).returncode:
        raise Problem("that file is not a picture")


def add(exe, name=None):
    if os.path.isdir(exe):
        exe = find_program(os.path.abspath(exe))
    r = inspect(exe)
    if not r["ok"]:
        raise Problem(r["problem"])
    name = name or r["name"]
    base = re.sub(r"[^a-z0-9]+", "-", name.lower()).strip("-") or "game"
    gid, n = base, 2
    while os.path.exists(entry_dir(gid)):
        gid, n = f"{base}-{n}", n + 1
    g = {"id": gid, "name": name, "exe": r["exe"], "graphics": "auto", "args": "", "apis": r["apis"],
         "favorite": False, "added": int(time.time()), "played": 0}
    save(g)
    extract_icon(r["exe"], entry_dir(gid))
    return g


# ---------------------------------------------------------------------------------------------------- build
class Report:
    """How a conversion reports itself: marked lines for programs, a progress bar for people."""

    def __init__(self, machine, log_path):
        self.machine, self.log = machine, None if machine else open(log_path, "w")
        self.tty = not machine and sys.stdout.isatty()

    def step(self, n, text):
        print(f"STEP {n}/3 {text}" if self.machine else f"[{n}/3] {text}...", flush=True)

    def progress(self, done, total):
        if self.machine:
            print(f"PROGRESS {done} {total}", flush=True)
        elif self.tty and total:
            filled = 30 * done // total
            print(f"\r      {'#' * filled}{'.' * (30 - filled)} {100 * done // total:3d}%", end="", flush=True)

    def run(self, cmd, **kw):
        if self.log:
            self.log.flush()
            kw.update(stdout=self.log, stderr=subprocess.STDOUT)
        if subprocess.run(cmd, cwd=ROOT, **kw).returncode:
            if not self.log:
                raise Problem("this step failed; the log above says why")
            self.log.close()
            with open(self.log.name, errors="replace") as f:
                tail = f.readlines()[-12:]
            raise Problem(f"this step failed. The last lines of {self.log.name}:\n{''.join(tail)}")


def build_env():
    env = dict(os.environ, WINTOMAC_NO_PROGRESS="1", PYTHONUNBUFFERED="1")
    env["PATH"] = "/opt/homebrew/bin:/usr/local/bin:" + env.get("PATH", "/usr/bin:/bin")
    return env


def build(gid, machine=True):
    g = load(gid)
    r = inspect(g["exe"])
    if not r["ok"]:
        raise Problem(r["problem"])
    d = entry_dir(gid)
    if " " in d:
        raise Problem("the library path must not contain spaces (set WINTOMAC_LIBRARY)")
    gen, out = os.path.join(d, "gen"), os.path.join(d, "game.bin")
    choice, extra = graphics_dlls(g["graphics"], r["apis"])
    env = build_env()
    make = ["make", "-s"]
    report = Report(machine, os.path.join(d, "convert.log"))

    report.step(1, "Preparing")
    if choice in ("dxmt", "mullion"):
        report.run(make + [choice], env=env)
    for p in extra:
        if not os.path.exists(p):
            raise Problem(f"{os.path.relpath(p, ROOT)} is missing")

    report.step(2, "Converting the program")
    shutil.rmtree(gen, ignore_errors=True)
    py = os.path.join(ROOT, ".venv/bin/python")
    report.run([py if os.path.exists(py) else sys.executable, "-m", "recomp", g["exe"]] + r["dlls"] + extra + ["-o", gen], env=env)

    report.step(3, "Compiling (the longest part)")
    total = len(glob.glob(os.path.join(gen, "recomp_*.c")))
    done = threading.Event()

    def progress():
        while not done.wait(1):
            try:
                report.progress(os.path.getsize(os.path.join(gen, ".progress")), total)
            except OSError:
                pass

    t = threading.Thread(target=progress, daemon=True)
    t.start()
    try:
        if os.path.exists(out):
            os.remove(out)
        report.run(make + ["convert-link", f"GEN={gen}", f"OUT={out}"], env=env)
    finally:
        done.set()
        t.join()
    g.update(apis=r["apis"], built_graphics=choice)
    save(g)
    if machine:
        print(f"DONE {out}", flush=True)
    else:
        if report.tty:
            report.progress(total, total)
            print()
        print(f"Ready. Play it with:  wintomac play {gid}")


def run_game(gid):
    g = load(gid)
    d = entry_dir(gid)
    out = os.path.join(d, "game.bin")
    if not os.path.exists(out):
        raise Problem("convert the game first")
    env = dict(os.environ, DXMT_LOG_PATH="none", MULLION_LOG_PATH="none", DXVK_LOG_PATH="none")
    if g.get("built_graphics") in ("dxmt", "mullion"):
        env["WINTOMAC_DXMT"] = os.path.join(ROOT, "build", g["built_graphics"])
    g["played"] = int(time.time())
    save(g)
    os.chdir(os.path.dirname(g["exe"]))
    os.execve(out, [out, os.path.basename(g["exe"])] + shlex.split(g.get("args", "")), env)


# ---------------------------------------------------------------------------------------------- command line
def games():
    ids = sorted(os.listdir(LIBRARY)) if os.path.isdir(LIBRARY) else []
    found = [describe(load(i)) for i in ids if os.path.exists(os.path.join(LIBRARY, i, "game.json"))]
    return sorted(found, key=lambda g: g["name"].lower())


def find(word):
    """The game a person means: by id or name, or the unique start of either."""
    all_games = games()
    w = word.lower()
    for match in (lambda g: w in (g["id"], g["name"].lower()),
                  lambda g: g["id"].startswith(w) or g["name"].lower().startswith(w)):
        hits = [g for g in all_games if match(g)]
        if len(hits) == 1:
            return load(hits[0]["id"])
        if hits:
            raise Problem(f"'{word}' could be: " + ", ".join(g["id"] for g in hits))
    raise Problem(f"no game '{word}'. Run 'wintomac' to see your games.")


def human_size(n):
    for unit in ("B", "KB", "MB"):
        if n < 1000:
            return f"{n:.0f} {unit}"
        n /= 1000
    return f"{n:.1f} GB"


def status(g):
    return "files missing" if g["missing"] else "ready" if g["converted"] else "not converted"


def print_list(all_games):
    if not all_games:
        print("No games yet. Add one with:  wintomac add /path/to/game.exe")
        return
    width = max(len(g["name"]) for g in all_games)
    ids = max(len(g["id"]) for g in all_games)
    print(f"{'NAME':<{width}}  {'ID':<{ids}}  {'STATUS':<14} SIZE")
    for g in all_games:
        print(f"{g['name']:<{width}}  {g['id']:<{ids}}  {status(g):<14} {human_size(g['size'])}")


def open_app():
    app = os.path.join(ROOT, "build/Wintomac.app")
    source = os.path.join(ROOT, "app/Wintomac.swift")
    program = os.path.join(app, "Contents/MacOS/Wintomac")
    if not os.path.exists(program) or os.path.getmtime(program) < os.path.getmtime(source):
        print("Building the app...")
        if subprocess.run([os.path.join(ROOT, "tools/build_app.sh")]).returncode:
            raise Problem("the app did not build")
    subprocess.run(["open", app], check=True)


def main(argv=None):
    ap = argparse.ArgumentParser(prog="wintomac", description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--json", action="store_true", help="output for programs")
    sub = ap.add_subparsers(dest="cmd", metavar="command")
    sub.add_parser("list")
    sub.add_parser("app")
    sub.add_parser("inspect").add_argument("exe")
    p = sub.add_parser("add")
    p.add_argument("exe")
    p.add_argument("--name")
    p = sub.add_parser("set")
    p.add_argument("game")
    p.add_argument("--graphics", choices=GRAPHICS)
    p.add_argument("--args")
    p.add_argument("--name")
    p.add_argument("--cover", help="a picture for the library, or 'none'")
    p.add_argument("--favorite", action=argparse.BooleanOptionalAction, default=None)
    for c in ("info", "convert", "play", "clean"):
        sub.add_parser(c).add_argument("game")
    p = sub.add_parser("remove")
    p.add_argument("game")
    p.add_argument("--yes", action="store_true", help="do not ask")
    a = ap.parse_args(argv)
    try:
        if a.cmd in (None, "list"):
            print(json.dumps(games())) if a.json else print_list(games())
        elif a.cmd == "app":
            open_app()
        elif a.cmd == "inspect":
            print(json.dumps(inspect(a.exe), indent=None if a.json else 2))
        elif a.cmd == "add":
            g = describe(add(a.exe, a.name))
            print(json.dumps(g) if a.json else f"Added {g['name']}. Next:  wintomac convert {g['id']}")
        else:
            g = find(a.game)
            gid = g["id"]
            if a.cmd == "info":
                d = describe(g)
                if a.json:
                    print(json.dumps(d))
                else:
                    for k, v in (("Name", d["name"]), ("Status", status(d)), ("Program", d["exe"]),
                                 ("Graphics", d["graphics"]), ("Uses", ", ".join(d["apis"]) or "-"),
                                 ("Launch options", d["args"] or "-"), ("On disk", human_size(d["size"]))):
                        print(f"{k + ':':<16}{v}")
            elif a.cmd == "set":
                for k in ("graphics", "args", "name", "favorite"):
                    if getattr(a, k) is not None:
                        g[k] = getattr(a, k)
                if a.cover is not None:
                    set_cover(g, a.cover)
                save(g)
            elif a.cmd == "convert":
                if a.json:   # the app cancels by signalling us: take make and the compilers along
                    os.setpgrp()
                    signal.signal(signal.SIGTERM, lambda *_: (signal.signal(signal.SIGTERM, signal.SIG_IGN),
                                                              os.killpg(0, signal.SIGTERM), sys.exit(130)))
                build(gid, machine=a.json)
            elif a.cmd == "play":
                run_game(gid)
            elif a.cmd == "clean":
                shutil.rmtree(os.path.join(entry_dir(gid), "gen"), ignore_errors=True)
            elif a.cmd == "remove":
                if not (a.yes or a.json):
                    if not sys.stdin.isatty() or input(f"Remove {g['name']}? Its original files stay. [y/N] ").lower() != "y":
                        raise Problem("not removed (pass --yes to remove without asking)")
                shutil.rmtree(entry_dir(gid))
    except Problem as e:
        print(f"ERROR {e}" if a.json else f"wintomac: {e}", file=sys.stderr, flush=True)
        return 1
    except KeyboardInterrupt:
        print("\nStopped.", file=sys.stderr)
        return 130
    return 0


if __name__ == "__main__":
    sys.exit(main())

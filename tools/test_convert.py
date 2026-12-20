#!/usr/bin/env python3
"""The converter end to end on one of our test programs (make app-test): inspect, add, convert, run, remove."""
import json
import os
import shutil
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def main():
    with tempfile.TemporaryDirectory(prefix="wtm") as tmp:
        env = dict(os.environ, WINTOMAC_LIBRARY=os.path.join(tmp, "lib"))

        def call(*args, ok=True):
            r = subprocess.run([os.path.join(ROOT, "wintomac"), *args], env=env,
                               capture_output=True, text=True)
            assert (r.returncode == 0) == ok, f"{args}: rc={r.returncode}\n{r.stdout}\n{r.stderr}"
            return r

        game = os.path.join(tmp, "My Game")
        os.makedirs(game)
        exe = os.path.join(game, "api_cpuid.exe")
        shutil.copy(os.path.join(ROOT, "build/api_cpuid.exe"), exe)

        with open(os.path.join(game, "notes.txt"), "w") as f:
            f.write("not a program")
        assert "not a Windows program" in json.loads(call("--json", "inspect", os.path.join(game, "notes.txt")).stdout)["problem"]
        with open(exe, "rb") as f:
            image = bytearray(f.read())
        pe = int.from_bytes(image[0x3C:0x40], "little")
        image[pe + 4:pe + 6] = (0x14C).to_bytes(2, "little")
        with open(os.path.join(game, "old.exe"), "wb") as f:
            f.write(image)
        assert "32-bit" in call("add", os.path.join(game, "old.exe"), ok=False).stderr

        assert "No games yet" in call().stdout
        g = json.loads(call("--json", "add", exe, "--name", "CPU test").stdout)
        assert g["id"] == "cpu-test" and not g["converted"] and g["cover"] == ""
        call("play", "cpu", ok=False)
        out = call("convert", "cpu").stdout          # a person: steps in words, found by the start of the name
        assert "[3/3] Compiling" in out and "Ready. Play it with:  wintomac play cpu-test" in out, out
        assert "STEP" not in out
        assert call("play", "CPU test").stdout == ("threads per core > 0: 1\n"
                                                   "logical processors match GetSystemInfo: 1\n"
                                                   "cache line size is a power of two: 1\nspin count set\n")
        assert "ready" in call("list").stdout
        out = call("--json", "convert", "cpu-test").stdout   # the app: marked lines
        assert "STEP 3/3" in out and "DONE " in out, out
        [g] = json.loads(call("--json", "list").stdout)
        assert g["converted"] and g["cache"] > 0 and g["played"] > 0
        call("set", "cpu", "--favorite", "--args=-window")
        g = json.loads(call("--json", "info", "cpu").stdout)
        assert g["favorite"] and g["args"] == "-window"
        call("set", "cpu", "--cover", os.path.join(game, "notes.txt"), ok=False)
        call("clean", "cpu")
        [g] = json.loads(call("--json", "list").stdout)
        assert g["converted"] and g["cache"] == 0
        assert "pass --yes" in call("remove", "cpu", ok=False).stderr
        call("remove", "cpu", "--yes")
        assert json.loads(call("--json", "list").stdout) == [] and os.path.exists(exe)
        call("remove", "..", "--yes", ok=False)
        os.remove(os.path.join(game, "old.exe"))
        assert json.loads(call("--json", "add", game).stdout)["name"] == "api_cpuid"   # a folder works too
    print("PASS convert")


if __name__ == "__main__":
    main()

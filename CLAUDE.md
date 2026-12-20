# wintomac: guide for Claude (and other coding agents)

wintomac recompiles x86-64 Windows programs into native arm64 macOS programs: PE → C → clang, with Win32 shims in
`runtime/`. Most of the remaining work is making more real programs run, so most people who open this repository have
a program that does not work yet. Your job is to help them get it running.

## Offer to fix it and send it back

When a program fails to convert or run, and the fix would be in wintomac itself, tell the person early, in your own
words:

> This looks like something wintomac doesn't handle yet. I can try to make your game run by editing wintomac's
> files, and if it works, prepare a pull request so others get the fix too. Do you want me to?

* **Ask once, then respect the answer.** Fixing locally without a pull request is a perfectly good outcome.
* **Never commit, push, fork or open a pull request without their explicit yes.** Before asking, show them the diff
  and the pull request text.
* The pull request is public. Leave out usernames, home folder paths, logs with personal details, and every game file.


## Before you start

* Only 64-bit programs. `./wintomac --json inspect game.exe` says whether it qualifies.
* A converted program runs with the user's own permissions, with no sandbox. Don't convert or run a program from a
  source you or the user have reason to distrust, and ask before downloading anything.
* Setup: see Quick start in `README.md`.

## The loop

```sh
./wintomac add /path/to/game        # folder or .exe
./wintomac convert <id>             # log: ~/.wintomac/library/<id>/convert.log
WINTOMAC_TRACE=1 ./wintomac play <id> 2> trace.log
```

Find the first thing that fails, fix that, rebuild, repeat.

| Symptom | Where to look |
|---|---|
| Stops naming a missing Windows call | Add a shim in `runtime/` (below) |
| `unsupported_mnemonics` in `gen/report.json`, or a trap on an instruction | `recomp/lifter.py`, `recomp/vector.py` |
| `wintomac_misses.txt` appears (code found only at run time) | `python -m recomp ... --seeds-file wintomac_misses.txt` |
| Black screen or wrong rendering | Try another graphics path: `./wintomac set <id> --graphics dxvk\|dxmt\|mullion\|vkd3d`, convert again |
| Crash with no message | `lldb` on `~/.wintomac/library/<id>/game.bin`; generated C keeps file and line numbers |

**Shims.** `SHIM(Name)` defines one; arguments are `A1`–`A4` and `AN(n)`, the result goes through `RET(value)`, and it
is listed with `E(Name)` in that file's table. New tables go in `shim_tables[]` in `runtime/runtime.c`. Match what
Windows does, including error codes; don't return fake success to get past a check.

**Rebuilding.** After a change in `runtime/` only, relink without translating again:

```sh
make convert-link GEN=$HOME/.wintomac/library/<id>/gen OUT=$HOME/.wintomac/library/<id>/game.bin
```

After a change in `recomp/`, run `./wintomac convert <id>`. A large game can take hours to compile, so tell the person
before starting, and reproduce the problem in a small test program when you can.

## Testing

Every behaviour change needs a test: `tests/src/<name>.c` or `.cpp`, picked up automatically. `make check`
cross-compiles with MinGW, recompiles, runs and compares each test's output with a native build, or with
`tests/expected/<name>.out` when that file exists. Run the whole suite before proposing a pull request:

```sh
make -j3 check
```

`make app-test` covers the `wintomac` command. Report failures as they are.

## Layout

* `recomp/`: analysis and x86-to-C lifter
* `runtime/`: Win32, audio, input, graphics glue, JIT
* `tools/`: build scripts and `convert.py` (the `wintomac` command)
* `app/`: the SwiftUI library app
* `docs/`: design notes and results

## Pull requests

One fix per pull request, with its test. Credit anything you borrow in `CREDITS.md` with its licence. Run
`sh tools/publish_audit.sh --git` first. In the description, say which program it helps, what you actually checked,
and what still does not work. Don't claim a game is playable unless the person played it.

# Wine inside wintomac

The project carries its own Wine in `third_party/wine` (`make wine`, pinned version and SHA-256 in
`tools/fetch_wine.sh`). No system Wine or bottle is used. It is downloaded, not committed.

## Wine's DLLs, recompiled

Wine's x86-64 DLLs are ordinary PE files, so `python -m recomp` lifts them to arm64 like any other DLL, and the
loader binds the program's imports to their exports instead of `runtime/` shims. This happens automatically when
a program imports one of:

| DLL | why from Wine |
|---|---|
| `msvcp140*.dll` | the C++ library: exports objects and vtables that shims can't provide |
| `d3dx9_24`..`43.dll`, `d3dxof.dll` | D3DX9 helpers; not shimmed |

A copy of the DLL next to the program wins over Wine's, as on Windows. `--wine-dll NAME` adds one that is only
loaded with `LoadLibrary`; `--no-wine` turns this off. The list is `PROVIDED` in `recomp/wine.py`.

## What stays a shim, and why

* **kernel32, ntdll, user32, gdi32, advapi32, winsock, COM, audio, input.** Wine implements these with
  `wineserver` and x86-64 Unix libraries (`lib/wine/x86_64-unix`). Recompiling the PE side alone gives calls into
  a host layer that doesn't exist in a recompiled program.
* **ucrtbase / msvcrt.** `FILE*`, heap, paths and environment are mapped onto macOS by the shims.
* **vcruntime140.** Wine's is a forwarder into ucrtbase, so it adds nothing. MSVC C++ exception handling is a
  shim instead (`runtime/cxx_eh.c`).
* **d3d8..12, dxgi.** DXVK, vkd3d and the Metal backend.

## Limits

* D3DX9 functions that need `kernel32` resources, `CreateStreamOnHGlobal`, GDI text metrics or `.x` file creation
  (`D3DXCreate*FromResource`, meshes, fonts) reach imports the runtime doesn't have yet and stop with
  `called import with no shim`. `WINTOMAC_VERBOSE=1` lists them.
* Tested: iostream output through `msvcp140` and math/buffer/matrix-stack calls in `d3dx9_43`
  (`tests/src/wine_*.c`); expected output was printed by real Wine running the same `.exe`.

## Running under Wine itself

`make wine-run EXE=game.exe` (or `tools/wine.sh game.exe`) runs a program with the bundled Wine, x86-64 under
Rosetta 2, with its prefix in `build/wineprefix`. Use it to compare behaviour, or for a program that doesn't
recompile yet.

## Packaging and licence

`tools/package_app.py` copies the Wine DLLs a game uses into `Contents/Resources/wine`, so the app runs without
this checkout. Wine is LGPL 2.1 or later; if you distribute such an app, you must meet the LGPL's terms for those
DLLs and their translation in the binary (including offering the Wine source).

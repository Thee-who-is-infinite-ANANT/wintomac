# wintomac

**Turn 64-bit Windows games and programs into native Apple Silicon Mac programs.**
The `.exe` is recompiled ahead of time to arm64. No Rosetta, no virtual machine, no Wine bottle.

![Three Windows graphics programs, Direct3D 11, Direct3D 9 and Vulkan, running as Mac programs](docs/media/graphics_demos.gif)

*Unmodified Windows test programs from `tests/demo`, converted and running on an Apple Silicon Mac.*

> **Early project.** A few open-source games are playable. Most Windows games will not work yet, commercial AAA
> titles have not been tried, and anything with DRM or anti-cheat never will. If you want to play today, CrossOver
> runs far more. If you want to help build an ahead-of-time alternative, read on.

## Open-source games running

| [SuperTuxKart](https://supertuxkart.net): a race (OpenGL) | [SuperTux](https://www.supertux.org): a level (OpenGL) |
|---|---|
| ![SuperTuxKart race on the lighthouse track](docs/media/supertuxkart_race.png) | ![SuperTux level](docs/media/supertux_level.png) |
| **SuperTux: the world map** | **[Warzone 2100](https://wz2100.net): main menu (Direct3D 11)** |
| ![SuperTux world map](docs/media/supertux_map.png) | ![Warzone 2100 main menu](docs/media/warzone_menu.png) |

*The Windows releases of these games, converted by wintomac and captured during development. They have not all been
re-run on the latest code. Artwork belongs to each game's authors.*

## The app and Direct3D 12

| A console-style game library | Direct3D 12: a lit model in Wicked Engine | Direct3D 12: its hologram effect |
|---|---|---|
| ![The Wintomac app](docs/media/app_home.png) | ![Teapot drawn by the converted Windows build of Wicked Engine](docs/media/wicked_teapot.png) | ![Hologram bunny](docs/media/wicked_hologram.png) |

*[Wicked Engine](https://github.com/turanszkij/WickedEngine) also has its own Mac build. We convert the **Windows**
one, because it is a demanding Direct3D 12 test.*

## Try it

You need an Apple Silicon Mac, Xcode and [Homebrew](https://brew.sh).

```sh
python3 -m venv .venv && .venv/bin/pip install iced-x86==1.21.0
brew install molten-vk vulkan-loader vulkan-headers sdl3 faudio mingw-w64 glslang bison ccache
make wine                  # the project's own copy of Wine's DLLs (~700 MB)
make vkd3d dxvk zydis      # graphics libraries and the instruction decoder
make demo-dx11_window      # convert and run your first Windows program
./wintomac app             # or open the library app
```

Then add your own program:

```sh
./wintomac add /path/to/game     # its folder or .exe; the files stay where they are
./wintomac convert <game>        # slow the first time for a big game
./wintomac play <game>
./wintomac --help
```

## Your game doesn't work? Let an agent fix it

Open this folder in [Claude Code](https://claude.com/claude-code) (or another coding agent) and say which program fails.
[CLAUDE.md](CLAUDE.md) tells it how to debug wintomac, and to offer to fix the problem and prepare a pull request.
It asks before sending anything. Review the change yourself before you say yes.

No agent? [Open an issue](.github/ISSUE_TEMPLATE/program-report.md) with what you tried. Failures are useful too.

## What runs today

| | how | status |
|---|---|---|
| **vkQuake** (Vulkan) | recompiled exe + 11 DLLs → MoltenVK → Metal | fully playable; ships as a signed, self-contained `vkQuake.app` |
| **QuakeSpasm** (OpenGL) | recompiled, including the official build linked at 0x400000 without relocations | playable |
| **SuperTux 0.7.0** (OpenGL, MSVC build) | recompiled exe + DLLs, C++ exceptions handled by the runtime | playable: a level finished and saved; one crash seen on closing the window, not reproduced |
| **SuperTuxKart 1.5** (OpenGL 4.1, MinGW build) | recompiled exe + 25 DLLs, 94,000 functions | runs: races render with sound opened; about 110 fps uncapped in a hidden-window benchmark on an Apple M5 |
| **Warzone 2100 4.7.0** (DirectX 11 via ANGLE; OpenGL, Vulkan) | recompiled exe + DLLs + DXVK, 135,000 functions | verified playable on DirectX 11, including the 3D game itself in a window; the in-game screenshot comes out as noise; its crash-report helper must be set aside |
| **Wicked Engine 0.72.156** editor (Direct3D 12) | recompiled exe + Mullion → Metal | starts; its interface, grid and a lit 3D model draw correctly; a particle scene showed no particles; an engine editor, not a game |
| **D3D9/D3D11** | DXVK's own DLLs recompiled → Vulkan bridge → MoltenVK | test programs pixel-exact |
| **D3D12** | libvkd3d on MoltenVK (default), Mullion (below), or our own **D3D12 → Metal** backend (`WINTOMAC_D3D12_BACKEND=metal`) | Microsoft's HelloTriangle renders on both, pixel-identical; Metal path ~2x less CPU per draw |
| **Direct3D straight to Metal** (optional) | DXMT for D3D11, Mullion (a DXMT fork) for D3D12 | test programs only, plus the Warzone 2100 main menu (DXMT) and Wicked Engine (Mullion) |
| **Game library** | the `wintomac` command and a SwiftUI app (below) | add, convert, play and remove tested with a test program |
| **Runtime-generated code** | trace JIT, x86-64 → arm64 in `MAP_JIT` memory | 14–150x faster than its interpreter; 0.7–2.4x Rosetta's time on loops |
| **PS5 homebrew** (experimental) | PS5 ELF → [AnyPS5](https://github.com/boykopovar/AnyPS5) relinker → Windows PE → wintomac | test programs run natively; see `docs/ps5.md` |
| **AirSim Blocks 1.8.1** (Unreal Engine 4, DirectX 11) | recompiled exe + DXMT | early: draws its scene, and a script flew the drone through its control server; flying by keyboard or controller and frame rate not checked. On DirectX 12 (Mullion) the start view (the drone on the ground) draws with its lighting and post-processing; flying not checked there |
| **[UE5 Lumen Interior](https://extrone.itch.io/ue5-lumen-interior)** (Unreal Engine 5, DirectX 12) | recompiled exe + Mullion | early: draws its lit room with reflections; the frame rate swung between about 11 and 41 FPS (the demo's own counter, Apple M5); controls not tried; no HTTPS |

**No AAA game has been run yet.** The Unreal Engine programs tried are the two small demos above.

[![An Unreal Engine 5 demo room with a chandelier and a reflective floor, running on a Mac](docs/media/ue5_lumen.jpg)](docs/media/ue5_lumen.mp4)

*Extrone's [UE5 Lumen Interior](https://extrone.itch.io/ue5-lumen-interior) demo, recompiled and running on Apple
Silicon (DirectX 12). Click for an [18-second clip](docs/media/ue5_lumen.mp4) of its light rotating.*

[![A drone flying between towers of blocks in the AirSim Blocks demo](docs/media/airsim_flight.gif)](docs/media/airsim_flight.mp4)

*The Unreal Engine 4 demo, recompiled and running on Apple Silicon (DirectX 11), flown by a script. Click for the
[27-second clip](docs/media/airsim_flight.mp4).*

The test suite (107 programs) diffs every result against a native arm64 build or Rosetta 2, byte for byte.

## The app

![Moving through the games and into the All Games grid](docs/media/app_tour.gif)

`./wintomac app` builds a SwiftUI library: a row of games, an All Games grid, shelves, search and a details page per
game. It works with mouse, keyboard or a game controller (controller not yet tried). The app and the `wintomac`
command share one library, `~/.wintomac/library`.

## Building by hand

```sh
make check                               # all tests: cross-compile, recompile, run, compare
make recomp EXE=path/to/game.exe         # → build/game.bin ; run from the game folder
tools/package_app.sh <game_dir> <exe> [dlls...] --name "Game"     # → dist/Game.app (bundled, signed)
```

Useful switches: `WINTOMAC_HEADLESS=1` (windows stay hidden), `WINTOMAC_JOBS=N` (parallel jobs),
`WINTOMAC_CGFLAGS=-O1` (faster first build, slower code), `WINTOMAC_NO_PROGRESS=1`, `WINTOMAC_TRACE=1` (log every
Win32 call), `WINTOMAC_JIT=0`, `WINTOMAC_D3D12_BACKEND=metal`. Code the analysis missed is logged to
`wintomac_misses.txt`; feed it back with `--seeds-file`.

A call with no shim stops the program, except in optional libraries (networking, certificates, theming, crash
reporting), where it fails the way Windows would. The build lists such calls. `WINTOMAC_MISSING=soft|abort` changes
this. Compiled HLSL is cached between runs; `WINTOMAC_SHADER_CACHE=0` turns that off.

## Pipeline

```
Windows game.exe + DLLs ─► recomp (analysis + lifter) ─► C ─► clang ─► game.bin ─► Game.app
                            runtime: Win32 shims, JIT, Vulkan/Metal/OpenGL/D3D, audio, input
```

## Known limits

* **64-bit programs only.** 32-bit `.exe` files are not supported.
* **The first build of a large game is slow.** Every function is converted to C and optimised by clang:
  SuperTuxKart (94,000 functions, 1.7 GB of C) converts in about 2 minutes and then takes about 20 minutes to
  compile with 6 jobs on a 16 GB Apple M5 (about 12 with `WINTOMAC_CGFLAGS=-O1`). Rebuilds only recompile what changed.
* **No video playback.** See [docs/aaa_roadmap.md](docs/aaa_roadmap.md).
* **Programs cannot start other programs.** Named pipes work, `CreateProcess` does not.
* **Geometry shaders draw nothing on the default paths** (DXVK, vkd3d, our Metal backend) or in OpenGL. Use DXMT
  for Direct3D 11 or Mullion for Direct3D 12 (below).
* **Memory protection is not enforced**, and a program cannot catch its own access violations.
* **No HTTPS through the Windows security API (SSPI)**, and no reading of resources embedded in an `.exe`
  (`FindResource`/`LoadResource`).
* **No DRM, anti-cheat or kernel drivers**, by design.

## How it works

* **Ahead of time first.** Each guest function becomes one C function. Registers live in C locals that clang
  keeps in ARM registers, and are synced around calls only as far as interprocedural summaries require
  (`recomp/regsum.py`). Flags are computed eagerly and almost all are removed as dead code.
* **Then a JIT** for code that appears at runtime (script engines, .NET/Mono, self-modifying code) or was missed:
  an interpreter on Zydis plus a trace JIT with chaining, lazy flags and write-protect-based invalidation.
* **Memory is identity-mapped:** guest pointers are host pointers. Images are rebased into the 1 TiB+ region.
  Programs without relocations (old MinGW builds) get them synthesised from code and data analysis.
* **x86 memory ordering** is emulated with LDAPR/STLR on shared accesses and LSE atomics for `lock` operations;
  stack accesses are plain.
* **Exceptions:** a faithful ntdll SEH dispatcher, so GCC C++ exception handling runs unchanged. MSVC's C++
  handlers (`__CxxFrameHandler3`/`4`) are implemented in the runtime, adapted from
  [decanter](THIRD_PARTY_NOTICES.md).
* **Windows API:** about 6,800 shims, covering 98% of the imports in a 204-binary corpus of real games and engines
  (`tools/api_coverage.py`, `docs/api_coverage.md`). A real registry, WASAPI/XAudio2/DirectSound audio,
  XInput/raw input, Winsock, and a bridge from Steamworks to the Mac Steam client.
* **Wine's DLLs** for what shims don't cover: the C++ library (`msvcp140`) and D3DX9 are recompiled from the
  bundled Wine (`docs/wine.md`).
* **Graphics:**
  * Vulkan: generated thunks into MoltenVK.
  * D3D9 and D3D11: DXVK, recompiled.
  * D3D11, alternative: DXMT (Direct3D straight to Metal, has geometry shaders), used by converting its DLLs
    with the game: `make dxmt`, then `python -m recomp game.exe third_party/dxmt/v0.81/x86_64-windows/{d3d11,dxgi,winemetal}.dll -o ...`.
    The program looks for the native part in a `dxmt` folder beside it (`build/dxmt`), or `WINTOMAC_DXMT`.
    Tested with our Direct3D 11 test programs and Warzone 2100's main menu (not its gameplay).
  * D3D12: libvkd3d, or our Metal backend.
  * D3D12, alternative: Mullion (a DXMT fork, Direct3D straight to Metal: shader model 6.6 including 64-bit
    atomics, geometry shaders): `make mullion`, convert its `x86_64-windows/{d3d12,d3d12core,dxgi,winemetal}.dll`
    with the game, and set `WINTOMAC_DXMT=build/mullion` when running. Tested with our test programs, Wicked Engine's
    editor and the Unreal demo above.
  * OpenGL: up to 4.1 via Apple's GL.
* **Builds scale:**
  * Parallel lifting (byte-identical to serial).
  * Size-balanced files, ccache and dependency tracking. vkQuake compiles in about 66 s cold and 1 s warm.
  * The Godot editor (33M instructions) analyses in 80 s.

Details: `docs/performance.md`, `docs/d3d12.md`, `docs/d3d12_metal.md`, `docs/steam.md`, `docs/packaging.md`, `docs/ps5.md`, `docs/wine.md`.

## Contributing

Most failures are a missing Windows call or CPU instruction: small, self-contained fixes and good first pull
requests. See [CONTRIBUTING.md](CONTRIBUTING.md).

## Legal

wintomac contains no game code, keys or firmware. You supply your own games. For PS5 that means programs you
legally obtained and decrypted yourself; this project never handles keys or DRM, and doesn't bypass licence checks
or anti-cheat. Some vendors' EULAs forbid disassembly; check before recompiling commercial software.

## Licence

MIT (see [LICENSE](LICENSE)), except a few vendored third-party files listed in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

## Credits

Built on and inspired by many projects: [CREDITS.md](CREDITS.md) lists every one, from AnyPS5, DXVK, vkd3d, MoltenVK,
SDL, FAudio and Zydis to N64Recomp, box64, FEX and Wine.

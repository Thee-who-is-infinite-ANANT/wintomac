# Roadmap toward larger games

Ten steps after Warzone 2100 ran on Direct3D 11 (December 2026). Each "done" has a test in `tests/src`.

| # | Step | Status |
|---|---|---|
| 1 | Geometry shaders and stream output | **Not done.** The Vulkan layer on macOS (MoltenVK) reports neither, so DXVK cannot offer them. Emulating them is a project of its own. |
| 2 | Reading the screen back | **Partly.** Back buffer, texture, partial copy and buffer readback are exact (`dx11_readback`). Warzone's noisy screenshot has another cause, which needs the game to find. |
| 3 | `setjmp`/`longjmp` | **Done** (`crt_longjmp`). Destructors and `__finally` blocks of skipped frames do not run. |
| 4 | Missing calls that fail politely | **Done** for optional libraries (`api_missing`). `WINTOMAC_MISSING=soft` does it for everything, `abort` for nothing. |
| 5 | Missing-call report at build time | **Done.** Printed by the recompiler and stored in `report.json`. |
| 6 | Compare runtime functions with Wine | **Ongoing.** C runtime text, files, Windows strings and time, and threading match (`api_crt_text`, `api_file_ops`, `api_win_text`, `api_thread_sync`). Known gap: `LoadLibrary` still succeeds for a DLL that does not exist. |
| 7 | Pipes and helper processes | **Pipes done** (`api_pipes`, byte mode only). `CreateProcess` still does not launch programs. |
| 8 | Video playback | **Not done.** Wine's decoders sit in its Linux-style half, which wintomac does not run; this needs an AVFoundation back end. |
| 9 | Shader caching | **Done** for `D3DCompile` results (`api_shader_cache`); DXVK keeps its own pipeline cache. |
| 10 | A larger Direct3D 11 game, then Direct3D 12 | **Not started.** |

Copy protection and anti-cheat are out of scope.

## Engine support (second round)

| Added | Test |
|---|---|
| Fibers and fiber-local storage (job systems) | `api_engine` |
| Timer queues, work items, registered waits, synchronisation barriers | `api_engine` |
| `ReadFileEx`/`WriteFileEx` with completion routines | `api_engine` |
| I/O completion ports for files (asset streaming) | `api_iocp` |
| Vectored exception handlers, for raised exceptions and traps | `api_faults` |
| Mapped files report `MEM_MAPPED` | `api_filemap` |
| GPU vendor libraries (NVAPI, AGS, ...) report as absent | |
| Named events, mutexes, semaphores; APCs; `CREATE_SUSPENDED` | `api_thread_sync` |
| INI files, command-line splitting, heaps | `api_config` |
| C file errors and Windows `rename` behaviour | `api_crt_file` |
| Window timers (`SetTimer` was an empty stub) | `api_messages` |
| Version checks, truncated module paths | `api_process_info` |
| Thread-pool I/O callbacks, cleanup groups, scatter reads, processor sets | `api_threadpool` |
| File system behaviour, text conversion and case mapping | `api_filesystem`, `api_strings` |
| Text-mode reading of Windows line endings | `api_crt_file` |
| Compute, indirect dispatch, deferred contexts, queries, mipmaps | `dx11_engine` |
| BC1/3/4/5/7 textures, 4x anti-aliasing | `dx11_formats` |
| Tessellation | `dx11_stages` |
| Lock primitives under contention (checked for flakiness) | `api_locks` |
| `LocalFileTimeToFileTime`, `mktime` normalisation | `api_time` |
| Start-up machine queries, `LocalSize` | `api_sysinfo` |

Known gaps found on the way:

* `VirtualProtect` does not enforce protection, and reserved memory already counts as committed. macOS pages are
  16 KB where Windows' are 4 KB, so this needs care.
* A real access violation is not turned into a Windows exception, so `__try` and vectored handlers cannot catch it.
* Completion ports do not take sockets.
* Geometry shaders draw nothing on the DXVK path (MoltenVK has no geometry stage) or on Direct3D 12.
  Direct3D 11 has them through DXMT (below).
* C text mode translates line endings when reading, not when writing.

## Direct3D 11 on Metal (DXMT)

`make dxmt` fetches DXMT v0.81 (LGPL-2.1+). Its `d3d11.dll`, `dxgi.dll` and `winemetal.dll` are recompiled like
any other library; `runtime/dxmt.c` answers the calls they would make into Wine and passes them to DXMT's native
`winemetal.so`. All our Direct3D 11 test programs give the same results on it as on DXVK, and geometry shaders
draw (`dx11mtl_geometry`). Creating and presenting a swap chain from a render thread works (`dx11mtl_thread`).
Not yet tried with a game, and what appears in a visible window has not been checked.

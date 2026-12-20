"""Wine as the provider of Windows DLLs (docs/wine.md).

The project carries its own Wine in third_party/wine (tools/fetch_wine.sh). Wine's x86-64 DLLs are ordinary PE
files, so the recompiler lifts them to arm64 like any other DLL, and the loader binds imports to their exports
instead of runtime/ shims.

Only DLLs whose own imports the runtime can satisfy are taken: plain user-mode libraries. kernel32, ntdll,
user32 and the rest of the system layer talk to wineserver and Wine's x86-64 Unix halves, so they stay shims.
"""
from __future__ import annotations

import os
import re

from . import pe as pe_mod

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DLL_DIR = os.path.join(ROOT, "third_party", "wine", "lib", "wine", "x86_64-windows")

# The C++ library and D3DX9, which the runtime does not shim (tests/src/wine_*.c run msvcp140 and d3dx9_43;
# the other names are siblings from the same Wine sources). Add a family here only with a test.
# Wine's vcruntime140 is not listed: it only forwards to ucrtbase, which is shimmed anyway.
PROVIDED = re.compile(r"^(msvcp140(_1|_2|_atomic_wait|_codecvt_ids)?|d3dxof|d3dx9_(2[4-9]|3\d|4[0-3]))\.dll$")


def _norm(name: str) -> str:
    name = name.lower()
    return name if name.endswith(".dll") else name + ".dll"


def _find(directory: str, name: str) -> str | None:
    try:
        for f in os.listdir(directory or "."):
            if f.lower() == name:
                return os.path.join(directory, f)
    except OSError:
        pass
    return None


def resolve(images: list[str], extra: list[str] = (), dll_dir: str = DLL_DIR) -> list[str]:
    """DLL paths to recompile in addition to `images` (program first).

    A DLL is added when something imports it (transitively) and it is in PROVIDED, or it is named in `extra`
    (programs that only LoadLibrary it). As on Windows, a copy next to the program wins over Wine's."""
    exe_dir = os.path.dirname(os.path.abspath(images[0]))
    have = {os.path.basename(p).lower() for p in images}
    added: list[str] = []

    def imports_of(path):
        return [_norm(i.dll) for i in pe_mod.parse(path).imports]

    queue = [(_norm(n), True) for n in extra]
    for p in images:
        queue += [(d, False) for d in imports_of(p)]
    while queue:
        name, forced = queue.pop(0)
        if name in have or not (forced or PROVIDED.match(name)):
            continue
        path = _find(exe_dir, name) or _find(dll_dir, name)
        if not path:
            if forced:
                raise FileNotFoundError(f"{name}: not next to the program or in {dll_dir}")
            continue
        have.add(name)
        added.append(path)
        queue += [(d, False) for d in imports_of(path)]
    return added

#!/bin/sh
# Fetch Wine (LGPL-2.1) into third_party/wine, so the project carries its own copy and needs no system install.
# Binaries are Gcenx's macOS builds (the ones WineHQ's download page points to), pinned by SHA-256.
#
#   third_party/wine/bin/wine                        the Wine loader (x86-64; runs under Rosetta 2)
#   third_party/wine/lib/wine/x86_64-windows/*.dll   Wine's Windows DLLs, which `recomp --wine` recompiles to arm64
#   third_party/wine/lib/wine/x86_64-unix/*.so       their host halves (used by bin/wine only)
set -e
VER=11.0_1
SHA=b50dc50ec7f41d58b115a6b685d4d1315ba3c797bd3aa0f49213f2703cb82388
ROOT=$(cd "$(dirname "$0")/.." && pwd)
D=$ROOT/third_party/wine
T=wine-stable-$VER-macos-x64.tar.xz
if [ -f "$D/.version" ] && [ "$(cat "$D/.version")" = "$VER" ]; then echo "[wine] $VER already in $D"; exit 0; fi
mkdir -p "$ROOT/third_party/wine-dl" && cd "$ROOT/third_party/wine-dl"
[ -f $T ] || { curl -fL --retry 3 -sS -o $T.part https://github.com/Gcenx/macOS_Wine_builds/releases/download/$VER/$T && mv $T.part $T; }
echo "$SHA  $T" | shasum -a 256 -c - >/dev/null || { echo "[wine] checksum mismatch: $(shasum -a 256 $T)"; exit 1; }
rm -rf x && mkdir x && tar xJf $T -C x
# the archive is an app bundle: keep its Contents/Resources/wine tree (bin, lib, share)
src=$(find x -type d -path '*/Contents/Resources/wine' | head -1)
[ -n "$src" ] || { echo "[wine] unexpected archive layout"; exit 1; }
rm -rf "$D" && mv "$src" "$D" && echo "$VER" > "$D/.version"
cd "$ROOT" && rm -rf "$ROOT/third_party/wine-dl"
echo "[wine] $VER installed to $D ($(ls "$D/lib/wine/x86_64-windows" | wc -l | tr -d ' ') x86-64 modules)"

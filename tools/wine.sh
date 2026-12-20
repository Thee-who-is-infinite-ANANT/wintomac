#!/bin/sh
# Run a Windows program under the project's own Wine (third_party/wine), not any system one:
#   tools/wine.sh game.exe [args...]
# This is plain Wine (x86-64 under Rosetta 2), for comparing behaviour or for programs that don't recompile yet.
# The prefix (Wine's C: drive and registry) lives in build/wineprefix unless WINEPREFIX is set.
ROOT=$(cd "$(dirname "$0")/.." && pwd)
W=$ROOT/third_party/wine
[ -x "$W/bin/wine" ] || { echo "[wine] not fetched yet: make wine" >&2; exit 1; }
export WINEPREFIX="${WINEPREFIX:-$ROOT/build/wineprefix}"
export WINEDEBUG="${WINEDEBUG:--all}"
export WINEDLLOVERRIDES="${WINEDLLOVERRIDES:-mscoree,mshtml,winedbg.exe=}"   # no Mono/Gecko prompts; a crash exits instead of waiting in a debugger
export MVK_CONFIG_LOG_LEVEL="${MVK_CONFIG_LOG_LEVEL:-0}"
mkdir -p "$WINEPREFIX"
exec "$W/bin/wine" "$@"

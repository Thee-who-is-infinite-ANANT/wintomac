#!/bin/sh
# 64-bit atomic min/max through our patched SPIRV-Cross, run on this Mac's GPU (needs glslang; Apple8 GPU or newer).
set -e
cd "$(dirname "$0")/.."
X=third_party/spirv-cross/install/bin/spirv-cross
B=build/atomic64
mkdir -p $B
for n in buf img refused; do glslangValidator -V --target-env vulkan1.2 tests/metal/atomic64_$n.comp -o $B/$n.spv >/dev/null; done
for n in buf img; do $X --msl --msl-version 30100 $B/$n.spv --output $B/$n.metal; done
clang -fobjc-arc -framework Metal -framework Foundation tests/metal/atomic64_run.m -o $B/run
{ $B/run $B/buf.metal $B/img.metal
  $X --msl --msl-version 30100 $B/refused.spv 2>&1 >/dev/null | sed -n 's/.*\(MSL cannot.*\)/refused: \1/p'
} > $B/out.txt
diff tests/metal/atomic64.expected $B/out.txt && echo "PASS atomic64"

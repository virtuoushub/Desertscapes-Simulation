#!/usr/bin/env bash
set -euo pipefail

code=/src/Code
checks=/opt/obj-verification
scratch=$(mktemp -d)
trap 'rm -rf -- "$scratch"' EXIT

g++ -std=c++14 -O2 -fopenmp -I"$code/Include" \
    "$checks/transverse.cpp" "$code/Source/desert.cpp" \
    "$code/Source/desert-flow.cpp" "$code/Source/desert-simulation.cpp" \
    -o "$scratch/transverse" 2>&1 | tee build.log
timeout 300 "$scratch/transverse" 2>&1 | tee transverse.log
test -s transverse.obj

# Preserve all reports even when one check fails.
status=0
timeout 90 python3 "$checks/geometry.py" transverse.heights transverse.obj 2>&1 | tee geometry.log || status=1
timeout 90 node "$checks/browser.cjs" 2>&1 | tee browser.log || status=1
timeout 90 blender --background --factory-startup --python-exit-code 1 \
    --python "$checks/blender.py" 2>&1 | tee blender.log || status=1
exit "$status"

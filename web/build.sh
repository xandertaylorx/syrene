#!/bin/sh
# Rebuilds site/syrene.wasm and site/params.js from the plugin source.
# Needs Zig for its WebAssembly C++ toolchain: `pip install ziglang`, or set ZIG to a zig binary.
set -e
cd "$(dirname "$0")/.."
python3 web/gen.py
${ZIG:-python3 -m ziglang} c++ -target wasm32-wasi -mexec-model=reactor -mcpu=generic+simd128+bulk_memory \
  -std=c++20 -O3 -fno-exceptions -fno-rtti -s -Iweb/shim web/engine.cpp -o site/syrene.wasm
ls -l site/syrene.wasm

#!/bin/sh
# Run from any directory. Keep this build apart from interactive playtests.
set -eu
cd "$(dirname "$0")/.."
decoder=${FFMPEG:-$(command -v ffmpeg || true)}
if [ ! -x "$decoder" ]; then
    echo "Install ffmpeg or set FFMPEG to its absolute path for the opening comic test." >&2
    exit 1
fi
cmake -S . -B build-desktop-check -G Ninja -DCMAKE_BUILD_TYPE=Release -DBRINK_FFMPEG="$decoder"
cmake --build build-desktop-check --parallel "${CMAKE_BUILD_PARALLEL_LEVEL:-4}"
ctest --test-dir build-desktop-check --output-on-failure --no-tests=error

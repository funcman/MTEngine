#!/usr/bin/env bash
set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
build="$root/build"
qt_prefix="${1:-}"

git -C "$root" submodule update --init --recursive

if [[ -z "$qt_prefix" ]]; then
    qt_source="$root/3rd/qtbase"
    if [[ ! -f "$qt_source/CMakeLists.txt" ]]; then
        echo "Provide a Qt 6.8.5 installation prefix or initialize 3rd/qtbase." >&2
        exit 1
    fi
    qt_prefix="$build/qt"
    cmake -Wno-deprecated -S "$qt_source" -B "$build/qtbase" -G Ninja \
        -DCMAKE_BUILD_TYPE=Release "-DCMAKE_INSTALL_PREFIX=$qt_prefix" \
        -DQT_BUILD_TESTS=OFF -DQT_BUILD_EXAMPLES=OFF
    cmake --build "$build/qtbase"
    cmake --install "$build/qtbase"
fi

cmake -Wno-deprecated -S "$root" -B "$build/engine" -G Ninja \
    -DCMAKE_BUILD_TYPE=Release "-DCMAKE_PREFIX_PATH=$qt_prefix"
cmake --build "$build/engine"

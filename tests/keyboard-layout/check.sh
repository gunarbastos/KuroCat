#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT
CXX="${CXX:-c++}"
"$CXX" -std=c++17 -O2 -I "$ROOT/shared" \
    "$ROOT/tests/keyboard-layout/render_test.cpp" -o "$WORK/render_test" \
    $(pkg-config --cflags --libs cairo pangocairo)
"$WORK/render_test" compact "$WORK/compact.png"
"$WORK/render_test" advantage "$WORK/advantage360.png"

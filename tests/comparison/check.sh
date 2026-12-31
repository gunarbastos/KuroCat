#!/usr/bin/env bash
set -euo pipefail
root="$(cd "$(dirname "$0")/../.." && pwd)"
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT
c++ -std=c++17 -O0 "$root/tests/comparison/gtk_test.cpp" -o "$work/gtk-test" \
    $(pkg-config --cflags --libs gtk+-3.0 cairo x11 xi gstreamer-1.0 gstreamer-app-1.0) -lpthread -ldl
mkdir -p "$work/config" "$work/runtime"
chmod 700 "$work/runtime"
unset WAYLAND_DISPLAY DISPLAY DBUS_SESSION_BUS_ADDRESS
export HOME="$work" XDG_CONFIG_HOME="$work/config" KUROCAT_COMPARISON_TEST_HOME="$work/config"
export XDG_DATA_HOME="$work/data" XDG_CACHE_HOME="$work/cache" XDG_RUNTIME_DIR="$work/runtime"
export GDK_BACKEND=x11 NO_AT_BRIDGE=1 GSETTINGS_BACKEND=memory GIO_USE_VFS=local
xvfb-run -a -s "-screen 0 1600x1000x24" dbus-run-session -- "$work/gtk-test" "$@"

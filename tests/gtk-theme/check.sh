#!/usr/bin/env bash
set -euo pipefail
root="$(cd "$(dirname "$0")/../.." && pwd)"
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT
c++ -std=c++17 -O0 "$root/tests/gtk-theme/gtk_test.cpp" -o "$work/gtk-test" \
    $(pkg-config --cflags --libs gtk+-3.0 cairo x11 xi xtst gstreamer-1.0 gstreamer-app-1.0) -lpthread -ldl

# Isolate KDE's generated colors.css, so each run uses its own Breeze palette.
unset WAYLAND_DISPLAY DISPLAY DBUS_SESSION_BUS_ADDRESS
export HOME="$work" XDG_CONFIG_HOME="$work/config" XDG_RUNTIME_DIR="$work/runtime"
export XDG_DATA_HOME="$work/data" XDG_CACHE_HOME="$work/cache"
export GDK_BACKEND=x11 NO_AT_BRIDGE=1 GSETTINGS_BACKEND=memory GIO_USE_VFS=local
mkdir -m 700 "$XDG_CONFIG_HOME" "$XDG_RUNTIME_DIR"
for theme in Breeze-Dark Breeze; do
    test -r "/usr/share/themes/$theme/gtk-3.0/gtk.css" || { echo "Missing GTK 3 theme: $theme" >&2; exit 1; }
    GTK_THEME="$theme" xvfb-run -a dbus-run-session -- \
        sh -c 'export KUROCAT_TEST_DISPLAY="$DISPLAY"; exec "$1"' sh "$work/gtk-test"
done

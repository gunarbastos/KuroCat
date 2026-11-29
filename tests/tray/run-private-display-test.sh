#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/../.." && pwd)"

if [ "${KUROCAT_TRAY_TEST_INNER:-}" = "1" ]; then
    mkdir -p "$KUROCAT_TRAY_TEST_DIR/home" "$KUROCAT_TRAY_TEST_DIR/config" \
        "$KUROCAT_TRAY_TEST_DIR/data" "$KUROCAT_TRAY_TEST_DIR/cache"
    export HOME="$KUROCAT_TRAY_TEST_DIR/home"
    export XDG_CONFIG_HOME="$KUROCAT_TRAY_TEST_DIR/config"
    export XDG_DATA_HOME="$KUROCAT_TRAY_TEST_DIR/data"
    export XDG_CACHE_HOME="$KUROCAT_TRAY_TEST_DIR/cache"
    export GDK_BACKEND=x11
    export KUROCAT_TRAY_ICON="$ROOT/linux/kurocat-tray.svg"

    python3 "$ROOT/tests/tray/status_notifier_host.py" \
        >"$KUROCAT_TRAY_TEST_DIR/host.log" 2>&1 &
    host_pid=$!
    sleep 0.5
    env KUROCAT_NO_REDIRECT=1 KUROCAT_TRAY_DEBUG=1 KUROCAT_TEST_ALLOW_MULTIPLE=1 \
        "$ROOT/linux/kurocat" >"$KUROCAT_TRAY_TEST_DIR/app.log" 2>&1 &
    app_pid=$!

    set +e
    wait "$host_pid"
    test_rc=$?
    set -e
    kill "$app_pid" >/dev/null 2>&1 || true
    wait "$app_pid" >/dev/null 2>&1 || true
    cat "$KUROCAT_TRAY_TEST_DIR/host.log"
    cat "$KUROCAT_TRAY_TEST_DIR/app.log"
    exit "$test_rc"
fi

for tool in Xephyr xdpyinfo dbus-run-session python3 import; do
    command -v "$tool" >/dev/null || {
        echo "missing test dependency: $tool" >&2
        exit 2
    }
done

display=""
for candidate in 91 92 93 94 95 96 97 98 99; do
    if ! DISPLAY=":$candidate" xdpyinfo >/dev/null 2>&1; then
        display=":$candidate"
        break
    fi
done
if [ -z "$display" ]; then
    echo "no free private X11 display in :91..:99" >&2
    exit 2
fi

test_dir="$(mktemp -d /tmp/kurocat-tray-test.XXXXXX)"
screenshot="${1:-$test_dir/tray-menu.png}"
Xephyr "$display" -screen 1280x720 -ac -br -noreset \
    >"$test_dir/xephyr.log" 2>&1 &
xephyr_pid=$!
trap 'kill "$xephyr_pid" >/dev/null 2>&1 || true' EXIT

ready=false
for _ in $(seq 1 30); do
    if DISPLAY="$display" xdpyinfo >/dev/null 2>&1; then
        ready=true
        break
    fi
    sleep 0.1
done
if [ "$ready" != true ]; then
    cat "$test_dir/xephyr.log" >&2
    echo "private display did not start" >&2
    exit 2
fi

export DISPLAY="$display"
export KUROCAT_TRAY_TEST_DIR="$test_dir"
export KUROCAT_TRAY_SCREENSHOT="$screenshot"
export KUROCAT_TRAY_TEST_INNER=1
dbus-run-session -- "$0"
echo "tray test artifacts: $test_dir"
echo "tray test screenshot: $screenshot"

#!/usr/bin/env bash
# Keep the trial's settings, stats, keyboard themes and autostart entry separate.
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
if [[ ! -x "$here/kurocat" ]]; then
    echo "Build the comparison copy with bash linux/build.sh first." >&2
    exit 1
fi
config="${XDG_CONFIG_HOME:-$HOME/.config}"
trial="$config/kurocat-comparison"
if [[ ! -d "$trial/kurocat" ]]; then
    mkdir -p "$trial"
    seed="$(mktemp -d "$trial/.seed.XXXXXXXX")"
    trap 'rm -rf -- "$seed"' EXIT
    for entry in config.ini keyboards; do
        if [[ -e "$config/kurocat/$entry" ]]; then
            cp -R -- "$config/kurocat/$entry" "$seed/"
        fi
    done
    mv -T -- "$seed" "$trial/kurocat"
    trap - EXIT
fi
export XDG_CONFIG_HOME="$trial" KUROCAT_NO_REDIRECT=1
exec "$here/kurocat" "$@"

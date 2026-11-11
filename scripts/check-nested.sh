#!/usr/bin/env bash
set -euo pipefail

SRC="$(cd "$(dirname "$0")/.." && pwd)"
CFG="$(mktemp -d /tmp/crt-check.XXXXXX)"
OUT=/tmp/crt-effect-status.txt
LOG=/tmp/crt-effect-nested.log

trap 'rm -rf "$CFG"' EXIT

cat > "$CFG/kwinrc" <<'CONFIG'
[Plugins]
kwin_effect_crtEnabled=true
CONFIG

export CFG OUT LOG

env \
    CRT_EFFECT_OUTPUT="*" \
    QT_PLUGIN_PATH="$SRC/build/bin:${QT_PLUGIN_PATH:-}" \
    XDG_CONFIG_HOME="$CFG" \
    dbus-run-session -- bash -c '
        kwin_wayland --width 1600 --height 900 --scale 1.0 --no-lockscreen >"$LOG" 2>&1 &
        kwin_pid=$!

        cleanup() {
            kill "$kwin_pid" 2>/dev/null || true
            wait "$kwin_pid" 2>/dev/null || true
        }
        trap cleanup EXIT

        ready=false
        for i in $(seq 1 30); do
            if qdbus org.kde.KWin /Effects >/dev/null 2>&1; then
                ready=true
                break
            fi
            sleep 0.5
        done

        {
            echo "=== Nested KWin ready ==="
            echo "$ready"
            echo
            echo "=== Effect list ==="
            qdbus org.kde.KWin /Effects org.kde.kwin.Effects.listOfEffects
            echo
            echo "=== Supported ==="
            qdbus org.kde.KWin /Effects org.kde.kwin.Effects.isEffectSupported kwin_effect_crt
            echo
            echo "=== Loaded ==="
            qdbus org.kde.KWin /Effects org.kde.kwin.Effects.isEffectLoaded kwin_effect_crt
            echo
            echo "=== Support information ==="
            qdbus org.kde.KWin /Effects org.kde.kwin.Effects.supportInformation kwin_effect_crt
        } > "$OUT" 2>&1
        sleep "${CRT_NESTED_HOLD_SECONDS:-0}"
    '

echo "Diagnostic results: $OUT"
echo "Nested KWin log:    $LOG"

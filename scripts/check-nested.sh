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
    "$SRC/scripts/dbus-run-isolated.sh" bash -c '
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
        if [[ "${CRT_TEST_GEOMETRY_CHANGES:-0}" == "1" ]]; then
              echo "=== Waiting for initial native LUT ==="
              sleep 3

              echo "=== Checking KWin reconfigure method ==="
              if ! qdbus org.kde.KWin /KWin | grep -q 'reconfigure'; then
                  echo "KWin reconfigure method not found"
                  exit 1
              fi

              qdbus org.kde.KWin /Effects | grep -i reconfig || true
              echo "=== Change 1: top-left radius = 0.05 ==="
              kwriteconfig6 --file "$CFG/kwinrc" \
                  --group CRT --key TopLeftRadius 0.05

              qdbus org.kde.KWin /Effects org.kde.kwin.Effects.reconfigureEffect kwin_effect_crt
              sleep 3

              echo "=== Change 2: top-left radius = 0.15 ==="
              kwriteconfig6 --file "$CFG/kwinrc" \
                  --group CRT --key TopLeftRadius 0.15

              qdbus org.kde.KWin /Effects org.kde.kwin.Effects.reconfigureEffect kwin_effect_crt
              sleep 3

              echo "=== Rapid geometry changes ==="

              for radius in 0.04 0.08 0.12 0.20; do
                  kwriteconfig6 --file "$CFG/kwinrc" \
                      --group CRT --key TopLeftRadius "$radius"

                  qdbus org.kde.KWin /Effects \
                      org.kde.kwin.Effects.reconfigureEffect kwin_effect_crt
              done

              sleep 4

              echo "=== Geometry-change test completed ==="
          fi

          sleep "${CRT_NESTED_HOLD_SECONDS:-0}"
    '

echo "Diagnostic results: $OUT"
echo "Nested KWin log:    $LOG"

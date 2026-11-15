#!/usr/bin/env bash
set -euo pipefail

SRC="$(cd "$(dirname "$0")/.." && pwd)"
CFG="$(mktemp -d /tmp/crt-visual.XXXXXX)"
LOG=/tmp/crt-effect-visual.log
CAPTURE=/tmp/crt-effect-visual.png
SOCKET="crt-visual-$$"
READY="/tmp/crt-visual-ready-$$"
RELEASE="/tmp/crt-visual-release-$$"
session_pid=""

cleanup() {
    touch "$RELEASE" 2>/dev/null || true
    if [[ -n "$session_pid" ]]; then
        kill "$session_pid" 2>/dev/null || true
        wait "$session_pid" 2>/dev/null || true
    fi
    rm -rf "$CFG"
    rm -f "$READY" "$RELEASE"
}
trap cleanup EXIT INT TERM

cat > "$CFG/kwinrc" <<'CONFIG'
[Plugins]
kwin_effect_crtEnabled=true

[CRT]
HorizontalPosition=0.00
VerticalPosition=0.00
HorizontalSize=0.90
VerticalSize=0.90
LinkEdges=false
TopCurvature=0.08
BottomCurvature=0.05
LeftCurvature=0.04
RightCurvature=0.06
LinkCorners=false
TopLeftRadius=0.20
TopRightRadius=0.12
BottomLeftRadius=0.08
BottomRightRadius=0.04
CONFIG

export CRT_EFFECT_OUTPUT="*"
export QT_PLUGIN_PATH="$SRC/build/bin:${QT_PLUGIN_PATH:-}"
export XDG_CONFIG_HOME="$CFG"

kwriteconfig6 --file "$CFG/kwinrc"     --group Plugins     --key kwin_effect_crtEnabled     "${CRT_TEST_EFFECT_ENABLED:-true}"

kwriteconfig6 --file "$CFG/kwinrc" --group CRT --key ImageInsetsEnabled "${CRT_TEST_IMAGE_INSETS_ENABLED:-false}"
kwriteconfig6 --file "$CFG/kwinrc" --group CRT --key InsetLeftPercent "${CRT_TEST_INSET_LEFT_PERCENT:-0}"
kwriteconfig6 --file "$CFG/kwinrc" --group CRT --key InsetRightPercent "${CRT_TEST_INSET_RIGHT_PERCENT:-0}"
kwriteconfig6 --file "$CFG/kwinrc" --group CRT --key InsetTopPercent "${CRT_TEST_INSET_TOP_PERCENT:-0}"
kwriteconfig6 --file "$CFG/kwinrc" --group CRT --key InsetBottomPercent "${CRT_TEST_INSET_BOTTOM_PERCENT:-0}"

# CRT_TEST_CONFIG_GEOMETRY_V1
if [[ "${CRT_TEST_CONFIG_GEOMETRY:-0}" == "1" ]]; then
    kwriteconfig6 --file "$CFG/kwinrc" --group CRT --key RotationDegrees "${CRT_TEST_ROTATION_DEG:-0}"
    kwriteconfig6 --file "$CFG/kwinrc" --group CRT --key RotationCenterX "${CRT_TEST_ROTATION_CENTER_X:-0.5}"
    kwriteconfig6 --file "$CFG/kwinrc" --group CRT --key RotationCenterY "${CRT_TEST_ROTATION_CENTER_Y:-0.5}"
    kwriteconfig6 --file "$CFG/kwinrc" --group CRT --key HorizontalPosition "${CRT_TEST_HORIZONTAL_POSITION:-0}"
    kwriteconfig6 --file "$CFG/kwinrc" --group CRT --key VerticalPosition "${CRT_TEST_VERTICAL_POSITION:-0}"
    kwriteconfig6 --file "$CFG/kwinrc" --group CRT --key HorizontalSize "${CRT_TEST_HORIZONTAL_SIZE:-1}"
    kwriteconfig6 --file "$CFG/kwinrc" --group CRT --key VerticalSize "${CRT_TEST_VERTICAL_SIZE:-1}"
fi



"$SRC/scripts/dbus-run-isolated.sh" bash -c '
    set -euo pipefail
    SOCKET="$1"
    SRC="$2"
    LOG="$3"
    READY="$4"
    RELEASE="$5"

    QT_FORCE_STDERR_LOGGING=1 "${CRT_NESTED_KWIN_BIN:-kwin_wayland}" --socket "$SOCKET" \
        --width "${CRT_NESTED_WIDTH:-1600}" \
        --height "${CRT_NESTED_HEIGHT:-900}" \
        --scale 1.0 --no-lockscreen --no-global-shortcuts >"$LOG" 2>&1 &
    kp=$!

    HOST_WAYLAND_DISPLAY="${WAYLAND_DISPLAY:-}"
    export WAYLAND_DISPLAY="$SOCKET"
    export QT_QPA_PLATFORM=wayland
    pp=""
    kcm_pid=""

    cleanup_inner() {
        [[ -n "$kcm_pid" ]] && kill "$kcm_pid" 2>/dev/null || true
        [[ -n "$pp" ]] && kill "$pp" 2>/dev/null || true
        kill "$kp" 2>/dev/null || true
        [[ -n "$pp" ]] && wait "$pp" 2>/dev/null || true
        wait "$kp" 2>/dev/null || true
    }
    trap cleanup_inner EXIT INT TERM

    ready=false
    for i in $(seq 1 40); do
        if wayland-info >/dev/null 2>&1; then
            ready=true
            break
        fi
        sleep 0.25
    done

    if [[ "$ready" != true ]]; then
        echo "Nested Wayland socket did not become ready."
        exit 1
    fi

    # Record nested KWin runtime independently of Qt logging.
    {
        echo "=== Nested KWin process ==="
        ps -o pid,ppid,comm,args -p "$kp" || true

        echo
        echo "=== Actual executable ==="
        readlink -f "/proc/$kp/exe" || true

        echo
        echo "=== Standard output/error destinations ==="
        readlink "/proc/$kp/fd/1" || true
        readlink "/proc/$kp/fd/2" || true

        echo
        echo "=== Loaded KWin library ==="
        grep -m 1 "libkwin.so" "/proc/$kp/maps" || true

        echo
        echo "=== CRT diagnostic environment ==="
        tr "\0" "\n" < "/proc/$kp/environ" |
            grep -E "^(CRT_|QT_LOGGING)" || true
    } > /tmp/crt-kwin-runtime-check.txt

    if [[ "${CRT_VISUAL_EMPTY_SCENE:-0}" == "1" ]]; then
        echo "Empty nested scene: test pattern disabled."
        sleep 3600 &
    else
        python3 "$SRC/scripts/test-pattern.py" &
    fi
    pp=$!
    sleep 4

    if ! kill -0 "$pp" 2>/dev/null; then
        echo "Test-pattern client exited unexpectedly."
        exit 1
    fi

    if [[ "${CRT_VISUAL_KCM:-0}" == "1" ]]; then
        echo "Launching isolated CRT KCM."
        if [[ "${CRT_VISUAL_KCM_HOST:-0}" == "1" ]]; then
            if [[ -z "$HOST_WAYLAND_DISPLAY" ]]; then
                echo "ERROR: Host Wayland display is unavailable."
                exit 1
            fi

            env WAYLAND_DISPLAY="$HOST_WAYLAND_DISPLAY" \
                "$SRC/build/bin/crt_kcm_test_host" \
                "$SRC/build/bin/kwin/effects/configs/kwin_effect_crt_config.so" \
                >/tmp/crt-kcm-nested.log 2>&1 &
        else
            "$SRC/build/bin/crt_kcm_test_host" \
                "$SRC/build/bin/kwin/effects/configs/kwin_effect_crt_config.so" \
                >/tmp/crt-kcm-nested.log 2>&1 &
        fi
        kcm_pid=$!
    fi


    if [[ "${CRT_VISUAL_KCM:-0}" == "1" ]]; then
        sleep 1
        if ! kill -0 "$kcm_pid" 2>/dev/null; then
            echo "ERROR: CRT settings host exited."
            cat /tmp/crt-kcm-nested.log
            exit 1
        fi
        echo "CRT settings host is running."

    fi

    touch "$READY"

    while [[ ! -e "$RELEASE" ]]; do
        kill -0 "$kp" 2>/dev/null || exit 1
        kill -0 "$pp" 2>/dev/null || exit 1
        sleep 0.25
    done
' _ "$SOCKET" "$SRC" "$LOG" "$READY" "$RELEASE" &
session_pid=$!

ready=false
for i in $(seq 1 80); do
    if [[ -e "$READY" ]]; then
        ready=true
        break
    fi
    kill -0 "$session_pid" 2>/dev/null || break
    sleep 0.25
done

if [[ "$ready" != true ]]; then
    echo "Nested session failed to become ready."
    tail -50 "$LOG"
    exit 1
fi

echo "Nested session ready; locating test window."

if [[ "${CRT_VISUAL_SKIP_CAPTURE:-0}" == "1" ]]; then
    echo "Skipping screenshot; interactive test remains available."
else
if ! command -v kdotool >/dev/null 2>&1; then
    echo "ERROR: kdotool is required for automatic window capture."
    exit 1
fi

# Identify the host window containing our nested KWin session.
window_id="$(
    kdotool search --name "KDE Wayland Compositor" 2>/dev/null |
        head -n 1
)"

if [[ -z "$window_id" ]]; then
    echo "ERROR: Could not find the nested KWin window."
    exit 1
fi

# Focus it before taking the screenshot.
kdotool windowactivate "$window_id"
sleep 0.5

echo "Capturing nested KWin window only."
rm -f "$CAPTURE"

env -u XDG_CONFIG_HOME spectacle --activewindow --background \
    --nonotify --output "$CAPTURE"

if [[ ! -s "$CAPTURE" ]]; then
    echo "ERROR: Screenshot was not created."
    exit 1
fi

echo "=== Capture ==="
file "$CAPTURE"
echo "Saved to $CAPTURE"

fi

if [[ "${CRT_VISUAL_KCM:-0}" == "1" || "${CRT_VISUAL_HOLD:-0}" == "1" ]]; then
    echo "Nested session remains open for interactive testing."
    read -r -p "Press Enter to close the nested test: " _
fi

# The nested shell owns kcm_pid and handles its cleanup.
# Signal that shell to shut down its clients and compositor.
touch "$RELEASE"
wait "$session_pid"
session_pid=""

echo "=== Nested KWin errors ==="
grep -Ei 'error|failed|fatal|shader|framebuffer' "$LOG" | tail -20 || true

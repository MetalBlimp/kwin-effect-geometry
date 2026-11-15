#!/usr/bin/env bash
set -euo pipefail

# Launch nested KWin tests in their own process group and
# private mount namespace, protecting the host document portal.

if (( $# == 0 )); then
    echo "Usage: $0 command [arguments...]" >&2
    exit 2
fi

host_pgid="$(ps -o pgid= -p "$$" | tr -d ' ')"

# setsid creates a separate session and process group.
setsid bwrap \
    --bind / / \
    --dev-bind /dev /dev \
    --tmpfs "$XDG_RUNTIME_DIR/doc" \
    --die-with-parent \
    -- \
    dbus-run-session -- "$@" &

child=$!

# Wait for setsid to establish its process group.
pgid=""

for attempt in {1..50}; do
    current="$(ps -o pgid= -p "$child" 2>/dev/null | tr -d ' ' || true)"

    if [[ "$current" == "$child" ]]; then
        pgid="$current"
        break
    fi

    # Abort if the child has already exited.
    if ! kill -0 "$child" 2>/dev/null; then
        break
    fi

    sleep 0.02
done

if [[ ! "$pgid" =~ ^[0-9]+$ ]] ||
   [[ "$pgid" == "$host_pgid" ]]; then
    echo "ERROR: Could not verify isolated process group." >&2
    kill "$child" 2>/dev/null || true
    wait "$child" 2>/dev/null || true
    exit 1
fi

cleanup() {
    trap - EXIT INT TERM HUP

    # Terminate the complete isolated group, including
    # D-Bus-activated services that outlived nested KWin.
    kill -TERM -- "-$pgid" 2>/dev/null || true
    sleep 1

    # Terminate any remaining members of that group.
    kill -KILL -- "-$pgid" 2>/dev/null || true

    wait "$child" 2>/dev/null || true
}

trap cleanup EXIT
trap 'exit 130' INT
trap 'exit 143' TERM
trap 'exit 129' HUP

if wait "$child"; then
    exit 0
else
    exit $?
fi

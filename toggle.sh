#!/usr/bin/env bash
# Toggle Geometry at runtime through KWin's D-Bus interface.
set -euo pipefail

ID="kwin_effect_crt"
Q=""

for q in qdbus6 qdbus qdbus-qt6; do
    if command -v "$q" >/dev/null 2>&1; then
        Q="$q"
        break
    fi
done

if [[ -z "$Q" ]]; then
    echo "Error: qdbus not found." >&2
    exit 1
fi

if ! state=$("$Q" org.kde.KWin /Effects isEffectLoaded "$ID" 2>/dev/null); then
    echo "Error: Could not query KWin's effect state." >&2
    exit 1
fi

case "$state" in
    true)
        "$Q" org.kde.KWin /Effects unloadEffect "$ID" >/dev/null
        echo "Geometry: OFF (current session)"
        ;;
    false)
        "$Q" org.kde.KWin /Effects loadEffect "$ID" >/dev/null
        echo "Geometry: ON (current session)"
        ;;
    *)
        echo "Error: Unexpected KWin response: $state" >&2
        exit 1
        ;;
esac

echo "This does not change the persistent enabled setting."

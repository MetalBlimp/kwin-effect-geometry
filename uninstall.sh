#!/usr/bin/env bash
# Remove a manually installed Geometry effect.
set -euo pipefail

ID="kwin_effect_crt"

FILES=(
    /usr/lib64/qt6/plugins/kwin/effects/plugins/kwin_effect_crt.so
    /usr/lib64/qt6/plugins/kwin/effects/configs/kwin_effect_crt_config.so
)

if ! command -v rpm >/dev/null 2>&1; then
    echo "Error: rpm is unavailable; cannot verify package ownership." >&2
    exit 1
fi

if ! command -v kwriteconfig6 >/dev/null 2>&1; then
    echo "Error: kwriteconfig6 is unavailable." >&2
    exit 1
fi

# Check every existing file before changing anything.
for file in "${FILES[@]}"; do
    [[ -e "$file" ]] || continue

    if rpm -qf --quiet "$file"; then
        echo "Error: Refusing to remove package-managed file:" >&2
        echo "  $file" >&2
        exit 1
    fi
done

# Disable the persistent setting while preserving other user configuration.
kwriteconfig6 --file kwinrc --group Plugins \
    --key "${ID}Enabled" false

# Unload the effect if KWin is available.
for q in qdbus6 qdbus qdbus-qt6; do
    if command -v "$q" >/dev/null 2>&1; then
        if "$q" org.kde.KWin /Effects isEffectLoaded "$ID" \
            2>/dev/null | grep -qx true; then
            "$q" org.kde.KWin /Effects unloadEffect "$ID" \
                >/dev/null 2>&1 || true
        fi
        break
    fi
done

sudo rm -f -- "${FILES[@]}"

echo "Geometry plugin files removed."
echo "Geometry disabled in the persistent KWin configuration."
echo "Log out and back in to fully unload any previously loaded plugin."

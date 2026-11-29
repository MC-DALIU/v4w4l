#!/bin/sh
# Remove the files a `cmake --install` from this build tree created.
#
# Usage:  sudo sh packaging/uninstall.sh [path/to/install_manifest.txt]
#         DRY_RUN=1 sh packaging/uninstall.sh    # only print the file list
#
# User data is left alone: ~/.config/v4w (state + IRs), presets, and the
# systemd user symlink are not touched here.
set -eu

manifest="${1:-$(dirname "$0")/../build/install_manifest.txt}"
if [ ! -f "$manifest" ]; then
    echo "install manifest not found: $manifest" >&2
    echo "pass the manifest path explicitly, e.g. build/install_manifest.txt" >&2
    exit 1
fi

echo "Files recorded in $manifest:"
sed 's/^/  /' "$manifest"

if [ "${DRY_RUN:-0}" = "1" ]; then
    echo "(dry run: nothing removed)"
    exit 0
fi

removed=0
skipped=0
while IFS= read -r file || [ -n "$file" ]; do
    [ -n "$file" ] || continue
    case "$file" in
        /usr/*) ;;
        *) echo "  skip (outside /usr): $file" >&2; skipped=$((skipped + 1)); continue ;;
    esac
    if [ -f "$file" ]; then
        rm -f "$file"
        removed=$((removed + 1))
    fi
done < "$manifest"

# Drop the directories that only this install populated.
rmdir /usr/share/doc/v4w4l/schema 2>/dev/null || true
rmdir /usr/share/doc/v4w4l 2>/dev/null || true

echo "removed $removed file(s), skipped $skipped"
echo "note: user data in ~/.config/v4w and any presets are untouched."
echo "      stop the service first if it is running:"
echo "      systemctl --user disable --now v4w.service"

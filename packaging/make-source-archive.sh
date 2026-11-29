#!/bin/sh
# Produce a clean source archive from the current git tree (local releases).
# Only tracked files are included, so _vendor/, research/, data/ and build
# directories can never leak into a package.
# The Flatpak manifest pulls the same content from the GitHub tag archive.
set -eu
version="${1:-1.0.0-rc2}"
root=$(git rev-parse --show-toplevel)
cd "$root"
mkdir -p dist
git archive --prefix="v4w4l-$version/" --format=tar.gz -o "dist/v4w4l-$version.tar.gz" HEAD
sha256sum "dist/v4w4l-$version.tar.gz"

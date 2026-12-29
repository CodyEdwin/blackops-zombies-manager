#!/usr/bin/env bash
# package-release.sh - build deterministic release archives and checksums.
#
# Outputs under dist/:
#   blackops-zombies-manager-<ver>-linux-x86_64.tar.gz  (binaries + installer + docs)
#   blackops-zombies-manager-<ver>-source.tar.gz        (git archive of HEAD)
#   SHA256SUMS
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$SCRIPT_DIR/.." && pwd)"
cd "$ROOT"

VERSION="$(sed -n 's/^#define ZM_VERSION "\(.*\)"/\1/p' src/common/zm_actions.h | head -n1)"
if [[ -z "$VERSION" ]]; then
    echo "error: could not read ZM_VERSION" >&2
    exit 1
fi
NAME="blackops-zombies-manager-$VERSION"
DIST="$ROOT/dist"
STAGE="$DIST/$NAME"
TOPDIR="$DIST/${NAME}-top"

echo ">> Building $NAME"
make all
make test

rm -rf "$STAGE" "$TOPDIR"
mkdir -p "$STAGE/bin" "$TOPDIR"

# Binary payload (stripped copies keep the archive small).
cp build/bin/zombies-manager "$STAGE/bin/zombies-manager"
cp build/bin/injector.exe "$STAGE/bin/injector.exe"
cp build/bin/zombies_modmenu.dll "$STAGE/bin/zombies_modmenu.dll"
cp build/bin/blackops-zombies-manager.svg "$STAGE/bin/blackops-zombies-manager.svg"
cp build/bin/zmtool "$STAGE/bin/zmtool"
strip --strip-unneeded "$STAGE/bin/zombies-manager" "$STAGE/bin/zmtool" 2>/dev/null || true
if command -v i686-w64-mingw32-strip >/dev/null 2>&1; then
    i686-w64-mingw32-strip --strip-all "$STAGE/bin/injector.exe" 2>/dev/null || true
    i686-w64-mingw32-strip --strip-all "$STAGE/bin/zombies_modmenu.dll" 2>/dev/null || true
fi

cp scripts/install.sh scripts/uninstall.sh "$STAGE/"
mkdir -p "$STAGE/scripts"
cp scripts/blackops-zombies "$STAGE/scripts/blackops-zombies"
chmod +x "$STAGE/install.sh" "$STAGE/uninstall.sh" "$STAGE/scripts/blackops-zombies"
cp README.md CHANGELOG.md LICENSE THIRD_PARTY_NOTICES.md "$STAGE/"
cp -r assets "$STAGE/assets"
cp -r modes "$STAGE/modes"
mkdir -p "$STAGE/docs"
cp docs/*.md "$STAGE/docs/"
if [[ -d docs/images ]]; then
    cp -r docs/images "$STAGE/docs/images"
fi
# Keep the release archive clean of build-only artifacts under assets (the
# stylesheet is embedded into the manager binary at build time).
rm -f "$STAGE/assets/style.css" 2>/dev/null || true

# Source archive from the committed tree (falls back to tar if no git history).
if git rev-parse --verify HEAD >/dev/null 2>&1; then
    git archive --format=tar.gz --prefix="$NAME/" -o "$DIST/${NAME}-source.tar.gz" HEAD
else
    tar --exclude='./build' --exclude='./dist' --exclude='./.git' \
        --transform "s|^\./|$NAME/|" -czf "$DIST/${NAME}-source.tar.gz" .
fi

BIN_TAR="$DIST/${NAME}-linux-x86_64.tar.gz"
tar -C "$DIST" -czf "$BIN_TAR" "$NAME"

(
    cd "$DIST"
    sha256sum "${NAME}-linux-x86_64.tar.gz" "${NAME}-source.tar.gz" > SHA256SUMS
)

# Remove staging copies so dist/ only contains the user-facing archives.
rm -rf "$STAGE" "$TOPDIR"

echo ">> Release artifacts:"
ls -lh "$DIST"/${NAME}*.tar.gz "$DIST/SHA256SUMS"
cat "$DIST/SHA256SUMS"

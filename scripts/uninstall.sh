#!/usr/bin/env bash
# uninstall.sh - remove per-user installed Black Ops Zombies Manager files.
# Configuration (~/.config) and logs/state (~/.local/state) are preserved.
set -euo pipefail

PREFIX="${PREFIX:-$HOME/.local}"
BIN_DIR="$PREFIX/bin"
SHARE_DIR="$PREFIX/share/blackops-zombies-manager"
DOC_DIR="$PREFIX/share/doc/blackops-zombies-manager"
APP_FILE="$PREFIX/share/applications/blackops-zombies-manager.desktop"
ICON_FILE="$PREFIX/share/icons/hicolor/scalable/apps/blackops-zombies-manager.svg"

rm -f "$BIN_DIR/zombies-manager" \
      "$APP_FILE" \
      "$ICON_FILE" \
      "$HOME/Desktop/Black Ops Zombies Manager.desktop"
rm -rf "$SHARE_DIR" "$DOC_DIR"

echo "Removed installed Black Ops Zombies Manager files under $PREFIX."
echo "Preserved config: ${XDG_CONFIG_HOME:-$HOME/.config}/blackops-zombies-manager"
echo "Preserved logs:   ${XDG_STATE_HOME:-$HOME/.local/state}/blackops-zombies-manager"

#!/usr/bin/env bash
# install.sh - install Black Ops Zombies Manager for the current user.
#
# Works both from a source checkout (binaries in build/bin) and from a packaged
# release archive (binaries in ./bin next to this script).
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
if [[ -f "$SCRIPT_DIR/README.md" ]]; then
    ROOT="$SCRIPT_DIR"            # packaged release layout
else
    ROOT="$(cd "$SCRIPT_DIR/.." && pwd)"  # repository layout
fi

if [[ -d "$ROOT/bin" && -x "$ROOT/bin/zombies-manager" ]]; then
    SRC_BIN="$ROOT/bin"
elif [[ -x "$ROOT/build/bin/zombies-manager" ]]; then
    SRC_BIN="$ROOT/build/bin"
else
    echo ">> Building release binaries with make all..."
    make -C "$ROOT" all
    SRC_BIN="$ROOT/build/bin"
fi

for f in zombies-manager injector.exe zombies_modmenu.dll blackops-zombies-manager.svg zmtool; do
    if [[ ! -f "$SRC_BIN/$f" ]]; then
        echo "error: missing build artifact: $SRC_BIN/$f" >&2
        exit 1
    fi
done

PREFIX="${PREFIX:-$HOME/.local}"
BIN_DIR="$PREFIX/bin"
SHARE_DIR="$PREFIX/share/blackops-zombies-manager"
APP_DIR="$PREFIX/share/applications"
ICON_DIR="$PREFIX/share/icons/hicolor/scalable/apps"
DOC_DIR="$PREFIX/share/doc/blackops-zombies-manager"

echo ">> Installing Black Ops Zombies Manager to $PREFIX"
install -d "$BIN_DIR" "$SHARE_DIR/docs" "$APP_DIR" "$ICON_DIR" "$DOC_DIR"

install -m 0755 "$SRC_BIN/zombies-manager" "$BIN_DIR/zombies-manager"
install -m 0755 "$SRC_BIN/zmtool" "$BIN_DIR/zmtool"
install -m 0644 "$SRC_BIN/injector.exe" "$SHARE_DIR/injector.exe"
install -m 0644 "$SRC_BIN/zombies_modmenu.dll" "$SHARE_DIR/zombies_modmenu.dll"
install -m 0644 "$SRC_BIN/blackops-zombies-manager.svg" "$SHARE_DIR/blackops-zombies-manager.svg"
install -m 0644 "$SRC_BIN/blackops-zombies-manager.svg" "$ICON_DIR/blackops-zombies-manager.svg"

for doc in README.md CHANGELOG.md LICENSE THIRD_PARTY_NOTICES.md; do
    if [[ -f "$ROOT/$doc" ]]; then
        install -m 0644 "$ROOT/$doc" "$DOC_DIR/$doc"
    fi
done
if [[ -d "$ROOT/docs" ]]; then
    install -m 0644 "$ROOT"/docs/*.md "$SHARE_DIR/docs/" 2>/dev/null || true
    install -m 0644 "$ROOT"/docs/*.md "$DOC_DIR/" 2>/dev/null || true
fi

# Desktop entry (expand @EXEC@ to the absolute installed launcher path).
DESKTOP_OUT="$APP_DIR/blackops-zombies-manager.desktop"
sed "s|@EXEC@|$BIN_DIR/zombies-manager|g" \
    "$ROOT/assets/blackops-zombies-manager.desktop.in" > "$DESKTOP_OUT"
chmod 0644 "$DESKTOP_OUT"

# Example user game modes (e.g. DayZ Survival) -> config modes dir, never
# overwriting an existing mode with the same id.
MODES_DIR="${XDG_CONFIG_HOME:-$HOME/.config}/blackops-zombies-manager/modes"
if [[ -d "$ROOT/modes" ]]; then
    for d in "$ROOT"/modes/*/; do
        [[ -f "$d/mode.ini" ]] || continue
        id="$(basename "$d")"
        mkdir -p "$MODES_DIR/$id"
        if [[ ! -f "$MODES_DIR/$id/mode.ini" ]]; then
            install -m 0644 "$d/mode.ini" "$MODES_DIR/$id/mode.ini"
        fi
    done
fi

# Game starter: minimal launch + inject; the map menu lives in the mod itself.
install -m 0755 "$ROOT/scripts/blackops-zombies" "$BIN_DIR/blackops-zombies"
STARTER_OUT="$APP_DIR/blackops-zombies.desktop"
sed "s|@EXEC@|$BIN_DIR/blackops-zombies|g" \
    "$ROOT/assets/blackops-zombies.desktop.in" > "$STARTER_OUT"
chmod 0644 "$STARTER_OUT"

# Also place launcher shortcuts on the desktop when one exists.
if [[ -d "$HOME/Desktop" ]]; then
    install -m 0755 "$DESKTOP_OUT" "$HOME/Desktop/Black Ops Zombies Manager.desktop"
    install -m 0755 "$STARTER_OUT" "$HOME/Desktop/Black Ops Zombies.desktop"
fi

if command -v update-desktop-database >/dev/null 2>&1; then
    update-desktop-database "$APP_DIR" >/dev/null 2>&1 || true
fi
if command -v gtk-update-icon-cache >/dev/null 2>&1; then
    gtk-update-icon-cache -q -t -f "$PREFIX/share/icons/hicolor" >/dev/null 2>&1 || true
fi

cat <<EOF
Installed:
  starter  : $BIN_DIR/blackops-zombies  (launch the game; the BLACK OPS ZOMBIES lobby is in-game)
  manager  : $BIN_DIR/zombies-manager
  zmtool   : $BIN_DIR/zmtool  (unofficial modding CLI: modes, validation, ff-info)
  helpers  : $SHARE_DIR/injector.exe, zombies_modmenu.dll
  modes    : $MODES_DIR  (user game modes; example: $MODES_DIR/dayz-survival)
  desktop  : $STARTER_OUT, $DESKTOP_OUT
  docs     : $DOC_DIR

Run 'blackops-zombies' (or launch "Black Ops Zombies" from the menu) to start
the game straight into the in-game BLACK OPS ZOMBIES lobby, or use
'zombies-manager' for the GTK launcher.
Config and logs stay in ~/.config/blackops-zombies-manager and
~/.local/state/blackops-zombies-manager.
EOF

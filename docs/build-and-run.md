# Build, Run and Install

## Requirements

- Arch Linux (or any distribution with GTK 3 development packages and GLib).
- `gcc`, `make`, `pkg-config`.
- `mingw-w64-gcc` (32-bit `i686-w64-mingw32-g++`, `i686-w64-mingw32-gcc` and
  `i686-w64-mingw32-windres`, used to compile the embedded font resources).
- The game installed in a Wine prefix. Base Kino/Five/Dead Ops work with the
  original 2010 files; the Zombies **DLC maps require the Collection Edition
  data set** (`zone/` DLC zones + `main/iw_*.iwd` archives + matching
  `BlackOps.exe`). `docs/offset-research.md` lists the verified addresses for
  that build.
- X11 desktop for the GTK manager (XFCE is the tested environment).
- Font: `ttf-jetbrains-mono-nerd` is recommended for the GTK manager; the
  in-game lobby ships its own embedded Alegreya Sans (SIL OFL) so it renders
  identically without any host font installed.
- Recommended audio codecs for Wine cutscene/music: `gst-libav`,
  `gst-plugins-ugly`, `gst-plugins-bad`.

Install the cross compiler and recommended extras on Arch:

```bash
sudo pacman -S --needed mingw-w64-gcc ttf-jetbrains-mono-nerd \
    gst-libav gst-plugins-ugly gst-plugins-bad
```

On Debian/Ubuntu the equivalent cross packages are
`gcc-mingw-w64-i686 g++-mingw-w64-i686`.

## Build

```bash
make all
```

Outputs:

```
build/bin/zombies-manager       native Linux GTK 3 launcher
build/bin/injector.exe          32-bit Windows injector helper
build/bin/zombies_modmenu.dll   32-bit Windows Dear ImGui overlay
```

Individual targets: `make manager`, `make injector`, `make modmenu`, `make
test`, `make clean`.

The build is warning-clean (`-Wall -Wextra -Wpedantic` for C; additional
C++ warnings for the DLL) and uses only the standard toolchain plus vendored
Dear ImGui in `third_party/imgui`.

## Run

```bash
./build/bin/zombies-manager
```

The manager defaults to:

- Game: `~/.wine/drive_c/Program Files (x86)/Activision/Call of Duty - Black Ops`
- Prefix: `~/.wine`
- Config: `~/.config/blackops-zombies-manager/config.ini`

Pick a map card and click **Play**. The manager launches the game, removes
any stale safe-mode marker, applies Wine graphics/audio compatibility fixes
and starts the injector in the background. For a direct map launch the overlay
dismisses the intro screen and submits `map <id>` through the engine command
buffer once the frontend is up; the selected map then loads automatically.
Once the game reaches its render loop, open the lobby with the **ADS + knife**
gesture: hold **LT** and press **R3** on an Xbox controller, or hold **right
mouse** and press **V** on keyboard/mouse. The fallback hotkey is **+**.
The game pauses while the lobby is open; use the D-pad / A / B / LB-RB (or
arrows / Enter / Esc / mouse) to navigate the classic modded-lobby list.

The manager automatically applies these Wine compatibility fixes on launch:

- `r_dof_enable=0`, `r_blur_allowed=0`, `r_motionblur_enable=0` in
  `players/config.cfg` — prevents the whole screen blurring when aiming down
  sights under wined3d.
- `WINEDLLOVERRIDES` entries making XACT/XAudio2/X3DAudio/XAPOFX load the
  native Microsoft DLLs installed by the game's DirectX redistributable —
  fixes missing gun/footstep sound effects under Wine.

### CLI modes

```bash
./build/bin/zombies-manager --version
./build/bin/zombies-manager --list-maps
./build/bin/zombies-manager --print-command zombie_theater
./build/bin/zombies-manager --print-command --map zombie_pentagon --no-overlay
./build/bin/zombies-manager --no-gui --map zombie_theater
```

`--list-maps` prints one map per line
(`id|title|pack|installed|missing|dlc`). `--print-command` prints a
shell-quoted preview of the exact Wine command including environment exports
and (for map launches) the `ZOMBIES_MANAGER_START_MAP` variable. `--no-gui
--map <id>` launches directly without starting the GTK interface.

## Manual launch without the manager

The simplest manual route is still to use the manager. To launch by hand
(e.g. for debugging), start the game and inject the overlay in a second
terminal:

```bash
cd "$HOME/.wine/drive_c/Program Files (x86)/Activision/Call of Duty - Black Ops"
WINEPREFIX="$HOME/.wine" \
ZOMBIES_MANAGER_CONFIG='Z:\home\reich\.config\blackops-zombies-manager\config.ini' \
ZOMBIES_MANAGER_LOG='Z:\home\reich\.local\state\blackops-zombies-manager\logs\modmenu.log' \
ZOMBIES_MANAGER_START_MAP=zombie_theater ZOMBIES_MANAGER_FORCE_CONSOLE=1 \
wine BlackOps.exe +set monkeytoy 0
```

Then from another terminal (same prefix, before the game creates D3D9 — in
practice launch the injector immediately):

```bash
WINEPREFIX="$HOME/.wine" wine ./build/bin/injector.exe --wait 60 \
  --process BlackOps.exe --dll "$PWD/build/bin/zombies_modmenu.dll"
```

Prefer `./build/bin/zombies-manager --no-gui --map zombie_theater` or the GUI:
the manager applies the crash-marker removal, config tweaks and audio DLL
overrides automatically.

## Install per user

```bash
./scripts/install.sh
```

Installs:

- `~/.local/bin/zombies-manager`
- `~/.local/share/blackops-zombies-manager/injector.exe`
- `~/.local/share/blackops-zombies-manager/zombies_modmenu.dll`
- `~/.local/share/applications/blackops-zombies-manager.desktop`
- icons under `~/.local/share/icons/hicolor/scalable/apps/`
- documentation under `~/.local/share/doc/blackops-zombies-manager/`

Remove with `./scripts/uninstall.sh`.

## Troubleshooting

- **Menu does not appear**: check
  `~/.local/state/blackops-zombies-manager/logs/modmenu.log` and
  `logs/manager.log`. Ensure injection happened after the game window existed;
  the injector waits for `BlackOps.exe`, then the overlay waits for the game
  window.
- **Injector fails with access denied**: Wine cross-process permissions are
  per-prefix; ensure both commands use the same `WINEPREFIX` and user.
- **Game exits after "Run In Safe Mode?"**: the SKIDROW offline files must be
  present (`BlackOps.exe`, `Steamclient.dll`, `steam_appid.txt`, see the
  installation notes in the original game setup).
- **No console cheats**: enable **Developer console** in launcher options; the
  manager sets `monkeytoy=0` in `players/config.cfg` and passes the option to
  the game. If the console still refuses, check that the game config is not
  read-only.
- **Screen goes blurry when aiming down sights:** Wine/wined3d renders the
  game's depth-of-field blur incorrectly. The manager automatically sets
  `r_dof_enable "0"` and `r_blur_allowed "0"` in `players/config.cfg`; if you
  launched the game manually, edit those lines yourself or launch via the
  manager once.
- **Gun/footstep sounds are missing:** Wine's builtin XACT engine is missing
  sound-effect playback. The manager sets `WINEDLLOVERRIDES` so the native
  Microsoft XACT/XAudio2 DLLs installed by the game's DirectX redistributable
  are used. For manual launches, set e.g.
  `WINEDLLOVERRIDES="xactengine2_7=n,b;xactengine3_7=n,b;xaudio2_7=n,b;x3daudio1_7=n,b;xapofx1_5=n,b"`.
  Install `gst-libav gst-plugins-ugly gst-plugins-bad` to silence GStreamer
  WMA warnings for cutscenes/music.
- **Game still shows "Run In Safe Mode?"**: the marker file
  `drive_c/users/<user>/AppData/Local/Activision/CoD/__BlackOps` was left by an
  unclean exit. The manager deletes it before each launch; a manual launch can
  remove it too.
- **Game resolution changes**: Black Ops switches X11 modes on launch and
  restores on exit; if it does not (e.g. after killing the process), run
  `xrandr --output <output> --mode 1600x900` or restart the session.
- **Injected menu does not appear on a manually launched game**: the overlay
  hooks `Direct3DCreate9` via the game's IAT, so the injector must attach
  before the game creates its D3D9 device. Always launch via the manager (its
  injector starts immediately), and use the in-game **Inject into running
  game** button only as a best-effort for late attachment.

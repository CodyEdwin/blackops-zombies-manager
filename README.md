# Black Ops Zombies Manager

A native Linux **Zombies Manager** and in-game **modded-lobby style overlay** for
*Call of Duty: Black Ops* (2010) Zombies running under Wine.

The project is split into two cooperating programs:

| Component | Platform | Language | Purpose |
|-----------|----------|----------|---------|
| `zombies-manager` | Linux / GTK 3 | C | Launch the game, choose Zombies maps, configure options and hotkeys, inject the overlay, view logs. |
| `zombies_modmenu.dll` + `injector.exe` | 32-bit Windows PE (runs under Wine) | C++ / C | Render a Dear ImGui mod menu inside the game, dispatch cheats and hotkeys, and manage per-game state. |

Everything is designed for **solo / offline play** with the local Wine
installation. It does not connect to Steam, emulate online lobbies, or bypass
anti-cheat.

## Features

- **Launcher**
  - Detects the installed base Zombies maps and any DLC `.ff` files.
  - One-click launch into Kino der Toten, Five, Dead Ops Arcade, the main menu,
    or any detected DLC map. Direct launches are driven by the overlay through
    the engine console once the frontend is ready.
  - Saves launch preferences, Wine prefix, game path and overlay settings.
  - Starts the injector helper automatically and shows live launch state.
  - Applies Wine compatibility fixes automatically: disables broken ADS
    depth-of-field/motion blur and forces native XACT/XAudio2 sound DLLs so gun
    and footstep effects play.
  - CLI modes (`--list-maps`, `--print-command`, `--no-gui`) for scripting and
    verification.
- **In-game mod menu** (classic EnCoReV8-style modded lobby)
  - Right-side translucent panel with red header and selection bars, opened by
    the **ADS + knife gesture**: controller hold **LT + R3**, or keyboard/mouse
    hold **right mouse + V**. Also toggles with a configurable hotkey
    (default `+`).
  - Game **pauses while the lobby is open** and resumes when it closes.
  - Controller navigation: **D-pad** navigate, **A** select, **B** back/close,
    **LB/RB** change category. Keyboard arrows/Enter/Esc and mouse also work.
  - Submenus: Player, Weapons, Zombies, Round, Perks, Teleport, Hotkeys,
    Settings. Weapons menu lists every base weapon **and its Pack-a-Punch
    upgraded variant** as selectable entries.
  - Console-command actions via pattern-resolved `Cbuf_AddText` (god, noclip,
    give weapon / Pack-a-Punch, max ammo, notarget, fast_restart, quick console)
    and verified-profile memory actions with honest `Unavailable` status when
    a build offset is not yet verified.
  - Configurable hotkeys with click-to-capture, conflict indicators,
    filtering and immediate INI persistence.
  - JetBrains Mono Nerd Font UI; Red Dot (classic lobby) default theme.
- **Documentation**
  - Original external process-memory reader plan and tasks.
  - Architecture, build/run/install, hotkey and cheat references.
  - Offset research notes and changelog.

## Screenshots

| Manager (Play page) | Manager (Settings) |
|---|---|
| ![Manager Play page](docs/images/manager-play.png) | ![Manager Settings](docs/images/manager-settings.png) |

| In-game mod menu (Kino der Toten) | Console cheat verified (`god`) |
|---|---|
| ![Overlay](docs/images/overlay-menu.png) | ![God mode](docs/images/godmode-on.png) |

## Quick start

Requirements: Linux with GTK 3 development headers, `pkg-config`, `xxd`,
`mingw-w64-gcc`, Wine, the game installed in a Wine prefix, and ideally
`ttf-jetbrains-mono-nerd` plus the GStreamer codec packages
(`gst-libav gst-plugins-ugly gst-plugins-bad`).

```bash
make all          # builds manager, injector and mod menu DLL
make test         # runs the C unit tests
./scripts/run-tests.sh  # build + unit tests + headless CLI smoke checks
./build/bin/zombies-manager
```

Install per-user and create a desktop entry:

```bash
./scripts/install.sh
```

The default Wine prefix is `~/.wine` and the default game directory is:

```
~/.wine/drive_c/Program Files (x86)/Activision/Call of Duty - Black Ops
```

Both can be changed in the launcher's **Settings** tab or via CLI flags.

## Repository layout

```
src/manager/     GTK 3 launcher (C) split into small single-purpose modules
src/injector/    32-bit Windows injection helper (C)
src/modmenu/     32-bit Windows overlay / cheat DLL (C++ + Dear ImGui)
third_party/     Vendored Dear ImGui (MIT)
assets/          Desktop entry, icon and stylesheet
docs/            Architecture, original reader plan, cheats, offsets, build guide
scripts/         install / test / package helpers (shell only)
tests/           C unit tests for manager and mod-menu pure modules
```

## Status

See [CHANGELOG.md](CHANGELOG.md) for the current version and
[docs/cheats-and-hotkeys.md](docs/cheats-and-hotkeys.md) for the supported
actions.

## License

Project code is MIT licensed (see [LICENSE](LICENSE)). Dear ImGui is vendored
under its own MIT license; see [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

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
- **In-game mod menu** (EnCoReV8-style modded lobby)
  - Style matched to the reference capture: **397px-wide** translucent
    near-black panel anchored **230px from the right edge** at 900p and running
    from **65px below the top to the bottom of the screen**, a flat square
    **#AD0405 red header bar** (95px) with a centered bold white title, and
    **37px centered rows** in dim grey text that switch to white on a
    translucent red selection bar (`#AD0405` at 62% alpha) when active.
  - Bundled **Alegreya Sans** (SIL OFL, Regular + Bold) is compiled into the
    DLL as Win32 resources, so the humanist rounded typography matches the
    reference without depending on host fonts.
  - Opened/closed by the **ADS + knife gesture**: controller hold **LT + R3**,
    or keyboard/mouse hold **right mouse + V**. Also toggles with a
    configurable hotkey (default `+`).
  - Game **pauses while the lobby is open** and resumes when it closes.
    A visible software cursor is drawn in menus; **Esc** opens/closes the mod
    menu in a live match (stock pause menu suppressed); the stock frontend
    frame is cleared while the lobby is up.
  - Controller navigation: **D-pad** navigate, **A** select, **B** back/close,
    **LB/RB** change category. Keyboard Up/Down/Enter/Esc and the mouse also
    work; hover selection waits for real pointer movement so the centred Wine
    cursor never steals the selection on open.
  - Submenus use the same red header bar and centered clickable rows: Player
    Modifications, Weapons Menu, Zombie Modifications, Round Modifications,
    Perk Modifications, Teleport Menu, **Aimbot Modifications**, **ESP /
    Visuals**, Hotkeys, Settings, plus a Back row. The Weapons menu opens
    with **Refill Ammo Now** (`give ammo`, refills clip + reserve) and
    **Unlimited Ammo** at the top, followed by every base weapon with its
    Pack-a-Punch `(Upgraded)` variant (clicking a row gives it immediately).
  - **Magazine Size** setting (20–999): with Unlimited Ammo enabled the
    engine ammo clamp is hooked (`0x00697A0E`) so each shot leaves the clip
    at the chosen count; turning it off restores normal ammo.
  - **Aimbot**: targets the zombie head centre at **68% of the bounding-box
    height** (face region, 46% for chest) instead of the padded box top,
    with **Target Priority** (crosshair / nearest / lowest health), **lead
    prediction** (velocity tracking, 0–250 ms), **humanisation jitter**
    (0–5°) and smooth camera steering through a verified view-angle hook.
    Default mode only engages while aiming down sights (LT / right mouse);
    can be switched to Always On, with FOV/max-distance/smoothing sliders.
    **Triggerbot** with delay (0–300 ms), chance (1–100%) and burst
    settings (**burst shots** 1–10, **burst gap** 40–500 ms) fires short
    `+attack`/`-attack` taps when the crosshair rests on a zombie (verified
    live: burst=1 vs burst=3 gap 400 ms changed the fire rate 24 → 12 taps
    per 5 s).
  - **ESP / Visuals**: red target boxes with names (`Zombie` / `Crawler`),
    health text + bars, distance, optional snaplines, a top-right **radar**
    of nearby zombies, a custom crosshair, the aimbot FOV circle, and
    **Fullbright** / **Disable Fog** console toggles. Can stay on while
    playing with the lobby closed.
  - **Player tunables** (each with its own toggle/slider): speed multiplier
    1–3x (`g_speed`), **Infinite Sprint**, **No Fall Damage**, **No Recoil**,
    **No Weapon Sway**, **Melee range multiplier** 1–5x, **Melee width
    multiplier** 1–5x (`player_meleeWidth`), **Super Jump** toggle +
    1–4x jump-strength slider, and sprint / strafe / backpedal speed-scale
    sliders (dvar-backed, values verified live) — written live. **Teleport To
    Nearest Zombie** and **Group Zombies Around Me** join the teleport slots;
    console `god` / `noclip` remain.
  - **Camera tab**: **Field of view** slider 55–120° (`cg_fov`, default 65)
    and **Third Person Camera** toggle + distance slider 60–300
    (`cg_thirdPerson` / `cg_thirdPersonRange`, default 120) — both verified
    live and restored to engine defaults when reset.
  - **Weapons tab**: **Shoot Through Walls** toggle (`[weapons]
    shoot_through_walls`). The engine's penetration dvars alone are not
    enough (bullets still stop at walls), so the mod hooks both engine
    bullet-trace entry points (`0x7D3CD0` / `0x7D42F0`) to count every
    bullet/pellet fired and counts real player→zombie `G_Damage` hits. A
    shot that was fired with the crosshair on a zombie (same angular test as
    the triggerbot) and produced no real hit within 120 ms was stopped by
    world geometry, so the mod applies the bullet's damage (100 per shot)
    directly to that zombie through `G_Damage`. Real hits are never doubled;
    works for manual fire and triggerbot fire with any weapon. Verified
    live: 19+ blocked shots applied damage, zombie HP 150 → 50 after one
    ghost hit, kills and points counted normally. The penetration dvars are
    also raised to their registered max (5) while the toggle is on.
  - **In-game guide panel** (top-left, configurable `[guide]` section):
    title, multi-line instructions, optional live `STATUS` line and optional
    auto-snapshot interval. Hidden while the mod lobby is open.
  - **One-key diagnostics snapshot** on `-` (screenshot hotkey): writes a
    backbuffer BMP plus a same-frame `_state.txt` (config, live dvar
    read-backs, aimbot status, input state, world/camera snapshot, per-zombie
    HP/distance/position/screen box, and a ~3 s per-frame trace) to
    `~/.local/state/blackops-zombies-manager/screenshots/`.
  - **Experimental Chams** (ESP tab, disabled by default): `[chams]`
    `chams_enabled`, `chams_color`, `chams_through_walls` with a D3D9
    `DrawIndexedPrimitive` hook. Detection is still unreliable (can colour
    world props such as carpet strips and railings) and it is shipped off by
    default; see `docs/offset-research.md` for details and next steps.
  - **In-game BLACK OPS ZOMBIES lobby** (v0.7.0): launched without a map
    (`blackops-zombies` starter), the mod replaces the stock frontend with
    its own full-screen Zombies menu — 11 maps, mode selector, PLAY /
    CHEAT MENU / QUIT, keyboard + mouse. It returns automatically when the
    game goes back to the frontend.
  - **Game modes** (v0.7.0): `mode.ini` files in
    `~/.config/blackops-zombies-manager/modes/<id>/` add modes to the lobby
    selector (rules: damage/health multipliers, hunger, kill heal, weapon
    rewards). Built-ins: Standard Survival, One Shot, Gun Game. Shipped
    example: **DayZ Survival** (2.5x zombie health, hunger, scavenged random
    weapons per kill).
  - **`zmtool` modding CLI** (v0.7.0): scaffold/validate/install modes;
    FastFile `.ff` inspection, unpack and pack (`ff-info`, `ff-unpack`,
    `ff-pack`). See `docs/modding.md` for the suite and roadmap.
  - Full feature catalogue with status per item: `docs/feature-plan.md`.
  - **DLC maps**: the installation now carries the full Collection Edition
    data (all zones + IWAD archives), so Ascension, Call of the Dead,
    Shangri-La, Moon and the Rezurrection maps are detected and playable.
  - **Verified memory cheats (Collection Edition)**: Points (read/add/set,
    HUD live), Teleport (save/teleport 3 slots + manual X/Y/Z), Unlimited
    Ammo + Magazine Size, Refill Ammo, **Kill All Zombies** (lethal engine
    `G_Damage`, so deaths, points and round advance run normally), Weaken
    Zombies (1 HP), Freeze Zombies (position pinned each frame), and
    **Perks** (all eight BO1 perks written into the engine's client perk
    bits; Juggernog sets max health 160, Deadshot sets its client flag, a
    compact in-game badge row shows active perks, and Remove All Perks clears
    them). **Zombie health multiplier** (1–10x) and **Zombie damage
    multiplier** (1–100x, weapon hits on zombies via a G_Damage hook) are
    applied live from the Zombies tab, together with **Power-Up Actions**
    (Nuke: Kill All + 400 points, Max Ammo: `give ammo`, Insta-Kill: 30 s of
    100x damage). **Next Round** (Round tab + F8) finishes the current round
    and keeps clearing same-round late spawns until the next round's zombies
    appear. Directly setting an arbitrary round number, power-up entity
    spawning and stop-spawning remain unimplemented and are described as such
    in the menu (no guessed writes).
  - **Modular code**: engine dvars (speed, sprint, fall damage, melee
    range/width, recoil, sway, camera FOV / third person, fog) live in their
    own `DvarTunables` module with a lazy name-based resolver that runs on a
    worker thread (never blocks the render thread or startup); super jump
    lives in `JumpBoost`; memory cheats/hooks, ESP, aimbot, triggerbot,
    config and UI are separate modules.
  - Console-command actions via pattern-resolved `Cbuf_AddText` (god, noclip,
    give weapon / Pack-a-Punch, refill ammo, notarget, fast_restart, quick
    console).
  - Configurable hotkeys with click-to-capture, conflict indicators,
    filtering and immediate INI persistence.
  - Red Dot (classic lobby) is the default overlay theme; the manager GTK UI
    uses JetBrains Mono Nerd Font when installed.
- **Documentation**
  - Original external process-memory reader plan and tasks.
  - Architecture, build/run/install, hotkey and cheat references.
  - Offset research notes and changelog.

## Screenshots

| Manager (Play page) | Manager (Settings) |
|---|---|
| ![Manager Play page](docs/images/manager-play.png) | ![Manager Settings](docs/images/manager-settings.png) |

| In-game lobby (main list) | Weapons menu (upgraded variants) | Aimbot settings |
|---|---|---|
| ![Overlay](docs/images/overlay-menu.png) | ![Weapons menu](docs/images/overlay-weapons.png) | ![Aimbot menu](docs/images/overlay-aimbot.png) |

| ESP settings | Console cheat verified (`god`) | ESP + aimbot in-game |
|---|---|---|
| ![ESP menu](docs/images/overlay-esp.png) | ![God mode](docs/images/godmode-on.png) | ![ESP and aimbot](docs/images/esp-aimbot-ingame.png) |

| Camera tab (FOV + third person) | Third-person camera live |
|---|---|
| ![Camera tab](docs/images/camera-tab.png) | ![Third person](docs/images/third-person.png) |

## Quick start

Requirements: Linux with GTK 3 development headers, `pkg-config`, `xxd`,
`mingw-w64-gcc` (gcc, g++ and windres), Wine, the game installed in a Wine
prefix, and ideally `ttf-jetbrains-mono-nerd` (manager GTK UI) plus the
GStreamer codec packages (`gst-libav gst-plugins-ugly gst-plugins-bad`). The
in-game lobby font is embedded in the DLL, so Wine needs no extra fonts.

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

All Zombies DLC maps require the full Collection Edition game data in that
directory: the updated `BlackOps.exe`, the complete `zone/` tree (including
`zombie_cosmodrome.ff` Ascension, `zombie_coast.ff` Call of the Dead,
`zombie_temple.ff` Shangri-La, `zombie_moon.ff` Moon, the Rezurrection
`zombie_cod5_*` maps and their `en_zombie_*.ff` English zones) and the full
`main/iw_*.iwd` archive set. The manager detects every DLC map as soon as its
zone file is present; `*_patch.ff` overlay zones are ignored as map entries.

Both paths can be changed in the launcher's **Settings** tab or via CLI flags.

## Repository layout

```
src/manager/     GTK 3 launcher (C) split into small single-purpose modules
src/injector/    32-bit Windows injection helper (C)
src/modmenu/     32-bit Windows overlay / cheat DLL (C++ + Dear ImGui)
third_party/     Vendored Dear ImGui (MIT)
assets/          Desktop entry, icon, stylesheet and bundled Alegreya Sans (OFL) fonts
docs/            Architecture, original reader plan, cheats, offsets, build guide
scripts/         install / test / package helpers (shell only)
tests/           C unit tests for manager and mod-menu pure modules
```

## Troubleshooting

- **The gun aims down the sights by itself / keeps toggling when I click.**
  Check the game's own controls: `Esc → Settings → Controls`. `ATTACK` must
  be `LEFT MOUSE` and `ADS` must be `RIGHT MOUSE`; `TOGGLE ADS` should be
  unbound (or at least not bound to `LEFT MOUSE`). If `TOGGLE ADS` is bound
  to mouse 1, every click toggles ADS instead of firing. Use **Set Default
  Controls** or rebind, then check `players/config.cfg`. The mod never edits
  these bindings itself.
- **Right mouse + V opens the mod lobby.** That is the intended ADS + knife
  gesture; it pauses the game and resumes when the lobby closes. `+` toggles
  the lobby as well.
- **Game freezes during map load.** Use the latest build: the dvar resolver
  pauses its memory scan around map/restart commands. The heavy
  `ZOMBIES_MANAGER_DRAWLOG`/`DRAWCONST`/`CENSUS` research modes are not meant
  for normal play.
- **Screenshot hotkey does nothing.** Make sure the game window is focused
  (the mod only receives key presses while the game is in the foreground).

## Status

See [CHANGELOG.md](CHANGELOG.md) for the current version and
[docs/cheats-and-hotkeys.md](docs/cheats-and-hotkeys.md) for the supported
actions.

## License

Project code is MIT licensed (see [LICENSE](LICENSE)). Dear ImGui is vendored
under its own MIT license; see [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

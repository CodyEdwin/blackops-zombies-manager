# Architecture

This document describes how the Black Ops Zombies Manager is put together and
why each boundary exists. The design favors many small, testable modules over
one large executable so that launcher logic, hotkey parsing and cheat actions
can be verified without starting the game.

## High-level diagram

```
┌──────────────────────────── Linux (host) ────────────────────────────┐
│                                                                      │
│  ┌──────────────────────┐        spawns         ┌──────────────────┐  │
│  │  zombies-manager     │──────────────────────▶│  wine BlackOps   │  │
│  │  GTK 3 app (C)       │                       │  (game process)  │  │
│  │                      │        spawns         └────────┬─────────┘  │
│  │  paths / config      │──────────────┐                 │            │
│  │  maps / launch       │              ▼                 │            │
│  │  process monitor     │      ┌──────────────────┐      │            │
│  └──────────┬───────────┘      │  injector.exe    │      │            │
│             │                  │  (Wine helper)   │      │            │
│             │ shared INI       └────────┬─────────┘      │            │
│             ▼                           │ LoadLibrary    │            │
│  ~/.config/blackops-zombies-manager     ▼                ▼            │
│  ├─ config.ini                  ┌──────────────────────────────────┐  │
│  └─ ...                         │  zombies_modmenu.dll (in-process)│  │
│                                 │  D3D9 Present + ImGui overlay    │  │
│                                 │  hotkeys / cheat registry        │  │
│                                 └──────────────────────────────────┘  │
└──────────────────────────────────────────────────────────────────────┘
```

## Components

### 1. Manager (Linux, C, GTK 3)

| Module | Responsibility |
|--------|----------------|
| `zm_paths.[ch]` | Resolve config/state/log paths, expand `~`, create directories, convert Linux paths to Wine `Z:\` paths, verify game paths. |
| `zm_maps.[ch]` | Static registry of base Zombies maps plus known DLC maps; scans `zone/Common/*.ff` to mark installed maps; detects extra `zombie_*.ff` files. Pure data, no GTK. |
| `zm_config.[ch]` | Small INI parser/writer with defaults: game directory, Wine prefix, Wine binary, last map, overlay injection flag, hotkey strings. Pure C + GLib. |
| `zm_hotkeys.[ch]` | Shared hotkey descriptor table (defaults + display strings), lookup helpers and validation. Mirrors the table used by the overlay via `src/common/zm_actions.h`. |
| `zm_launch.[ch]` | Builds argv arrays and environment for Wine launch: fullscreen/console flags, auto-map env vars, native XACT `WINEDLLOVERRIDES`, log/config paths; shell-quotes for CLI preview. Also edits `players/config.cfg` for `monkeytoy` and Wine graphics fixes. Pure logic, unit-tested. |
| `zm_process.[ch]` | Finds the running `BlackOps.exe` Linux PID by scanning `/proc`, checks liveness. |
| `zm_launcher.c` | Orchestrates `g_spawn_async` for game and injector, polls process state, emits status strings. |
| `zm_ui_*.[ch]` | GTK 3 window construction split by tab/section: header, map cards, options, settings, hotkey reference, about, status bar. |
| `main.c` | CLI parsing (`--version`, `--help`, `--list-maps`, `--print-command`, `--no-gui`, `--config`), app startup and dispatch. |

The GTK UI never talks to `/proc` or constructs command lines directly; it
calls the core modules and the launcher. That keeps the core fully unit-testable
with plain C tests.

### 2. Injector (`injector.exe`, 32-bit Windows PE, C)

Runs under the same Wine prefix as the game.

1. Enumerates processes (Toolhelp32) and waits for `BlackOps.exe` if requested.
2. Opens the process with `PROCESS_CREATE_THREAD | PROCESS_VM_OPERATION |
   PROCESS_VM_WRITE | PROCESS_VM_READ | PROCESS_QUERY_INFORMATION`.
3. Allocates memory with `VirtualAllocEx`, writes the full DLL path (UTF-16),
   starts `LoadLibraryW` through `CreateRemoteThread` and waits for it.
4. Verifies the module appears in the target's module list using
   `CreateToolhelp32Snapshot(TH32CS_SNAPMODULE)`.
5. Returns structured exit codes (`0` success, `2` process not found, `3` open
   failed, `4` allocation/write/thread failed, `5` verification failed) and
   logs human-readable steps to stdout/stderr. The manager captures those logs.

Injection is intentionally a separate process so the GTK app remains a normal
native Linux binary and the Windows-specific code stays in one small C module.

### 3. Mod menu DLL (`zombies_modmenu.dll`, 32-bit, C++ + Dear ImGui)

| Module | Responsibility |
|--------|----------------|
| `dllmain.cpp` | `DllMain` entry, one-time initialisation, version export, teardown. |
| `log.[ch]pp` | Thread-safe file logger (`ZOMBIES_MANAGER_LOG` or `%TEMP%` fallback) and debug output. |
| `config.[ch]pp` | Same INI format as the launcher; loads/saves hotkeys and overlay settings. |
| `hotkeys.[ch]pp` | Key-name parser/formatter, default assignments, action dispatch, capture-friendly string format. |
| `memory.[ch]pp` | Module base lookup, safe read/write, page protection changes, byte-pattern scanner, PE section helpers. |
| `game_bridge.[ch]pp` | Console submission via pattern-resolved `Cbuf_AddText`; verified-profile memory reads/writes; feature availability. |
| `memory_cheats.[ch]pp` | Pattern-resolved Collection Edition memory actions: points (`+0xA0`), player origin, unlimited-ammo clamp hook/trampoline, zombie kill (`G_Damage`)/weaken/freeze through the live entity array, zombie health tuner and `G_Damage` hook for the damage multiplier, perk bits / Juggernog health / Deadshot flag on the local client, and nearest-zombie lookup for teleport. |
| `dvar_tunables.[ch]pp` | Runtime dvar resolver (`dvar_t` name-pointer scan + validation on a background worker thread) and per-frame tunables: `g_speed`, infinite sprint, fall damage, melee range/width, recoil, weapon sway, camera FOV, third person / range and `r_fog`. Captures base values and restores them when toggles turn off. |
| `jump_boost.[ch]pp` | Super jump: detects a natural jump takeoff from the local playerState (`origin` at `+0x24`, `velocity` at `+0x30`) after a steady ground streak and applies a one-shot origin-Z impulse scaled by the jump-strength multiplier. |
| `cheats.[ch]pp` | Modular registry of actions grouped by category; each entry has id, label, description, default hotkey, type and handler. |
| `overlay.[ch]pp` | ImGui context/theme, first-frame initialisation, auto-map console sequencing, Win32 message handling, cursor management and font loading (embedded RCDATA fonts for the classic lobby). |
| `overlay_fonts.hpp` | Accessors for the loaded title/UI/small fonts shared between `overlay.cpp` and the menu. |
| `mod_menu.[ch]pp` | Reference-matched lobby layout (header bar, centered rows, submenus) and compact form controls for every category (including Camera, Aimbot and ESP), hotkey search/filter, notifications/toasts. |
| `world.[ch]pp` | Pattern-resolved cgame/entity/refdef addresses, per-frame camera + zombie snapshot, world-to-screen projection. |
| `aimbot.[ch]pp` | Target scoring inside the FOV cone, smooth aim math, ADS/always gating and the in-process camera angle override trampoline. |
| `esp.[ch]pp` | Background draw-list boxes, health/distance labels, snaplines and the aimbot FOV ring. |
| `modmenu.rc` | Win32 resource script embedding `assets/fonts/AlegreyaSans-{Regular,Bold}.ttf` into the DLL. |
| `hooks.[ch]pp` | IAT `Direct3DCreate9` hook, `IDirect3D9::CreateDevice` wrapper, device/swap-chain Present/Reset vtable patches. |

#### D3D9 hook strategy

1. `DLL_PROCESS_ATTACH` starts a background worker thread so `DllMain` never
   blocks on D3D or waits on the loader lock.
2. The worker patches the `Direct3DCreate9` entry in `BlackOps.exe`'s import
   address table (IAT). The injector runs immediately after `BlackOps.exe`
   appears, before the game calls D3D9.
3. Our `Direct3DCreate9` wrapper calls the real export, copies the returned
   `IDirect3D9` object's vtable and replaces its `CreateDevice` entry (index
   16). The object's vtable pointer is redirected to our copy.
4. When the game creates its device, the hook patches that device's vtable
   entries `Reset` (16) and `Present` (17) plus the default swap chain's
   `Present` (index 3). Black Ops presents through
   `IDirect3DSwapChain9::Present`, which drives the overlay. No throwaway D3D
   device is created, so there is no race with the game's own D3D startup.
5. On the swap-chain `Present` hook, when the menu is visible, the overlay
   runs `ImGui_ImplDX9_NewFrame`, `ImGui_ImplWin32_NewFrame`, `NewFrame`,
   draws the menu, calls `ImGui::Render()` (which populates `GetDrawData()`)
   and `ImGui_ImplDX9_RenderDrawData`, then calls the original Present.
6. On `Reset`, ImGui's DX9 device objects are invalidated and recreated around
   the original call, so resolution changes do not crash the overlay.
7. The overlay is driven by keyboard/mouse **and controller**: XInput polls the
   Xbox controller for navigation; the classic lobby opens/closes with the
   **ADS + knife gesture** (controller LT + R3; keyboard/mouse right mouse + V)
   or the configured `toggle_menu` key. Opening pauses solo gameplay via the
   engine `pause` command; closing sends `pause` again to resume.
8. The in-game lobby matches the classic EnCoReV8 / BO1 modded-lobby
   reference: a flat `#AD0405` red header bar (95px at 900p) with centered
   white bold title, a translucent near-black panel 397px wide anchored 230px
   from the right edge and running from 65px below the top to the bottom of
   the screen, centered 37px rows in dim grey text, and a red selection bar
   (`#AD0405` at 62% alpha) with white text for the hovered/focused/selected
   row. Submenus reuse the same header/row language for actions, with compact
   controls for numeric fields, combos, sliders and the hotkey table. Default
   theme is `reddot`; the other themes keep the same layout with their accent
   colour.
9. **Embedded typography:** `assets/fonts/AlegreyaSans-Regular.ttf` and
   `-Bold.ttf` (SIL OFL 1.1) are compiled into the DLL as RCDATA resources
   (`modmenu.rc`, built with `windres`). `overlay.cpp` looks them up with
   `GetModuleHandleEx(FROM_ADDRESS)` (so the lookup targets the DLL, not the
   game EXE), loads them with `AddFontFromMemoryTTF` at 24/28/17px base sizes
   for a 900p display (scaled by desktop height) and uses the bold face for
   header titles. `overlay_fonts.hpp` exposes the resulting `FontSet` so
   `mod_menu.cpp` can switch fonts with `PushFont`. If the resources are ever
   missing the loader falls back to Wine Tahoma and then JetBrains Mono Nerd
   Font/system fonts.
10. **One level per key press / fresh input:** Escape inside a submenu only
    returns to the main list (it is consumed by `draw_submenu`), Escape on the
    main list closes the lobby; `on_menu_opened()` resets to the main list and
    calls `ImGuiIO::ClearInputKeys()` because ImGui does not run frames while
    the lobby is closed and keys released in that gap would otherwise look
    held on the first frame after reopening. Hover selection is ignored for
    the first 250ms after opening and until the pointer actually moves, so the
    centred Wine cursor cannot steal the selection on open.
11. **ESP / aimbot pipeline (every Present frame, lobby open or closed):**
    `GameWorld::update()` resolves the cgame object (static pointer variable
    from the refdef signature), reads the refdef camera basis/FOV/origin and
    scans the live `g_entities` array for health > 0 ET_ACTOR zombies.
    `Aimbot::update()` filters zombies by distance and angular distance to the
    crosshair, converts the chosen target direction to pitch/yaw and smooths
    it (60 Hz-normalised factor). When active it writes the shared
    `g_zm_aim` pitch/yaw and sets the active flag; a trampoline patched into
    the engine's per-frame camera setup (VA `0x0079413C`, verified pattern)
    copies those angles into the view struct immediately before the refdef
    view matrix is built, so mouse/controller input cannot race the override.
    The trampoline executes the original instruction and passes through when
    inactive. `Esp::draw()` renders boxes/labels on ImGui's background draw
    list; the ImGui frame is rendered whenever the lobby is open or ESP is
    enabled, but WndProc input capture and cursor release stay tied to the
    lobby only.
12. **Configuration:** `[aimbot]` and `[esp]` sections in `config.ini`
    (prefixed keys `aimbot_*` / `esp_*`). The overlay persists them
    surgically with `config_save_vision()`; the manager's `ZmConfig` parses
    and re-serialises the same fields so saving settings there never drops
    aimbot/ESP preferences. Defaults keep both features off until enabled in
    the in-game Aimbot / ESP menus.

#### Cheat/action model

The suite is split into three cooperating pieces so UI, persistence and game
access stay independent:

1. **Shared action contract** (`src/common/zm_actions.h`): `ZmActionId` and the
   `ZM_HOTKEY_DEFAULTS` table define every hotkeyable action once, with its
   config key, default key, label and description. Both the manager and the
   overlay include this header.
2. **`HotkeyManager`** (`hotkeys.cpp`): parses/validates key strings, captures
   key combinations from WndProc messages, persists changes surgically to the
   `[hotkeys]` section of `config.ini`, and matches incoming key/mouse-down
   messages against active bindings.
3. **`Cheats`** (`cheats.cpp`): owns feature state (god/noclip toggles, weapon
   selection, teleport slots, numeric inputs) and exposes one `ActionResult`
   method per action (`toggle_god`, `give_weapon`, `add_points`, `save_position`,
   ...). `execute_hotkey(ZmActionId)` dispatches the hotkeyable subset;
   `mod_menu.cpp` calls the same methods from buttons, inputs and combos.

The UI never touches the engine directly: actions call `GameBridge`, which
either submits a console command via `Cbuf_AddText` or uses `MemoryCheats` /
`signatures::Profile` paths with `memory::read/write`. `MemoryCheats` resolves
the verified Collection Edition addresses by byte-pattern scan at startup and
installs the ammo clamp hook and the G_Damage hook. `DvarTunables` resolves
the engine dvars on a dedicated worker thread (name scan + one pass over
writable memory per retry; some dvars only register once the map is loaded,
so retries continue in the background while rendering and map loading stay
non-blocking). `JumpBoost` converts its own takeoff detection into an
origin-Z impulse. Per-frame work (ammo override sync, DvarTunables sync for
g_speed / sprint / fall damage / melee range / width / recoil / sway / FOV /
third person / fog, JumpBoost, zombie health scaling, damage multiplier sync
including the Insta-Kill window, pinning frozen zombies, the round-finish
state machine, triggerbot taps, fullbright console toggle, ESP/radar/crosshair
drawing and active-perk badge drawing) runs from the swap-chain Present hook.
Every action returns `{ok, message}` which
`ModMenu::notify()` renders as a toast and logs. Actions without verified
support (arbitrary round writes, power-ups, stop-spawning) return
`{false, "Unavailable: ..."}` instead of guessing.

### 4. Shared contract (`src/common/zm_actions.h`)

Plain C/C++-compatible header containing:

- App version and config format version.
- `ZmActionId` enum and `ZmHotkeyDefault` table (id, config key, default key,
  human label, description).
- Default config filenames and environment variable names
  (`ZOMBIES_MANAGER_CONFIG`, `ZOMBIES_MANAGER_LOG`, `ZM_ENV_GAME`,
  `ZM_ENV_PREFIX`, `ZOMBIES_MANAGER_START_MAP`,
  `ZOMBIES_MANAGER_FORCE_CONSOLE`, `ZOMBIES_MANAGER_FONT`).

Both programs include the same header so default hotkeys and config keys never
drift apart. The manager only renders the reference; the overlay is the source
of truth for live hotkey values in `config.ini`.

## Launch flow

1. Manager loads `config.ini` (creating defaults if absent).
2. User picks a map card and options (inject overlay, fullscreen override,
   developer console).
3. Manager ensures directories exist and applies Wine compatibility fixes:
   - removes the stale `__BlackOps` crash marker so the modal safe-mode prompt
     does not block unattended launches;
   - writes `monkeytoy=0` for developer console access;
   - writes `r_dof_enable=0`, `r_blur_allowed=0`, `r_motionblur_enable=0` so
     aiming down sights does not blur the whole screen under wined3d.
4. Manager spawns the game with:
   - `WINEPREFIX=<prefix>`, working directory = game directory
   - `WINEDLLOVERRIDES` with `native,builtin` for XACT/XAudio2/X3DAudio/XAPOFX
     so native DirectX sound DLLs are used and weapon effects are audible
   - argv: `wine BlackOps.exe +set r_fullscreen <0|1> [+set monkeytoy 0]`
   - for direct map starts: `ZOMBIES_MANAGER_START_MAP=<map id>` and
     `ZOMBIES_MANAGER_FORCE_CONSOLE=1` (plus `+set monkeytoy 0`). The overlay
     dismisses the intro, then submits `map <id>` through the verified
     `Cbuf_AddText` console bridge once the frontend is ready (Black Ops
     ignores `+map`/`+devmap` command-line arguments when the frontend has not
     initialised yet).
5. If overlay injection is enabled, manager spawns `wine injector.exe --wait 60
   --dll <path> --process BlackOps.exe`, inheriting the same prefix and the
   `ZOMBIES_MANAGER_*` environment variables (Wine `Z:\...` paths). The
   injector runs immediately after `BlackOps.exe` appears so the IAT hook is
   installed before direct D3D9 initialization.
6. Manager polls `/proc` for `BlackOps.exe` and displays "running / not
   running", PID and last injector output. The overlay logs to
   `~/.local/state/blackops-zombies-manager/logs/modmenu.log`; the injector
   logs to `injector.log`.

## Configuration

`~/.config/blackops-zombies-manager/config.ini`

```ini
[general]
game_dir=/home/reich/.wine/drive_c/Program Files (x86)/Activision/Call of Duty - Black Ops
wine_prefix=/home/reich/.wine
wine_binary=wine
last_map=zombie_theater
inject_overlay=1
fullscreen=1
enable_console=1
theme=reddot
overlay_opacity=0.82

[hotkeys]
toggle_menu=+
god_mode=F1
noclip=F2
add_points=F3
...
```

Parsing is line-based, tolerant of spaces and `#`/`;` comments, and always
falls back to defaults for missing keys. Values containing spaces (game paths)
are stored raw after `=`.

## Error handling and logging

- Manager errors are presented in the status area and logged to
  `~/.local/state/blackops-zombies-manager/logs/manager.log`.
- Injector prints numbered steps and returns distinct exit codes.
- Overlay logs `[init]`, `[hook]`, `[config]`, `[cheat]`, `[error]` lines.
- No module aborts the game process on a recoverable failure; an unavailable
  cheat reports status instead of crashing.

## Security / scope

- Solo/offline only. No networking code, no anti-cheat interaction.
- No modification of game executables; only an optional user config text file
  (`monkeytoy` console toggle) and the in-memory overlay.
- External commands are never executed through a shell from the manager; argv
  arrays are passed directly to `g_spawn_async`.

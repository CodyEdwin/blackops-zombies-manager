# Cheats and Hotkeys

All features are for **solo / offline** Zombies play. Hotkeys are active while
the game window has focus and can be changed in the in-game **Hotkeys** tab;
the manager's Hotkeys page shows the current bindings from `config.ini`.

## Opening and navigating the in-game lobby

- **Open / close gesture (controller):** hold **LT** (aim down sights) and
  press **R3** (right stick click = knife).
- **Open / close gesture (keyboard/mouse):** hold **right mouse button** (ADS)
  and press **V** (knife).
- **Keyboard hotkey fallback:** `+` (configurable as `toggle_menu`).
- The game **pauses** while the lobby is open; closing it resumes gameplay.
- **Controller navigation:** D-pad moves the selection / focuses controls,
  **A** selects, **B** returns to the main list or closes the lobby from the
  main list, **LB/RB** switches category inside a submenu.
- **Keyboard:** Up/Down arrows move the selection, Enter opens, Esc goes back.
  Mouse hover/click works too.

## Default hotkeys

| Action | Config key | Default | Type |
|--------|------------|---------|------|
| Toggle mod menu | `toggle_menu` | `+` | Overlay UI |
| God mode | `god_mode` | `F1` | Toggle / console |
| Noclip | `noclip` | `F2` | Toggle / console |
| Add 1000 points | `add_points` | `F3` | Memory / console |
| Max ammo | `max_ammo` | `F4` | Console / memory |
| Give upgraded weapon | `give_upgraded` | `F5` | Console / memory |
| Give all perks | `all_perks` | `F6` | Console / memory |
| Kill all zombies | `kill_zombies` | `F7` | Console / memory |
| Next round | `next_round` | `F8` | Memory |
| Save position | `save_position` | `F9` | Overlay state |
| Teleport to saved position | `teleport_saved` | `F10` | Memory |
| Freeze zombies | `freeze_zombies` | `F11` | Memory |
| Restart map (quick) | `quick_restart` | `F12` | Console |

Hotkey syntax: single keys (`+`, `F1`, `Home`, `Delete`, `PageUp`, letters
and digits), modifiers (`Ctrl+F1`, `Alt+Q`, `Shift+Delete`), and mouse
buttons `Mouse4` / `Mouse5`. The plus toggle accepts both the main-row `+`
key (Shift+`=`) and the numpad `+` key. The Hotkeys tab provides a
click-to-capture widget so keys never need to be typed by hand.

## Menu tabs and actions

Every submenu uses the same red header bar and centered row list as the main
lobby; a **Back** row sits at the bottom of every page (Esc or controller B
also goes back). Rows that need unverified memory offsets are dimmed but still
clickable so they can explain why the action is unavailable.

### Player Modifications

- **Toggle Godmode** — console `god` (HUD confirms `godmode ON`).
- **Toggle Noclip** — console `noclip`.
- **Add 500 / 1000 / 5000 / 10000 Points**, **Set Points To Value** — edits the
  local player's points once a verified pointer path exists for the build;
  the **Points value** field below the rows feeds *Set Points To Value*.
- Status line: build profile, console bridge state and whether player offsets
  are verified.

### Weapons Menu

- **Weapon list** — every base BO1 Zombies weapon immediately followed by its
  **Pack-a-Punch upgraded variant** as a separate `(Upgraded)` entry: M1911 /
  Mustang & Sally, Python, CZ75, CZ75 Dual Wield, Olympia, M14, MP5K, AK-74u,
  Stakeout, M16, G11, FAMAS, MP40, MPL, PM63, Spectre, SPAS-12, HS10, AUG,
  Galil, Commando, FN FAL, Dragunov, L96A1, RPK, HK21, M72 LAW, China Lake,
  Ray Gun, Thundergun, Freeze Gun, Crossbow, Ballistic Knife, Bowie Knife,
  Monkey Bomb.
- **Click a weapon row** to give that exact weapon immediately via the console
  (`give <id>`); it also becomes the weapon used by the F5 hotkey.
- **Refill Ammo** — console `give ammo`.
- **Give Upgraded Starter Pack** — queues `give m1911_upgraded_zm` and
  `give mp5k_upgraded_zm`.
- **Give Ray Gun + Monkey Bombs** — queues `give ray_gun_zm` and
  `give zombie_cymbal_monkey`.
- **Custom weapon id** — free-form script id with **Give Custom** / **Give
  Custom Upgraded** (base ids map to their exact Pack-a-Punch id, e.g. `m16_zm`
  → `m16_gl_upgraded_zm`).
- Weapon ids follow BO1 Zombies asset names (Olympia = `rottweil72_zm`,
  Stakeout = `ithaca_zm`, Monkey Bomb = `zombie_cymbal_monkey`).

### Zombie Modifications

- **Zombies Ignore Me (notarget)** — console `notarget` toggles zombie target
  acquisition.
- **Quick Restart (fast_restart)** — console `fast_restart`.
- **Kill All Zombies**, **Freeze Zombies**, **Stop Spawning Zombies** — need
  verified entity-list / AI offsets for this build and currently report
  unavailable.
- Disabled health/damage multiplier sliders are shown for transparency until
  those offsets exist; power-up spawning is not exposed by a verified console
  command or offset yet.

### Round Modifications

- **Next Round** and **Set Round To Value** — read/write the round counter
  once a verified pointer path is configured; currently report unavailable.
- **Round value** input feeds *Set Round To Value*.

### Perk Modifications

- **Grant All Perks** plus one row per perk (Juggernog, Speed Cola, Quick
  Revive, Double Tap Root Beer, Stamin-Up, PhD Flopper, Mule Kick, Deadshot
  Daiquiri). Perk ownership lives in engine structures, so these rows report
  unavailable until verified perk-array offsets are added.

### Teleport Menu

- **Slot 1 / Slot 2 / Slot 3** — pick the active slot (the red bar marks it).
- **Save Current Position (Slot N)** and **Teleport To Slot N** — slot memory
  works for testing the UI; reading/writing the real player position stays
  disabled until a verified position offset is added to `signatures.hpp`.
- Saved slot coordinates are shown when present; manual **X / Y / Z** fields
  and **Apply Coordinates** become active once the offset exists.

### Aimbot Modifications

- **Enable Aimbot** — master toggle (persisted in `[aimbot]`).
- **Aim Mode** — `ADS Only` (default: tracks while holding aim down sights:
  controller **LT** or **right mouse**) or `Always On`.
- **Target Bone** — `Head` (default) or `Chest`.
- **Aim FOV** — half-angle cone around the crosshair (2–90°, default 25°).
  A red ring shows the active cone while the aimbot is enabled.
- **Max distance** — 1.5–75 m (default 30 m); farther zombies are ignored.
- **Smoothing** — 0.02–1.00 per 60 Hz frame (default 0.50; 1.00 = instant).
- Target selection scores every alive ET_ACTOR zombie inside the cone by
  angular distance to the crosshair and smoothly steers the camera view
  angles toward the chosen bone. The override is cleared while the lobby is
  open or when idle in ADS-only mode.
- Status line shows the hook state and the locked target index/angle/distance.

### ESP / Visuals

- **Enable ESP** — draws markers over live zombies while playing (the lobby
  does not need to be open) and while the lobby is open.
- **Boxes** — 2D boxes projected from feet ↔ head bounding points.
- **Health Text** — current health (e.g. `150 HP`) above each box.
- **Distance Text** — distance in metres below each box.
- **Snaplines** — optional line from the bottom-centre of the screen.
- **Max ESP distance** — 4–100 m (default 50 m).

### Hotkeys

- **Reset All Hotkeys To Defaults** row.
- Filter field, then a table of every action with its live binding and a
  **Reset** button. Clicking a binding captures the next key combination and
  saves it immediately; conflicts are flagged with `(!)`.
- Hotkeys only fire while the game window is focused and no text field is
  capturing input.

### Settings

- **Overlay scale**, **Overlay opacity**, **Show FPS counter**, **Accent
  theme** (default **Red Dot (classic lobby)**). Opacity and scale changes
  apply immediately and persist on release.
- **Console bridge** status and a **Quick console command** field with **Run
  Console Command** (e.g. `notarget`, `give ray_gun_upgraded_zm`).
- Config path, overlay log path, **Reload config.ini**, **Save Overlay
  Settings**, **Reset Hotkeys** and the solo/offline scope note.

## Implementation status and honesty

- **Console-backed actions** are executed in-process through the engine's
  `Cbuf_AddText` function, resolved by a unique byte-pattern scan
  (Collection Edition build: `0x49b930`; legacy 2010 build: `0x50e650`,
  cdecl `Cbuf_AddText(0, text)`). Commands need the game's developer console
  enabled (`monkeytoy=0`); the launcher offers that option and forces it on
  for direct map starts. `sv_cheats 1` is submitted automatically before the
  first cheat command. Verified in-game: `map zombie_theater`,
  `map zombie_cosmodrome` and `god` (HUD shows `godmode ON`).
- **ESP / aimbot memory targets** (Collection Edition build, verified live in
  Kino der Toten and Ascension): entity array `0x01A796F8`, entity count
  `0x01C0314C`, cgame pointer variable `0x02FF5354` + refdef `0x8C100`, camera
  setup hook at `0x0079413C`; see `docs/offset-research.md` for the patterns
  and struct layout.
- **Console action list:** God mode (`god`), Noclip (`noclip`), Max ammo
  (`give ammo`), Give weapon / Pack-a-Punch (`give <id>` / `give
  <id>_upgraded_zm`), Upgraded starter pack and wonder pack sequences, Zombies
  ignore me (`notarget`), Quick restart (`fast_restart`), plus the Settings
  tab's quick console command field for any other command. Weapon script ids
  can be overridden with the custom id field if a convenience name is rejected.
- **Memory-backed actions** (points, round, teleport save/apply, perk grants,
  kill/freeze/stop-spawn) require validated patterns/offsets for this exact
  executable build. The overlay performs verified-profile lookups and reports
  `Unavailable` rather than guessing when a signature is not configured. The
  full menu, status reporting, toast feedback, hotkey capture and teleport
  slot memory are always available even while memory cheats are marked
  unavailable.
- **D3D9 hook details:** the `Direct3DCreate9` IAT entry is wrapped, the
  returned `IDirect3D9::CreateDevice` is intercepted, and the game's
  `IDirect3DDevice9` Reset/Present plus `IDirect3DSwapChain9::Present` vtable
  entries are patched in place. The menu renders via the swap-chain Present
  hook; `ImGui::Render()` is called before `RenderDrawData`.
- **Wine compatibility fixes applied by the launcher:** `r_dof_enable=0`,
  `r_blur_allowed=0`, `r_motionblur_enable=0` (fixes full-screen blur when
  aiming down sights under wined3d) and `WINEDLLOVERRIDES` forcing native
  Microsoft XACT/XAudio2/X3DAudio/XAPOFX DLLs from the DirectX redistributable
  (fixes missing gun/footstep sounds). The in-game lobby uses **Alegreya Sans**
  (Regular + Bold, SIL OFL 1.1) compiled into `zombies_modmenu.dll` as Win32
  RCDATA resources (`src/modmenu/modmenu.rc`), loaded through
  `AddFontFromMemoryTTF`; it never depends on host or prefix fonts. The GTK
  manager uses JetBrains Mono Nerd Font when installed
  (`ttf-jetbrains-mono-nerd`) and falls back to system UI fonts otherwise.

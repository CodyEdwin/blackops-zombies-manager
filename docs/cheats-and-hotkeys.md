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

### Player

- **God mode** — toggles invulnerability (console `god` when available;
  memory flag fallback).
- **Noclip** — toggles flying through geometry (console `noclip`).
- **Infinite sprint / speed** — configurable speed multiplier.
- **Set points** — numeric field and quick buttons: `+500`, `+1000`, `+5000`,
  `+10000`, `Set`.
- **Heal / revive** — refill health and clear downed state.
- **Unlimited sprint** — toggles stamina drain.

### Weapons

- **Weapon list** — every base BO1 Zombies weapon is listed together with its
  **Pack-a-Punch upgraded variant** as a selectable `(Upgraded)` entry:
  M1911 / Mustang & Sally, Python, CZ75, CZ75 Dual Wield, Olympia, M14, MP5K,
  AK-74u, Stakeout, M16, G11, FAMAS, MP40, MPL, PM63, Spectre, SPAS-12, HS10,
  AUG, Galil, Commando, FN FAL, Dragunov, L96A1, RPK, HK21, M72 LAW,
  China Lake, Ray Gun, Thundergun, Freeze Gun, Crossbow, Ballistic Knife,
  Bowie Knife, Monkey Bomb.
- **Give weapon** — gives the selected entry. **Give Pack-a-Punch** maps a base
  weapon to its exact upgraded id (`m16_zm` → `m16_gl_upgraded_zm`, etc.).
- **Starting loadout presets** — quick "Upgraded starter pack" and wonder pack
  console sequences (give now; true spawn loadout override needs offsets).
- **Ammo reserve set** — numeric input.
- **Remove current weapon**.
- **Mystery box weapon** — hint panel listing good box weapons.

### Zombies

- **Kill all zombies** — `killall` style command or entity health zeroing.
- **Freeze zombies** — toggle AI/entity freeze (memory flag).
- **Stop spawning** — toggle spawn control.
- **Zombie health multiplier** — optional (1x–10x).
- **Zombie damage multiplier** — optional.
- **Spawn power-up** — grants Max Ammo, Insta-Kill, Double Points, Nuke,
  Carpenter, Fire Sale where supported.
- **Round zombies remaining** — live count if the entity list is available.

### Round

- **Set round** — numeric input plus `-1`, `+1`, `+5`.
- **Skip round** — advance one round.
- **Freeze round timer** — toggle.
- **Round display** — live round value readout if available.

### Perks

- **All perks** — grants Juggernog, Speed Cola, Quick Revive, Double Tap,
  Stamina-Up, PhD Flopper, Mule Kick (and Stamin-Up variants).
- **Individual perk toggles** — Juggernog, Speed Cola, Quick Revive, Double Tap
  Root Beer, Stamin-Up, PhD Flopper, Mule Kick.
- **Perk slots** — show active perk state (memory).
- **Quick revive / self-revive** — direct control where supported.

### Teleport

- **Save current position** — stores x/y/z from the player struct.
- **Teleport to saved** — writes saved coordinates.
- **Teleport presets** — e.g. spawn/origin preset slot (if coordinates are
  known) plus custom x/y/z entry and apply.
- **Save slot count** — up to 3 slots with labels and hotkeys.

### Hotkeys

- List every hotkey action with current binding and default.
- Click **Capture**, press desired key combination, auto-save to `config.ini`.
- Revert one binding or reset all to defaults; conflicts highlighted.
- Note explaining hotkeys only fire when the game window is focused and the
  menu capture field is not active.

### Settings / About

- Overlay opacity, UI scale, accent color preset, show FPS.
- Enable/disable console-command bridge and memory writes independently.
- Auto-save config toggle.
- Log path, config path, DLL version, game build information.
- Clear "unsafe/online" disclaimer and link to docs.

## Implementation status and honesty

- **Console-backed actions** are executed in-process through the engine's
  `Cbuf_AddText` function, resolved by a unique byte-pattern scan for this
  build (`0x50e650`, cdecl `Cbuf_AddText(0, text)`). Commands need the game's
  developer console enabled (`monkeytoy=0`); the launcher offers that option
  and forces it on for direct map starts. `sv_cheats 1` is submitted once
  automatically before the first cheat command. Verified in-game: `map
  zombie_theater` and `god` (HUD shows `godmode ON`).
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
  (fixes missing gun/footstep sounds). The menu font is JetBrains Mono Nerd
  Font when installed (`ttf-jetbrains-mono-nerd`); otherwise falls back to
  system monospace/UI fonts.

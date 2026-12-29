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
- A software cursor arrow is drawn by the overlay while the lobby / mod
  menu is open (the game hides the OS cursor in fullscreen).
- While the lobby is on screen the stock frontend frame is cleared and its
  input is swallowed, so the lobby is the only menu visible.
- In a live match, **Esc** opens the mod menu instead of the stock pause
  menu; **Esc** again closes it and resumes the match.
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
| Diagnostic snapshot (BMP + state) | `screenshot` | `-` (or numpad `-`) | Mod |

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
- **Infinite Sprint** toggle — `player_sprintUnlimited` dvar (1 / 0).
- **No Fall Damage** toggle — sets `bg_fallDamageMinHeight` and
  `bg_fallDamageMaxHeight` to 100000 (restores 128 / 350 when off).
- **No Recoil** toggle — `bg_viewKickScale` 0.0 (restores 0.20).
- **No Weapon Sway** toggle — `anim_disableWeaponSway` 1 (restores 0).
- **Add 500 / 1000 / 5000 / 10000 Points**, **Set Points To Value** — live
  read/write of the player points field (`player_ptr + 0xA0`, pointer
  resolved by pattern); the HUD updates immediately (verified: 500 → 10039).
  The **Points value** field below the rows feeds *Set Points To Value*.
- **Player speed multiplier (g_speed)** slider (1.0x–3.0x, default 1.0x) —
  writes the `g_speed` dvar (base captured live as 190; pattern-resolved
  pointer variable `0x01C01810`). Verified live at 2.5x: dvar 475 and faster
  movement measured from the player origin. Saved in `[player]`.
- **Melee range multiplier** slider (1.0x–5.0x, default 1.0x) — scales
  `player_meleeRange` (base 64) and `player_bayonetRange` (base 85); 3.0x
  verified live as 192 / 255 in memory. Saved in `[player]`.
- **Melee width multiplier** slider (1.0x–5.0x, default 1.0x) — scales
  `player_meleeWidth` (base 10); 2.5x verified live as 25. Saved in
  `[player]`.
- **Super Jump** toggle + **Jump strength multiplier** slider (1.0x–4.0x,
  default 2.0x) — `JumpBoost` watches the local playerState origin/velocity
  and, after a steady ground streak, adds a one-shot upward origin-Z impulse
  of `(mult - 1) × 75` units at jump takeoff (the natural rise is ~65–76
  units). Verified live at 3.0x: log `Super jump: launch vz=213, origin z
  90.5 -> 240.5 (+150, 3.00x)` and a measured jump rise of 189 units (start
  z 80.1 → 269.0). Saved in `[player]`.
- **Sprint / Strafe / Backpedal speed scale** sliders — write
  `player_sprintSpeedScale` (1.0–3.0, base 1.5), `player_strafeSpeedScale`
  (0.5–1.5, base 0.8) and `player_backSpeedScale` (0.5–1.5, base 0.7).
  Values verified live (2.25 / 1.10 / 1.20 applied and defaults restored);
  the isolated in-game speed effect was not conclusively measured. Saved in
  `[player]` as `player_sprint_speed_scale`, `player_strafe_speed_scale`,
  `player_back_speed_scale`.
- The dvar-backed player toggles/sliders are resolved at runtime by the
  dedicated `DvarTunables` module (`src/modmenu/dvar_tunables.cpp`): it finds
  each dvar's name string in the module and scans writable memory for the
  validated `dvar_t` struct, captures the base value, then rewrites the value
  whenever it differs from the requested target (so resets during map load
  are re-applied). Resolution runs on a background worker thread (with ~2 s
  retries while a dvar is not registered yet), so it never blocks the render
  thread or slows down game/map startup. Turning a toggle off restores the
  base. `g_speed` is resolved through the same module. Saved in `[player]`.
- Status line: build profile, console bridge state and whether player offsets
  are verified.

### Weapons Menu

- **Refill Ammo Now** — console `give ammo`; refills the current clip and
  adds reserve ammo (verified 5/32 → 8/80), so you are never stuck dry.
- **Unlimited Ammo** — hooks the engine ammo clamp so every shot leaves the
  clip at the configured Magazine Size (verified HUD showing `420 / 32`).
- **Magazine Size** slider (20–999, default 420) — the clip count written
  while Unlimited Ammo is enabled.
- **Weapon list** — every base BO1 Zombies weapon immediately followed by its
  **Pack-a-Punch upgraded variant** as a separate `(Upgraded)` entry: M1911 /
  Mustang & Sally, Python, CZ75, CZ75 Dual Wield, Olympia, M14, MP5K, AK-74u,
  Stakeout, M16, G11, FAMAS, MP40, MPL, PM63, Spectre, SPAS-12, HS10, AUG,
  Galil, Commando, FN FAL, Dragunov, L96A1, RPK, HK21, M72 LAW, China Lake,
  Ray Gun, Thundergun, Freeze Gun, Crossbow, Ballistic Knife, Bowie Knife,
  Monkey Bomb.
- **Click a weapon row** to give that exact weapon immediately via the console
  (`give <id>`); it also becomes the weapon used by the F5 hotkey.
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
- **Kill All Zombies** — deals lethal engine damage (`G_Damage`, see
  `docs/offset-research.md`) to every alive ET_ACTOR entity. Verified live:
  health drops to `-999`, death events fire, kill count and points update and
  the round ends normally (previously v0.1.5 only zeroed the health field,
  which left zombies active).
- **Weaken Zombies To 1 HP** — sets health and max health to 1 on every alive
  zombie (verified live: five zombies at 1 HP).
- **Freeze Zombies** — pins every alive zombie at its captured feet position
  (origin and interpolated origin copies) every frame until turned off
  (verified live: six zombies held identical coordinates for 2.5 s, then
  moved again after toggling off).
- **Power-Up Actions** (direct engine effects, no pickup entity):
  - **Nuke: Kill All + 400 Points** — runs the real `G_Damage` Kill All and
    adds 400 points.
  - **Max Ammo (give ammo)** — submits `give ammo` (current weapon clip +
    reserve).
  - **Insta-Kill (30 s, damage x100)** toggle — for 30 seconds (auto-expires,
    logs the expiry; click again to end early) the player damage multiplier
    fed to the `G_Damage` hook is raised to at least 100x. The row shows
    `Insta-Kill (ACTIVE, click to end)` while active.
- **Zombie health multiplier** slider (1.0x–10.0x, default 1.0x) — scales
  every living zombie's max health and current health from its spawn value
  each frame (new spawns included; Weaken Zombies' 1 HP is left alone). Saved
  in `[zombies] zombie_health_multiplier`. Verified live at 2.93x: round-1
  zombies became 440/440 max HP, including zombies spawned during the round;
  persisted and applied again after relaunch.
- **Zombie damage multiplier** slider (1.0x–100.0x, default 1.0x) — scales
  every weapon hit the player deals to a zombie through an in-process hook on
  `G_Damage` (Kill All and incoming zombie damage are untouched). Saved in
  `[zombies] zombie_damage_multiplier`. Verified live at 8.60x: log
  `Damage multiplier: zombie hit 14 -> 120 (8.60x)` and the zombie lost the
  scaled health.
- Power-up spawning and stop-spawning are not implemented yet (no verified
  offsets; both depend on map-specific GSC script state).

### Round Modifications

- **Next Round (Finish Current Round)** (also F8) — finishes the current
  round by killing every living zombie with real engine damage, then keeps
  clearing same-round late spawns until the following round's zombies appear
  (their base max health is strictly higher, up to the 1,000,000 cap), and
  stops. Verified live: round 1 (150 HP) → round 2 (250 HP) with the new
  zombies left alive. A live "Living zombies: N" count is shown.
- **Directly setting an arbitrary round number is not supported**:
  `level.round_number` is stored in the map-dependent GSC script-VM heap
  (different addresses in Kino der Toten and Ascension, reused after
  restarts), so no fixed address is safe to overwrite. The menu states this
  instead of guessing.

### Perk Modifications

- **Grant All Perks** plus one row per perk (Juggernog, Speed Cola, Quick
  Revive, Double Tap Root Beer, Stamin-Up, PhD Flopper, Mule Kick, Deadshot
  Daiquiri) and **Remove All Perks**. Rows show `(ON)` when the live perk bit
  is set.
- Mechanics: the overlay writes the two engine perk words at
  `client + 0x4FC` and `client + 0x1B64` (two bits per perk, indexes taken
  from the runtime specialty-name table), exactly what the engine's
  `setperk` script method writes; `hasperk` reads the same bits. Juggernog
  additionally sets max health to 160 (player entity `+0x184/+0x188` and
  client `+0x1AC0`), Deadshot sets client flag bit 12 (`client + 0xE4`),
  matching the script `give_perk`. Remove All Perks clears the eight perks,
  the Deadshot flag and restores max health to 100.
- While the lobby is closed, a compact colour-coded badge row (`JUG SPD QR
  DT STA PHD MK DS`) is drawn at the bottom-left from the live bits so active
  perks remain visible in-game.
- Verified live: Grant All → all eight bits set (`0x3C33F0C3`), health
  100 → 160, flags `0x1000`, every row `(ON)`; Remove All → bits 0, health
  100; perks clear after death/restart.
- Limits: the script-driven HUD perk icons are not created by this path (the
  overlay badges stand in), and solo Quick Revive's extra life / revive
  trigger belong to the GSC `give_perk` flow and are not set here. Gameplay
  effects implemented in scripts/engine via `HasPerk` (Juggernog damage
  resistance, Speed Cola reload, Double Tap bullet damage, Stamin-Up sprint,
  PhD Flopper explosive/fall immunity, Mule Kick weapon limit, Deadshot
  headshot bonus) read the same bits.

### Teleport Menu

- **Slot 1 / Slot 2 / Slot 3** — pick the active slot (the red bar marks it).
- **Save Current Position (Slot N)** and **Teleport To Slot N** — reads and
  writes the local player origin vector (`derived base + 0x24`, resolved by
  pattern) so saved positions can be restored instantly (verified live).
- **Teleport To Nearest Zombie** — finds the closest live ET_ACTOR in the
  entity array and writes the player origin 32 units toward the player from
  its feet, using the same verified origin vector.
- **Group Zombies Around Me** — moves every living zombie onto a ring 72–96
  units around the player (origin `+0x18` and interpolated copy `+0x11C`,
  z = player z − 2.5). Verified live: 6 zombies went from 285–730 units away
  to exactly 72/96 units around the player, toast `Grouped 6 zombie(s)`.
- Saved slot coordinates are shown when present; manual **X / Y / Z** fields
  and **Apply Coordinates** write the same verified origin vector.

### Camera Modifications

- **Third Person Camera** toggle — writes `cg_thirdPerson` (1 / base 0).
  Verified live: the view switches to the character from behind while active.
- **Field of view (cg_fov, default 65)** slider (55–120°) — writes `cg_fov`
  directly (base 65; verified live at 100° with a visibly wider view, then
  restored to 65).
- **Third-person range** slider (60–300, default 120) — writes
  `cg_thirdPersonRange` while third person is on (verified live at 90 / 220,
  then restored to 120 when third person is switched off).
- Toggle and sliders are saved in `[camera]` (`camera_fov`,
  `camera_third_person`, `camera_third_person_range`) and applied through the
  same `DvarTunables` module as the player tunables.

### Aimbot Modifications

- **Enable Aimbot** — master toggle (persisted in `[aimbot]`).
- **Aim Mode** — `ADS Only` (default: tracks while holding aim down sights:
  controller **LT** or **right mouse**) or `Always On`.
- **Target Bone** — `Head` (default) or `Chest`.
- **Target Priority** — cycles `Crosshair` (smallest angle to the crosshair),
  `Nearest` (closest distance inside the cone) or `Lowest Health`.
- **Triggerbot** — toggle; **Triggerbot delay** (0–300 ms), **Triggerbot
  chance** (1–100%), **Triggerbot burst shots** (1–10 taps per burst, default
  1) and **Triggerbot burst gap** (40–500 ms, default 90) sliders below.
- **Aim FOV** — half-angle cone around the crosshair (2–90°, default 25°).
  The ring is controlled by **Aimbot FOV Circle** in the ESP tab.
- **Max distance** — 1.5–75 m (default 30 m); farther zombies are ignored.
- **Smoothing** — 0.02–1.00 per 60 Hz frame (default 0.50; 1.00 = instant).
- **Lead prediction** — 0–250 ms; advances the aim point by the zombie's
  tracked feet velocity × lead time (per-zombie velocity is computed in
  `world.cpp` from consecutive frames).
- **Humanisation jitter** — 0–5°; adds a small random yaw/pitch offset
  refreshed every 90–170 ms so the lock is never perfectly robotic.
- Target selection scores every alive ET_ACTOR zombie inside the cone and
  smoothly steers the camera view angles toward the chosen bone. The override
  is cleared while the lobby is open or when idle in ADS-only mode.
- **Triggerbot mechanics**: when the crosshair rests within the zombie body's
  angular half-width (min 0.55°, up to 3000 units), the overlay waits the
  configured delay, rolls the chance percentage, then submits `+attack` and
  releases it with `-attack` after 70 ms. With burst > 1 the next tap fires
  after the burst gap while the crosshair stays on a zombie (delay/chance are
  rolled once per burst); after the final tap a 90 ms pause separates bursts
  (with burst = 1 this is exactly the original single-tap behavior). It uses
  Cbuf_AddText, so it works without synthesising mouse input. Verified live
  without holding any mouse button: burst=1 fired 24 `+attack` taps in 5 s;
  burst=3 with gap 400 ms fired 12 in 5 s (2.0× slower as expected).
  Limitation: it uses angular proximity only (no line-of-sight raycast yet).
- Status line shows the hook state and the locked target index/angle/distance.

### ESP / Visuals

- **Enable ESP** — draws markers over live zombies while playing (the lobby
  does not need to be open) and while the lobby is open.
- **Boxes** — 2D boxes projected from feet ↔ head bounding points.
- **Health Text** — current health (e.g. `150 HP`) above each box.
- **Health Bars** — vertical bar beside the box (health / max health).
- **Names** — `Zombie`, or `Crawler` when the bounding-box height is under
  46 units. (Solo Zombies has no other human players; hostiles are red.)
- **Distance Text** — distance in metres below each box.
- **Snaplines** — optional line from the bottom-centre of the screen.
- **Radar** — custom top-right circular radar (1500-unit range) showing every
  live zombie relative to the camera; player marker at the centre.
- **Custom Crosshair** — green centre cross; works even with ESP disabled.
- **Aimbot FOV Circle** — draw the aimbot cone ring around the crosshair.
- **Fullbright** — console `r_fullbright 1/0` (verified live: scene fully lit).
- **Disable Fog** — writes the `r_fog` dvar (0 off, restores base 1) via the
  runtime dvar resolver (previous `r_fog_disable` console command was not a
  real dvar and was removed).
- **Max ESP distance** — 4–100 m (default 50 m).
- The full requested feature checklist (what is done, feasible next, or needs
  more engine research — chams, skeleton, pickups ESP, rapid fire, etc.) is in
  `docs/feature-plan.md`.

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
- **Verified memory-backed actions** (Collection Edition build, resolved by
  byte-pattern scans at runtime):
  - **Points** — pointer variable `0x028C4FE0` → player data `+0xA0`; read,
    add and set verified live (HUD immediately showed the written value).
  - **Teleport** — player origin vector at `0x01C08B64`; save/apply and manual
    coordinates verified live.
  - **Unlimited Ammo / Magazine Size** — 5-byte hook at `0x00697A0E`
    (trampoline) over the engine's ammo clamp; while enabled every shot leaves
    the clip at the configured Magazine Size. Turning it off restores normal
    consumption.
  - **Zombie entity controls** — live entity array `0x01A796F8` with count
    `0x01C0314C`; Kill All calls engine `G_Damage` (`0x005405C0`) with the
    player as attacker and lethal damage (verified: health 150 → -999,
    points/kills credited, round advanced), Weaken sets health and max health
    to 1, Freeze pins `+0x18`/`+0x11C` origins every frame.
  - **Zombie multipliers** — health: per-frame per-entity baseline tracker
    writing scaled max/current health (`+0x184`/`+0x188`); damage: 8-byte
    prologue hook on `G_Damage` to a C handler that scales player→ET_ACTOR
    hits (pattern `83 EC 10 57 8B 7C 24 18 80 BF 57 01 00 00 00 0F 84`,
    trampoline at a near allocation).
  - **Perks** — engine client perk words at `client + 0x4FC` / `client +
    0x1B64` (client pointer at player entity `+0x13C`), Juggernog max health
    160, Deadshot client flag bit 12; verified live.
- **Power-Up Actions** (v0.3.0): Nuke (Kill All + 400 pts), Max Ammo
  (`give ammo`) and Insta-Kill (30 s, damage x100 through the G_Damage hook)
  are rows in the Zombies tab. They apply the effects directly; spawning an
  actual pickup entity is still unimplemented.
- **Super Jump** (v0.4.0): `JumpBoost` module; the engine overwrites
  velocity from its own movement state within a frame, so the boost is a
  one-shot origin-Z impulse (verified live: 3x gave a 189-unit rise and the
  log `Super jump: launch vz=213, origin z 90.5 -> 240.5 (+150, 3.00x)`).
  Velocity-based scaling was tried first and had no effect on the arc.
- **Camera** (v0.4.0): FOV and third-person camera verified live (see Camera
  Modifications above).
- **Movement scales & Group Zombies & triggerbot bursts** (v0.5.0): sprint /
  strafe / backpedal speed-scale dvars applied and read back; **Group Zombies
  Around Me** verified live (6 zombies moved to 72/96-unit ring); triggerbot
  burst count/gap verified live by fire-rate comparison (24 vs 12 taps in
  5 s).
- **Guide panel & diagnostics** (v0.6.0): the top-left guide panel is driven
  by `[guide]` (`guide_enabled`, `guide_title`, `guide_text` with `|`-separated
  lines, `guide_status`, `guide_autoshot_ms`, capped at 60 snapshots per
  run). Pressing `-` saves `shot_<timestamp>.bmp` plus a same-frame
  `shot_<timestamp>_state.txt` in
  `~/.local/state/blackops-zombies-manager/screenshots/` containing the
  config summary, live dvar read-backs, chams state/candidates, aimbot
  status, input state, world snapshot, per-zombie details and a ~3 s
  per-frame trace. **Chams** is experimental and shipped disabled: the
  runtime draw-count heuristic still learns prop textures (carpet strips,
  rope posts, sconces) instead of zombies; see `docs/offset-research.md`.
  **Shoot Through Walls** now works through a damage bridge (see Weapons
  tab above): the engine bullet-trace entry points are hooked to count
  shots, real hits are counted in the `G_Damage` hook, and blocked shots on
  a zombie under the crosshair are applied 120 ms later as direct
  `G_Damage` hits (100 per shot). Verified live: blocked shots at zombies
  behind walls/cover applied damage, zombie HP 150 → 50 after one hit,
  kills and points awarded normally.
- **Still not implemented** (stated in the menu, never guessed): arbitrary
  round-number writes, power-up entity spawning and stop-spawning. Next Round
  advances by finishing the current round instead. See
  `docs/offset-research.md`. The full menu, status reporting, toast feedback,
  hotkey capture and teleport slots always work.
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

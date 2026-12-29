# Changelog

All notable changes to this project are documented here. The format follows
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/) and the project uses
semantic versioning.

## [0.7.1] - 2026-12-29

### Fixed — visible menu cursor, stock frontend suppression, pause-menu takeover

- **Software cursor in menus**: while the BLACK OPS ZOMBIES lobby or the cheat
  menu is interactive, ImGui draws its own cursor arrow at the real mouse
  position (`io.MouseDrawCursor`). Fullscreen Black Ops hides the OS cursor and
  `ShowCursor`/`SetCursor` alone did not bring it back under Wine; the lobby and
  mod menu are now fully mouse-usable with a visible pointer.
- **Stock frontend suppressed**: while the lobby is on screen the back buffer is
  cleared to near-black every frame before the lobby is drawn, so no stock
  frontend frame (scene or stock menu pixels) survives underneath. Input is
  still consumed by the lobby.
- **Escape pause-menu takeover**: in a live match, **Esc** opens and closes the
  ImGui mod menu and is consumed before the engine sees it, so the stock pause
  menu no longer appears; opening still submits the `pause` command and closing
  resumes.
- **Diagnostics / test hooks**: `ZOMBIES_MANAGER_DIAG_BLANK_LOBBY=1` keeps
  suppression active but skips drawing the lobby (proves the stock frontend is
  gone); `ZOMBIES_MANAGER_NO_LOBBY=1` disables the ImGui lobby for native
  frontend experiments.
- Docs: cursor, Esc pause takeover and suppression notes in README and
  `docs/cheats-and-hotkeys.md`.

## [0.7.0] - 2026-12-29

### Added — In-game BLACK OPS ZOMBIES lobby, game modes, unofficial modding tools

- **In-game BLACK OPS ZOMBIES lobby**: the mod itself now replaces the stock
  frontend. The `blackops-zombies` starter only launches the game and injects
  the DLL (`zombies-manager --no-gui --menu`); everything after that is the
  mod. The full-screen lobby is styled after the original Zombies menu (ember
  /amber on near-black, grunge slashes, film grain, scanlines, a big
  distressed amber ZOMBIES wordmark, slanted amber selection bars) with the
  mod's own twists (pulsing MODDED LOBBY badge, map "mission card", corner
  brackets, parallelogram PLAY button).
  - 11 maps (Kino der Toten, Five, Dead Ops Arcade + all DLC), details panel
    with description, SQUAD, game-mode selector (LEFT/RIGHT arrows or click),
    PLAY (Enter / click / double-click a map), CHEAT MENU and QUIT GAME.
  - Frontend detection via the engine's `mapname` dvar ("frontend" vs map
    id): the lobby hides when a map starts and comes back automatically when
    the game returns to the frontend (Game Over / quit to menu). While the
    lobby is up it owns all input and the stock menu stays idle behind it.
  - Keyboard and mouse navigation; hover selection waits for real pointer
    movement so the initial Wine cursor position cannot steal selection.
- **Data-driven game modes**: `mode.ini` files in
  `~/.config/blackops-zombies-manager/modes/<id>/` are loaded at startup and
  appear in the lobby's mode selector.
  - Keys: `name`, `description`, `player_damage_mult`, `zombie_health_mult`,
    `hunger_interval_ms`, `hunger_damage`, `kill_heal`, `kill_reward`
    (`none|next_weapon|random_weapon`), `kill_reward_list`.
  - Runtime (engine `G_Damage` hook, player health reads/writes, kill counter,
    console `give`): player damage and zombie health multipliers, survival
    hunger ticks, per-kill healing and weapon rewards, on-screen mode status
    pill (mode name, HP, kills, last weapon).
  - Built-ins: **Standard Survival**, **One Shot** (damage x100), **Gun Game**
    (each kill gives the next weapon in the ladder, ending on the Ray Gun).
  - Shipped example mode: **DayZ Survival** (`modes/dayz-survival/mode.ini`):
    2.5x zombie health, hunger (-8 HP every 20 s), +18 HP and a random
    scavenged weapon per kill.
- **`zmtool` — unofficial modding CLI (C, installed to `~/.local/bin/zmtool`)**:
  - `init <id>` scaffolds a mode, `check` validates it, `list`, `install`,
    `remove` manage the modes folder.
  - FastFile tooling: `ff-info` (header + zlib payload size), `ff-unpack`
    (inflate a `.ff` to its raw zone payload), `ff-pack` (compress a payload
    back into a `.ff`). Verified on `zombie_theater.ff`: 48.8 MB `.ff` ->
    111,197,376-byte payload -> repacked `.ff` whose payload round-trips
    byte-identical.
- **Starter**: `blackops-zombies` script + "Black Ops Zombies" desktop entry
  launch the game into the in-game lobby (no launcher UI, no launcher-side
  map automation). The GTK manager and `--map` auto launches still work.
- **Docs**: new `docs/modding.md` (suite overview, `zmtool`, mode format,
  DayZ example, roadmap: zone payload reader -> GSC tooling -> zone patcher ->
  map tooling).

### Fixed

- Game mode / lobby: the lobby only appears when the game was started without
  a map; `--map` launches keep the old auto-map flow.

## [0.6.1] - 2026-12-29

### Added — Shoot Through Walls (working)

- **Shoot Through Walls** (Weapons tab, `[weapons] shoot_through_walls`) now
  actually works. The engine penetration dvars alone were proven useless
  (bullets still stop at walls even at the registered max with penetrating
  weapons), so the feature is implemented as a shot/damage bridge:
  - Both engine bullet-trace entry points (`0x7D3CD0` penetrating and
    `0x7D42F0` non-penetrating variant) are hooked with 9-byte jmp patches;
    the trampolines increment a shot counter and replay the overwritten
    instructions. The `G_Damage` hook counts real player → zombie hits.
  - Each frame `Cheats::tick_shoot_through_walls` compares the counters: a
    shot fired with the crosshair on a zombie (triggerbot angular test) that
    produced no real hit within 120 ms was stopped by world geometry, so the
    bullet's damage (100 per shot) is applied to that zombie directly through
    the engine `G_Damage` (mod 0, hitloc -1) — kills, points and round
    progression run normally. Real hits are never doubled; works for manual
    fire and triggerbot fire with any weapon.
  - Verified live: hooks installed at both addresses, 19+ ghost hits in
    ~45 s of auto-fire, a zombie's HP went 150 → 50 after one ghost hit,
    points/kills counted normally (1913 points mid-round).
  - The penetration dvars are additionally raised to their registered max
    (5) while the toggle is on.

## [0.6.0] - 2026-12-29

### Added — In-game guide panel, one-key diagnostics, tunable fixes

- **In-game guide panel** (top-left, `[guide]` config section):
  `guide_enabled`, `guide_title`, a `|`-separated multi-line `guide_text`, an
  optional live `guide_status` line (`STATUS zombies=… on_screen=…
  chams_tex=… pen=… menu=…`) and `guide_autoshot_ms` (auto snapshot every
  N ms, capped at 60 per run). The panel is hidden while the mod lobby is
  open. The manager config editor and the overlay share the same keys.
- **One-key diagnostics snapshot on `-`** (`screenshot` hotkey, default `-`;
  numpad minus also accepted): saves a backbuffer BMP plus a companion
  `_state.txt` captured from the same frame to
  `~/.local/state/blackops-zombies-manager/screenshots/`. The state dump
  contains the config summary, live dvar read-backs, chams learning state and
  candidates, aimbot status, input state (`rmb_msg`, `rmb_async`, XInput,
  foreground), the world/camera snapshot, every zombie's HP / distance /
  position / screen box, and a rolling ~3 s per-frame trace (yaw/pitch,
  right-mouse message state, aimbot active, target, foreground, zombie
  count). Log timestamps now include milliseconds.
- **Shoot Through Walls — dvar attempt did not work; implemented properly in
  0.6.1 (see below)**: writing `penetrationCount*` to 5 reads back live but
  does not let bullets pass walls.
- **Experimental Chams** (ESP tab, `[chams]`): `chams_enabled`, `chams_color`
  (8-colour palette), `chams_through_walls`. A D3D9
  `DrawIndexedPrimitive` hook learns character-atlas textures at runtime and
  renders flat-colour visible / hidden passes. **Not ready for release:
  disabled by default.** The current draw-count heuristic can still pick
  world props (carpet strips, railings); see `docs/offset-research.md` for the
  research data and the planned positional matcher.
- **Research/diagnostic switches** (environment variables, off by default):
  `ZOMBIES_MANAGER_DRAWLOG`, `ZOMBIES_MANAGER_DRAWCONST`,
  `ZOMBIES_MANAGER_DRAWSTATS`, `ZOMBIES_MANAGER_CENSUS`,
  `ZOMBIES_MANAGER_CHAMS_PROBE[_FILE]`. They write draw-call statistics and
  can paint candidate textures via a probe file; never active in normal play.

### Fixed

- **Aim Mode ADS Only**: the aimbot now gates on right-mouse
  press/release messages delivered to the game window instead of
  `GetAsyncKeyState`, which can stay stale under Wine, and ignores input when
  another application owns the foreground. Key/button release messages are
  forwarded to the game even while the mod lobby is open so opening the menu
  while holding a button can no longer leave ADS or movement stuck.
- **ADS + knife lobby gesture** requires the game window to own the
  foreground (no more accidental opens while using other apps).
- **Menu hotkeys**: auto-repeat is filtered from tracked key state (holding
  `-` produced repeated snapshots because Wine did not set the repeat bit).
- **Dvar resolver**: the worker-thread memory scan now pauses around
  map/restart console commands (`map`, `devmap`, `fast_restart`, `quick_restart`,
  `restart`) and aborts an in-progress scan, fixing a game freeze when the
  resolver was still retrying (missing `g_speed`) while a level loaded.
- **Super Jump / camera / input** behaviour unchanged from 0.5.0.

### Notes

- Controls audit: the earlier "gun aims down sights by itself" report was
  caused by the in-game Controls screen having `ATTACK` unbound and `TOGGLE
  ADS` bound to mouse 1; the README troubleshooting section now explains how
  to reset controls.

## [0.5.0] - 2026-12-28

### Added — Triggerbot burst control, Group Zombies, movement speed scales

- **Triggerbot burst control** (Aimbot tab + `[aimbot]`):
  - **Triggerbot burst shots** slider 1–10 (default 1) and **Triggerbot burst
    gap** slider 40–500 ms (default 90), persisted as `triggerbot_burst` /
    `triggerbot_burst_gap_ms` in the overlay and manager config.
  - The delay/chance roll applies once per burst; subsequent taps continue
    while the crosshair stays on a zombie, separated by the burst gap. After
    the last tap the original 90 ms pause separates bursts; burst = 1 keeps
    the previous single-tap behavior exactly.
  - Verified live with always-on aimbot + triggerbot (`+attack` console
    submissions counted over a 5 s window): burst = 1 → **24 taps**;
    burst = 3 with gap 400 ms → **12 taps** (2.0× slower as expected).
- **Group Zombies Around Me** (Teleport tab row, implemented
  `MemoryCheats::teleport_zombies_to_player` which was previously a stub):
  moves every living ET_ACTOR onto a ring 72–96 units around the player,
  writing the same origin (`+0x18`) and interpolated origin (`+0x11C`) that
  Freeze Zombies pins, with z = player z − 2.5.
  - Verified live via menu click-through: 6 zombies moved from 285–730 units
    away to exactly 72 / 96 units from the player; log
    `Group zombies: moved 6 zombie(s) around the player`, toast
    `Grouped 6 zombie(s) around you`.
- **Movement speed scale sliders** (Player tab + `[player]`):
  - **Sprint speed scale** 1.0–3.0 (`player_sprintSpeedScale`, base 1.5),
    **Strafe speed scale** 0.5–1.5 (`player_strafeSpeedScale`, base 0.8),
    **Backpedal speed scale** 0.5–1.5 (`player_backSpeedScale`, base 0.7).
  - Dvar values verified live: 2.25 / 1.10 / 1.20 applied (`DvarTunables`
    log shows base `sprint=1.50 back=0.70 strafe=0.80`), defaults restored.
    The isolated in-game speed effect was not conclusively measured: a
    1.2 s Shift+W walk covered 194.7 units at sprint scale 2.25 and 241.3 at
    1.5 (both near base walk speed; direction/obstacles/aimbot steering
    varied between runs), so this is documented as value-verified only.

### Changed

- `DvarTunables` now resolves 16 dvars (adds the three movement scales) and
  its resolved log line includes `sprint= back= strafe=`.
- Overlay/manager config, menu sliders, tests, README, feature plan, cheat
  reference and offset notes updated. Triggerbot `Burst control` [next] and
  movement-scale rows moved to [done] in `docs/feature-plan.md`.
- Version bumped to v0.5.0.

### Verified

- Clean build (`make clean && make all`, zero warnings), 14/14 C unit tests
  (new keys + defaults + round-trip), `./scripts/run-tests.sh`, zero Python
  under `src/scripts/tests`.
- Live launch→gameplay 66 s / 63 s with tunables enabled; clean relaunch
  68 s; normal config restored and a fresh Kino session left running for the
  user.

[0.5.0]: https://github.com/CodyEdwin/blackops-zombies-manager/releases/tag/v0.5.0

## [0.4.0] - 2026-12-28

### Added — Camera tab, Super Jump, Melee Width

- **New Camera tab** (main list index 6, header "Camera Modifications") backed
  by `DvarTunables`:
  - **Third Person Camera** toggle (`cg_thirdPerson`, base 0) and
    **Third-person range** slider 60–300 (`cg_thirdPersonRange`, base 120).
    Verified live: the view switches to the character from behind; range 90
    and 220 visibly changed the distance; both restore to base when toggled
    off. Clicking the toggle in the menu flipped `camera_third_person` and the
    live dvar 1 → 0 → 1.
  - **Field of view (cg_fov, default 65)** slider 55–120°. Verified live at
    100° (visibly wider view, dvar read-back 100.0000) and restored to 65.
  - Persisted in the new `[camera]` section (`camera_fov`,
    `camera_third_person`, `camera_third_person_range`) in both the overlay
    and the manager config (parse/serialize + unit tests).
- **Super Jump** — new module `src/modmenu/jump_boost.{hpp,cpp}`
  (`JumpBoost`), owned by `GameBridge`:
  - Player tab toggle **Super Jump** + **Jump strength multiplier** slider
    1.0–4.0x (default 2.0x), persisted as `player_super_jump` /
    `player_jump_mult` in `[player]`.
  - The local playerState layout was verified live (`0x01C08B40`: origin at
    `+0x24`, velocity at `+0x30`). Writing velocity was overwritten by the
    engine within a frame (no effect on the jump arc), while writing origin Z
    mid-jump sticks — so `JumpBoost` adds a one-shot origin-Z impulse of
    `(mult - 1) × 75` units at jump takeoff, gated on a 3-frame steady-ground
    streak so spawn/map load cannot trigger it.
  - Verified live at 3.0x: log `Super jump: launch vz=213, origin z 90.5 ->
    240.5 (+150, 3.00x)` and a measured jump rise of **189 units**
    (start z 80.1 → 269.0) versus the natural ~65–76 units. Clicking the
    Super Jump row in the Player tab toggled `player_super_jump` 1 → 0 → 1.
- **Melee width multiplier** slider 1.0–5.0x in the Player tab
  (`player_melee_width_mult`, `[player]`), scaling `player_meleeWidth`
  (base 10); 2.5x verified live as 25.0000 in memory.

### Fixed — game startup / map-load hang with dvar tunables enabled

- **Root cause:** `DvarTunables` scanned all committed writable memory
  synchronously inside the Present hook (≈1 s per attempt, retried every
  3 s). Adding the camera/melee-width dvars meant one dvar (`g_speed`) was
  still unresolved during the frontend/map load, so the scans kept firing
  through startup; one attempt during map load blocked the render thread for
  about 1m38s. Result: starts that used to take ~40–60 s hung for 3+ minutes
  whenever a tunable was enabled.
- **Fix:** resolution (name pattern scan + validated memory scan) now runs on
  a detached worker thread started lazily from `apply()`; `apply()` never
  blocks and simply returns until the worker publishes the resolved table via
  an atomic flag. The worker retries every 2 s (up to 150 attempts), logs
  `Tunables: waiting for N dvar(s): ...` when incomplete (so pending dvars
  are visible in the log) and then the usual `Tunables: dvars resolved (...)`
  line. Also relaxed struct validation: the `+0x14` field is a flag byte the
  engine can set to 1 (observed on `cg_fov`), so only its upper three bytes
  are required to be zero.
- **Verified live:** with camera (FOV 100, third person 220) + super jump 3x +
  melee width 2.5x enabled, launch→gameplay took **65 s** (launch 21:08:20,
  auto map 21:08:39, gameplay 21:09:19) and the dvars resolved during map
  start (`waiting for 1 dvar(s): g_speed` → resolved); the same config
  previously took 3+ minutes and timed out. Default-config clean relaunch:
  63 s.

### Changed

- Main lobby list now has 11 entries (Camera Menu inserted after Teleport
  Menu); Aimbot/ESP/Hotkeys/Settings shifted to indices 7–10.
- Player/Camera slider labels shortened so they fit the 800x600 panel.
- Version bumped to v0.4.0. Docs, feature plan, cheat reference and offset
  research updated; added `docs/images/camera-tab.png` and
  `docs/images/third-person.png`.

### Verified

- Clean build (`make clean && make all`, zero warnings), 14/14 C unit tests
  (including new config keys/round-trip), `./scripts/run-tests.sh`, zero
  Python under `src/scripts/tests`.
- Live on the Collection Edition build: camera dvars + visuals, menu Camera
  tab and Third Person toggle click-through (config + dvar flip), Player tab
  Super Jump toggle click-through, Super Jump 3x rise measurement, startup
  timing with tunables enabled, default config restored afterwards.

[0.4.0]: https://github.com/CodyEdwin/blackops-zombies-manager/releases/tag/v0.4.0

## [0.3.0] - 2026-12-28

### Added — modular `DvarTunables` module and Power-Up Actions

- **New module `src/modmenu/dvar_tunables.{hpp,cpp}`** (`DvarTunables`
  class): the runtime dvar resolver and all tunable writes now live in their
  own self-contained module instead of `memory_cheats.cpp`. `GameBridge` owns
  the instance and exposes `tunables()`, `set_speed_multiplier()` and
  `apply_dvar_tunables()`; `MemoryCheats` is back to memory cheats and hooks
  only. `g_speed` is now resolved through the same resolver (name pointer
  scan, type 5 int, base 190) instead of a per-feature pointer-variable
  pattern.
  - Verified live after the refactor: the resolver logs
    `Tunables: dvars resolved (speed=190 melee=64.0 bayonet=85.0 fall=128/350 kick=0.20 fog=1)`
    after startup retries; applied values read back: `g_speed=475` (2.5x,
    player moved 262.7 units in 1.2 s), `player_sprintUnlimited=1`,
    `player_meleeRange=128` / `player_bayonetRange=170` (2x),
    `bg_fallDamageMin/MaxHeight=100000`, `bg_viewKickScale=0.0`,
    `anim_disableWeaponSway=1`, `r_fog=0`.
- **Zombies tab: Power-Up Actions** (each is its own row; Insta-Kill is a
  toggle):
  - **Nuke: Kill All + 400 Points** — kills every living zombie through the
    verified `G_Damage` path and adds 400 points to the verified points
    field.
  - **Max Ammo (give ammo)** — submits the console `give ammo` refill.
  - **Insta-Kill (30 s, damage x100)** toggle — while active (30 s countdown,
    auto-expires and logs) the damage multiplier fed to the `G_Damage` hook
    is raised to at least 100x; clicking again ends it early. The row label
    shows `(ACTIVE, click to end)` while running.
  - These apply the power-up effect directly rather than spawning a pickup
    entity; actual power-up entity spawning and stop-spawning remain
    unimplemented and are noted in the menu.
- Zombies tab notes updated to explain the power-up actions.

### Verified / limitations

- Dvar module refactor, g_speed resolution, all tunable values and the 2.5x
  speed effect were verified live (above).
- The three Power-Up rows were not clicked live in this pass because the game
  session was in use; they compose already-verified primitives (`G_Damage`
  Kill All + points write, console `give ammo`, damage hook multiplier).
- Clean build (`make clean && make all`, zero warnings), 14/14 C unit tests
  and `./scripts/run-tests.sh` pass.

### Changed

- Version bumped to v0.3.0.

[0.3.0]: https://github.com/CodyEdwin/blackops-zombies-manager/releases/tag/v0.3.0

## [0.2.1] - 2026-12-28

### Added — player tunables (each with its own toggle/slider)

- **Player tab** new toggles/sliders, all persisted in `[player]` and saved
  surgically on change:
  - **Infinite Sprint** toggle → `player_sprintUnlimited` (0/1).
  - **No Fall Damage** toggle → sets `bg_fallDamageMinHeight` and
    `bg_fallDamageMaxHeight` to 100000 (restores the captured 128 / 350).
  - **No Recoil** toggle → `bg_viewKickScale` 0.0 (restores 0.20).
  - **No Weapon Sway** toggle → `anim_disableWeaponSway` 1 (restores 0).
  - **Melee range multiplier** slider 1.0x–5.0x → scales `player_meleeRange`
    (64) and `player_bayonetRange` (85).
  - **Player speed multiplier** slider from v0.2.0 stays (`g_speed`).
- **Teleport tab**: new **Teleport To Nearest Zombie** row — finds the closest
  live ET_ACTOR from the entity array and writes the player origin 32 units
  toward the player from its feet (uses the verified position write path).
- **Runtime dvar resolver** (`memory_cheats.cpp`): locates `dvar_t` structs by
  finding the dvar name string in the module and scanning writable memory for
  a pointer to it, validating name/default/hash/type/value fields. Resolved
  once lazily on first use and logged:
  `Tunables: dvars resolved (melee=64.0 bayonet=85.0 fall=128/350 kick=0.20 fog=1)`.
  Every frame the live dvar value is compared with the desired target and
  rewritten if different, so resets during map load are re-applied; turning a
  toggle off restores the captured base value.
- **Disable Fog** now writes the `r_fog` dvar directly (0 = off, base 1);
  the previous `r_fog_disable` console command was not a registered dvar and
  has been removed. Fullbright remains the verified console command.
- Verified live dvar values after enabling: `player_sprintUnlimited=1`,
  `player_meleeRange=192`, `player_bayonetRange=255`,
  `bg_fallDamageMinHeight/MaxHeight=100000`, `bg_viewKickScale=0.0`,
  `anim_disableWeaponSway=1`, `r_fog=0`; defaults restored on reset.
- Manager config struct/serialization/tests extended for the new `[player]`
  keys.

### Researched — super jump

- Located and live-tested `jump_height` (float 39.0) and `bg_gravity`
  (float 800.0): writing `jump_height` 117 or 500, or `bg_gravity` 280, left
  the measured jump rise at ~39–40 units (the player jump reads a cached or
  different value). No super-jump toggle was shipped; it is tracked in
  `docs/feature-plan.md` as research (needs a movement/jump code hook).

### Changed

- Version bumped to v0.2.1.

[0.2.1]: https://github.com/CodyEdwin/blackops-zombies-manager/releases/tag/v0.2.1

## [0.2.0] - 2026-12-28

### Added — ESP / aimbot suite expansion, triggerbot, speed hack, fullbright

- **ESP / Visuals** (`ESP` tab): new **Names** (`Zombie`, or `Crawler` when the
  bounding-box height is under 46 units), **Health Bars** (vertical bar beside
  each box), **Radar** (custom top-right circular radar showing all live
  zombies within 1500 units relative to the camera), **Custom Crosshair**
  (green centre cross, works with ESP off), and an **Aimbot FOV Circle**
  toggle. Existing boxes, health text, distance, snaplines and max ESP
  distance remain. All new options persist in `[esp]`.
- **Fullbright** and **Disable Fog** toggles in the ESP tab submit
  `r_fullbright 1/0` and `r_fog_disable 1/0` + `r_fog 0/1` through the Cbuf
  bridge whenever the setting changes. Verified live: the game scene renders
  fully lit with fog disabled.
- **Aimbot** (`Aimbot` tab):
  - **Target Priority** cycles Crosshair / Nearest / Lowest Health.
  - **Lead prediction** slider (0–250 ms): `world.cpp` now tracks each
    zombie's feet velocity from the previous frame; the aim point is advanced
    by `velocity × lead`.
  - **Humanisation jitter** slider (0–5°): random yaw/pitch offset refreshed
    every 90–170 ms so locks are not perfectly robotic.
  - **Triggerbot** toggle plus **delay** (0–300 ms) and **chance** (1–100%)
    sliders: when the crosshair rests on a zombie (angular body-width
    tolerance) it taps fire via the console bridge (`+attack` / `-attack`,
    70 ms hold, 90 ms cooldown). Verified live with no mouse buttons held:
    zombies took damage and died; combined with ADS aimbot it dropped a zombie
    from 150 → 75 HP while locked.
- **Player speed multiplier** (Player tab, 1.0x–3.0x): writes the engine's
  `g_speed` dvar (pattern `8B 0D 10 18 C0 01 F3 0F 2A 49 18` → pointer
  variable `0x01C01810`, int value at dvar `+0x18`, base captured live as
  190). Verified live at 2.5x: dvar value 475 and faster movement measured
  from the player origin. Persisted in new `[player] player_speed_mult`.
- **`docs/feature-plan.md`**: full requested feature catalogue with status
  for each item — done, next (feasible with existing offsets/dvars), research
  (needs engine structures) and n/a in solo offline.
- New overlay/aimbot config fields (`aimbot_target_mode`, `aimbot_lead_ms`,
  `aimbot_jitter`, `triggerbot_enabled`, `triggerbot_delay_ms`,
  `triggerbot_chance`, `esp_health_bars`, `esp_names`, `esp_radar`,
  `esp_crosshair`, `esp_fov_circle`, `esp_fullbright`, `esp_nofog`,
  `[player] player_speed_mult`) are parsed/serialized by the overlay, saved
  surgically and round-tripped by the manager (new tests in
  `tests/test_manager_core.c`).

### Changed

- Version bumped to v0.2.0.

[0.2.0]: https://github.com/CodyEdwin/blackops-zombies-manager/releases/tag/v0.2.0

## [0.1.7] - 2026-12-28

### Added — zombie health and damage multipliers

- **Zombie health multiplier** slider in the Zombies tab (1.0x–10.0x, default
  1.0x). A per-frame tuner tracks every living ET_ACTOR zombie by entity
  index with its unscaled base max health and writes
  `round(base * multiplier)` to max health, scaling current health
  proportionally (new spawns are picked up automatically; late same-round
  spawns and next-round zombies are scaled too). Weaken Zombies' manual 1 HP
  is left alone until that zombie dies or its health is changed again.
  Verified live: 2.93x → all round-1 zombies spawned/rescaled to 440/440 max
  health (150 × 2.93), including new zombies.
- **Zombie damage multiplier** slider (1.0x–100.0x, default 1.0x): your
  weapon-style hits on zombies are scaled through an in-process hook on
  `G_Damage` (`0x005405C0`). The hook copies the original 8-byte prologue to
  a near trampoline and redirects the entry to a C function that only scales
  hits where the victim is an ET_ACTOR entity, the attacker is the player
  entity and damage is ≤ 50,000,000 (so Kill All and incoming zombie damage
  are untouched). Verified live at 8.60x: log `zombie hit 14 -> 120 (8.60x)`
  and the zombie's health dropped accordingly; subsequent Next Round test at
  2.93x health worked (440 → 733 base health, 250 × 2.93).
- Both values persist in a new `[zombies]` section of `config.ini`
  (`zombie_health_multiplier`, `zombie_damage_multiplier`), saved surgically
  by the overlay and round-tripped by the manager.
- Zombies tab now shows the two sliders; the label clipping and order were
  checked against the live overlay. The note now only lists power-up spawning
  and stop-spawning as not implemented.

### Changed

- Version bumped to v0.1.7.

[0.1.7]: https://github.com/CodyEdwin/blackops-zombies-manager/releases/tag/v0.1.7

## [0.1.6] - 2026-12-28

### Added — working perks and a reliable Next Round flow

- **Perks now work** in the Perks tab: Grant All Perks, the eight individual
  perk rows (showing `(ON)` from live state) and **Remove All Perks**. The
  overlay writes the same client perk bits the engine's own `setperk` script
  method uses (`client + 0x4FC` and `client + 0x1B64`, two bits per perk from the
  runtime specialty table at `0xbdf2cc`), plus the side effects of the script
  `give_perk` that live in engine state: Juggernog sets max health to 160
  (entity `+0x184/+0x188` and client `+0x1AC0`) and Deadshot sets client flag
  bit 12 (`client + 0xE4`). Verified live: all eight bits written, health
  100 → 160, flags `0x1000`, all `(ON)` in the menu, and perks cleared back to
  0 / health 100 after Remove All Perks.
- **In-game perk badges**: while the lobby is closed, a compact colour-coded
  badge row (`JUG SPD QR DT STA PHD MK DS`) is drawn at the bottom-left from
  the live perk bits so granted perks stay visible during play. (The
  script-driven HUD icons and solo Quick Revive lives depend on the GSC
  `give_perk` path and are not created by this route; noted in the menu.)
- **Next Round** (Round tab + F8) now reliably finishes the current round:
  it kills every living zombie with engine damage and keeps clearing
  same-round late spawns until the following round's zombies appear (max
  health strictly increases per round), then stops. Verified live on Kino der
  Toten: round 1 base HP 150 → next round 250 HP zombies left alive; log
  `next round started (zombie base health 150 -> 250)`.
- The Round tab shows the current number of living zombies. Arbitrary
  "Set Round To Value" was removed: `level.round_number` lives in the
  map-dependent GSC VM heap (addresses differed between Kino and Ascension and
  were reused after restarts), so no fixed address is safe to overwrite.

### Fixed — Kill All Zombies now really kills

- **Kill All Zombies** (and Next Round) deals lethal damage through the
  engine's own **G_Damage** (`0x005405C0`, resolved by pattern
  `83 EC 10 57 8B 7C 24 18 80 BF 57 01 00 00 00 0F 84`). The previous v0.1.5
  implementation only zeroed the `+0x184` health field; zombies stayed alive
  in the AI/round accounting, kept attacking the player and blocked round
  advancement. With G_Damage the normal damage pipeline runs: victim health
  drops to `-999`, death events fire, the kill count/points update and the
  round ends cleanly. Verified live via F7: one press killed 6 zombies
  (health 150 → −999, points 500 → 800) and round 2 started with 250 HP
  zombies; via the paused Zombies menu: 4 zombies killed with health → −999
  and the remaining same-round spawns were then cleared by the Next Round
  state machine before round 2 appeared.
- Note: passing `mod = -1` makes G_Damage drop the hit; `mod = 0` is required
  and is now used.

### Changed

- `Cheats::next_round()` no longer writes a round counter; `round_supported()`
  reflects the verified Kill All / G_Damage path.
- Docs corrected: v0.1.5's Kill All entry described zeroing health as
  "working"; that was superseded by the real G_Damage kill in v0.1.6.
- Version bumped to v0.1.6.

[0.1.6]: https://github.com/CodyEdwin/blackops-zombies-manager/releases/tag/v0.1.6

## [0.1.5] - 2026-12-28

### Added — verified memory cheats and longer-range weapon controls

- **Refill Ammo Now** sits at the top of the Weapons menu (console `give ammo`,
  refills clip and reserve) together with the new **Unlimited Ammo** toggle
  and **Magazine Size** slider (20–999, default 420).
- **Unlimited Ammo** hooks the engine ammo clamp at `0x00697A0E` through a
  near trampoline; while enabled every shot leaves the clip at Magazine Size,
  and switching it off restores normal ammo. Persisted in a new `[weapons]`
  section of `config.ini` (round-tripped by the manager).
- **Kill All Zombies** (initially implemented by zeroing the `+0x184` health
  field of every alive ET_ACTOR entity; superseded in v0.1.6 by real
  G_Damage kills because zeroed-health zombies stayed active) and **Weaken
  Zombies To 1 HP** now work through the live entity array (`0x01A796F8`,
  count `0x01C0314C`) and replace the old dimmed placeholder rows.
- **Freeze Zombies** now captures each alive zombie's feet position and pins
  both the origin (`+0x18`) and interpolated origin (`+0x11C`) every frame
  while enabled.
- **Points** read/add/set and **Teleport** save/apply/manual coordinates use
  pattern-resolved memory paths (`0x028C4FE0` → player data `+0xA0`;
  `0x01C08B64` origin vector) with HUD-verified writes.
- New `memory_cheats` module centralises the verified memory actions and
  logs each resolved address at startup.

### Fixed — aimbot head target

- Aimbot now aims at the visible head centre, **68% of the bounding-box
  height** (46% for chest), instead of a fixed `+64` offset that landed on the
  padded top edge of the box and missed most shots. The fraction scales
  automatically for crouched/crawling zombies; live ADS locks registered hits
  and kills with the new target point.
- Opening a submenu now always resets its scroll offset to the top, so the
  first click lands on the top row instead of a stale scrolled position.

### Changed

- Removed the disabled health/damage multiplier sliders and the "Stop
  Spawning" placeholder from the Zombies tab; notes now describe only what
  is implemented, and features without verified offsets (round counter,
  perks, power-ups) remain honestly marked unavailable.
- Version bumped to v0.1.5.

[0.1.5]: https://github.com/CodyEdwin/blackops-zombies-manager/releases/tag/v0.1.5

## [0.1.4] - 2026-12-28

### Added — Aimbot + ESP and DLC maps

- **Full DLC map support**: the game installation was upgraded to the full
  Collection Edition data (updated `BlackOps.exe`, complete `zone/` tree with
  every DLC zombie zone + English localization, and all `main/iw_*.iwd`
  archives). The manager now detects all eight DLC maps; Call of the Dead
  uses its retail zone name `zombie_coast.ff` (id `zombie_coast`) and
  `*_patch.ff` overlay zones are ignored instead of showing up as fake maps.
  Ascension (`zombie_cosmodrome`) was loaded and played live to verify.
- **New Aimbot Menu** (Player list now has 10 entries): Enable toggle, Aim
  Mode `ADS Only` (LT / right mouse) or `Always On`, target bone `Head` or
  `Chest`, FOV half-angle (2–90°), max distance and smoothing sliders.
  Selection filters alive ET_ACTOR zombies by distance and picks the smallest
  angular distance to the crosshair; the camera is smoothly steered through
  an in-process override hook at the engine's per-frame camera setup block
  (`0x0079413C`, pattern-resolved, unique on the Collection Edition build).
  Verified live: 0.00° angular error on the target while ADS is held, idle
  camera untouched when ADS is released, and shots hit/killed zombies while
  locked.
- **New ESP / Visuals Menu**: Enable, Boxes, Health Text, Distance Text,
  Snaplines and Max ESP distance. Red boxes/labels are projected through the
  live refdef camera basis and drawn even while playing with the lobby
  closed; a red FOV ring shows the aimbot capture cone. Verified live against
  visible zombies in Kino der Toten.
- **World snapshot module** (`world.cpp`): pattern-resolved `g_entities`
  (`0x01A796F8`), entity count (`0x01C0314C`), cgame pointer (`0x02FF5354` +
  refdef `0x8C100`) and camera basis/FOV/origin reads; safe bounds-checked
  entity walk; world-to-screen projection.
- **Config persistence**: new `[aimbot]` and `[esp]` sections in `config.ini`
  with prefixed keys (`aimbot_*`, `esp_*`), saved surgically by the overlay
  and round-tripped by the manager so manager saves never drop them.
  Defaults keep both features disabled until enabled in their menus.

### Changed

- Console bridge now resolves `Cbuf_AddText` on the Collection Edition build
  at `0x0049B930` with a new unique pattern, keeping the legacy 2010 pattern
  as a fallback.
- Version bumped to v0.1.4.

### Fixed

- DLC maps failed with missing image/script errors when only zone files were
  copied; the complete Collection Edition `main/iw_*.iwd` and executable set
  resolves those dependencies.
- Map scanner no longer lists `zombie_*_patch.ff` files as standalone maps.

[0.1.4]: https://github.com/CodyEdwin/blackops-zombies-manager/releases/tag/v0.1.4

## [0.1.3] - 2026-12-28

### Changed — complete visual match to the EnCoReV8 lobby reference

- Rebuilt the in-game lobby around measurements from the reference capture
  (640x360 is exactly 1/2.5 of 1600x900): 397px panel width, 230px right
  margin, 65px from the top, panel running to the bottom edge, 95px red header
  bar, 37px row pitch and centered labels.
- Palette sampled from the capture: flat `#AD0405` header, selection bar
  `#AD0405` at 62% alpha with pure-white text, near-black translucent panel
  (opacity 0.82), idle rows at ~42% white; square corners, no borders,
  scrollbar on the main list or footer hints.
- Bundled **Alegreya Sans** Regular + Bold (SIL OFL 1.1, `assets/fonts/`)
  and embedded them into `zombies_modmenu.dll` as Win32 RCDATA resources
  (`src/modmenu/modmenu.rc`, `windres`). Title 28px bold, rows 24px, form
  controls 17px at 900p, scaled by desktop height. Fallback chain: Wine
  Tahoma, JetBrains Mono Nerd Font, system fonts.
- Every submenu now uses the same red header and centered clickable rows:
  Player Modifications, Weapons Menu, Zombie Modifications, Round
  Modifications, Perk Modifications, Teleport Menu, Hotkeys, Settings, plus a
  Back row. Clicking a weapon row gives that weapon immediately (base and
  `(Upgraded)` entries alike).
- Numeric fields, combos, sliders, quick console and the hotkey table moved
  into compact indented blocks using the embedded small font with balanced
  left/right margins; hotkey descriptions wrap inside the action column.
- The main list always opens on **Player Menu**; hover selection waits 250ms
  after opening and for actual pointer movement so Wine's centred cursor
  cannot steal the selection.

### Fixed

- Escape now goes back exactly one level: inside a submenu it returns to the
  main list; on the main list it closes the lobby. Previously one Escape from
  a submenu closed the whole lobby.
- Stale input state is cleared when the lobby opens (`ImGuiIO::ClearInputKeys`)
  so a key released while the lobby was closed can no longer trigger or close
  the menu on the first frame after reopening.
- Embedded font lookup resolves the DLL module (`GetModuleHandleEx` with
  `FROM_ADDRESS`) instead of the game EXE, fixing the silent fallback to
  Tahoma.

[0.1.3]: https://github.com/CodyEdwin/blackops-zombies-manager/releases/tag/v0.1.3

## [0.1.2] - 2026-12-28

### Added

- **Controller-driven modded lobby** in the EnCoReV8 / classic BO1 mod-menu
  style: right-side translucent panel, red header bar, centered menu list with
  a red selection bar, and category submenus.
- **Open/close gesture:** aim down sights + knife — on Xbox controller hold
  **LT and click the right stick (R3)**; on keyboard/mouse hold **right mouse
  and press V** (matching BO1's default binds).
- **Controller navigation:** D-pad moves the selection / focuses controls,
  **A** selects, **B** goes back (closes from the main list), **LB/RB** changes
  category; the game **pauses** while the lobby is open and resumes on close.
- **Upgraded (Pack-a-Punch) weapons are now listed directly in the Weapons
  menu** alongside base weapons, with corrected BO1 script ids
  (`rottweil72_zm` Olympia, `ithaca_zm` Stakeout, `zombie_cymbal_monkey`
  Monkey Bomb, `m16_gl_upgraded_zm` upgraded M16, etc.).
- New default overlay theme **Red Dot (classic lobby)** with neutral grey
  translucent panel, red header/selection and white monospaced text.

### Changed

- Overlay opacity default lowered to 0.82 for the translucent lobby look.
- Opening the lobby pauses solo gameplay via the engine `pause` command;
  closing resumes it.

[0.1.2]: https://github.com/CodyEdwin/blackops-zombies-manager/releases/tag/v0.1.2

## [0.1.1] - 2026-12-28

### Changed

- Default mod-menu toggle hotkey is now `+` instead of `Insert`. The binding
  matches both the main-row `+` key (Shift+`=`) and the numpad `+` key.
- Hotkey parser now accepts `+`/`Plus` and numpad-plus names; in-game Close
  button and manager hints show the live configured toggle binding instead of
  a hard-coded key name.
- Updated default configuration and documentation references for the new
  toggle key.

[0.1.1]: https://github.com/CodyEdwin/blackops-zombies-manager/releases/tag/v0.1.1

## [0.1.0] - 2026-12-27

### Added

- Native GTK 3 **Black Ops Zombies Manager** (C) with map cards for Kino der
  Toten, Five and Dead Ops Arcade, DLC map detection, launch options, hotkey
  reference, settings, logs and CLI modes (`--version`, `--list-maps`,
  `--print-command`, `--no-gui`), styled with JetBrains Mono Nerd Font.
- 32-bit Windows **injector** helper (C) that waits for `BlackOps.exe` under
  the same Wine prefix and injects the overlay DLL with verification.
- 32-bit Windows **mod menu overlay** (C++ / Dear ImGui) using an IAT
  `Direct3DCreate9` hook, `IDirect3DDevice9` and `IDirect3DSwapChain9`
  Present/Reset vtable hooks, with tabs for Player, Weapons, Zombies, Round,
  Perks, Teleport, Hotkeys and Settings/About.
- Pattern-resolved `Cbuf_AddText` console bridge (`0x50e650`, offset
  `0x10e650`) enabling in-game console cheats (`god`, `noclip`, `give`,
  `give ammo`, `notarget`, `fast_restart`, `map <id>`) without synthetic
  keyboard input.
- Automatic direct map launches: launcher sets
  `ZOMBIES_MANAGER_START_MAP`, overlay dismisses the intro and submits
  `map <id>` after the frontend loads.
- Modular cheat registry with configurable hotkeys (click-to-capture, conflict
  indicators, filter, reset), INI persistence, toast notifications, console
  quick-command field and clearly reported memory-cheat availability.
- Wine compatibility fixes applied by the launcher:
  - disable ADS depth-of-field/motion blur (`r_dof_enable=0`,
    `r_blur_allowed=0`, `r_motionblur_enable=0`);
  - force native Microsoft XACT/XAudio2/X3DAudio/XAPOFX DLLs via
    `WINEDLLOVERRIDES` to fix silent gun/footstep sound effects;
  - remove stale `__BlackOps` crash marker to skip the safe-mode dialog.
- Documentation: README, original external process-memory reader plan,
  architecture, cheats/hotkeys reference, build/run/install guide and verified
  offset/function research notes.
- Build/packaging scripts, desktop entry, icon, install/uninstall scripts,
  headless CLI smoke checks and C unit tests for manager core.
- Public GitHub repository and tagged release.

[0.1.0]: https://github.com/CodyEdwin/blackops-zombies-manager/releases/tag/v0.1.0

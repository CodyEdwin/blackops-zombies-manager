# Offset and Function Research Notes

This file records what has been **verified** against the tested executable and
how to extend the memory-backed cheats safely. No offsets are guessed: any
field without a verified path is reported as `Unavailable` in the overlay.

## Target build

- Executable: `BlackOps.exe`, PE32 (i386), image base `0x00400000`, entry
  `0x00560b88`, size of image `0x041b1000` (read with `objdump -p`).
- Game files: base Zombies zone files present in `zone/Common`:
  - `zombie_theater.ff` (Kino der Toten)
  - `zombie_pentagon.ff` (Five)
  - `zombietron.ff` (Dead Ops Arcade)
  - `common_zombie.ff`
- DLC maps are not installed in this install; the manager detects them if
  their `.ff` files are placed in `zone/Common`.
- Process under Wine: `BlackOps.exe` (32-bit guest); `players/config.cfg` is
  written under the game directory.

## Verified engine entry points

### DirectX 9 hooks (injected DLL)

| Target | Evidence | How hooked |
|--------|----------|------------|
| `BlackOps.exe` import `Direct3DCreate9` (IAT entry `0x009964f0`) | `objdump -p BlackOps.exe`; runtime log `IAT hooked: Direct3DCreate9 at 009964f0` | IAT entry replaced by the overlay wrapper before the game calls it |
| `IDirect3D9::CreateDevice` (vtable index 16) | runtime log `Direct3DCreate9 hooked` / `Game created IDirect3DDevice9` | Private copy of `IDirect3D9` vtable swaps the CreateDevice slot |
| `IDirect3DDevice9::Reset` (vtable index 16) and `Present` (index 17) | runtime log `D3D9 device hooked: vtable=77f95c00 Present=... Reset=...` | Device vtable entries patched in place |
| `IDirect3DSwapChain9::Present` (vtable index 3) | Black Ops presents through the default swap chain: runtime log `SwapChain Present hook fired for the first time` | Default swap chain from `GetSwapChain(0)` patched in place |

The overlay renders through `IDirect3DSwapChain9::Present` (the path the game
actually uses). Both device and swap-chain entries are hooked because the
tested build uses the swap chain rather than `IDirect3DDevice9::Present`.

### Console command buffer: `Cbuf_AddText`

- **Address:** `0x0050e650` (module offset `0x0010e650`, image base
  `0x00400000`).
- **Calling convention:** cdecl, `void Cbuf_AddText(int localClientNum, const
  char *text)`; verified by disassembly around the string
  `Cbuf_AddText: overflow` at VA `0x00a262c8` (only reference in `.text`).
  Disassembly at `0x0050e650`: `push 0x35; call _chkstk; mov eax,[esp+0Ch];
  mov cl,[eax]; ...` — second argument is the text, first argument indexes the
  per-client command buffer (`clientNum = 0`).
- **Runtime resolution:** the overlay scans for the unique byte pattern:
  `6A 35 E8 ? ? ? ? 8B 44 24 0C 8A 08 83 C4 04 80 F9 70 74 05 80 F9 50 75 23 8A 48 01 80 F9 30 7C 1B`
  (verified exactly one hit in the executable at `0x50e650`).
- **Runtime log:** `Console bridge: Cbuf_AddText resolved at 0x0050e650
  (offset 0x10e650)`.
- **Verified behavior in-game:**
  - `map zombie_theater` submitted after the frontend loads → Kino der Toten
    loading screen then playable match (`zombie_theater`); `sv_cheats 1`
    submitted automatically before the first command.
  - `god` submitted while playing → HUD shows `godmode ON`.
  - Commands are newline-terminated and executed by the engine's next command
    buffer pump on the following frame.
- **Not verified:** weapon script ids (`give m1911_upgraded_zm`,
  `give ray_gun_zm`, ...) are the BO1 `<name>_zm` / `<name>_upgraded_zm`
  convention; the Weapons tab also exposes a custom id field. `give ammo`,
  `notarget`, `fast_restart` are standard CoD commands but should be checked
  in a match.

### Direct map launch behavior

Command-line map arguments (`+map zombie_theater`, `+devmap zombie_theater`)
did **not** start the map: the game reached the `Press Any Key` intro and then
the main menu. The working mechanism is:

1. Manager starts the game normally with `+set monkeytoy 0` and sets
   `ZOMBIES_MANAGER_START_MAP=<map id>` / `ZOMBIES_MANAGER_FORCE_CONSOLE=1`.
2. Overlay waits 7 s after its first frame, sends `Space` to dismiss the intro,
   waits 2.5 s, then submits `map <map id>` through `Cbuf_AddText`.
3. Verified end-to-end with `zombie_theater`: intro → menu → loading screen →
   Kino der Toten gameplay with 500 points and starting M1911.

## Wine compatibility findings (verified)

### ADS blur / depth of field

`players/config.cfg` defaulted to `seta r_dof_enable "1"` and
`seta r_blur_allowed "1"`. Under wined3d this blurs the entire screen when
aiming down sights. The manager now applies on every launch:

```
seta r_dof_enable "0"
seta r_blur_allowed "0"
seta r_motionblur_enable "0"
```

### Missing gun/footstep sounds (native XACT/XAudio2)

The DirectX redistributable installed native Microsoft
`xactengine2_*.dll`, `xactengine3_*.dll`, `xaudio2_*.dll`, `x3daudio1_*.dll`
and `xapofx1_*.dll` in `system32`, but Wine's default load order prefers its
partial builtin XACT engine, causing missing sound effects. The manager now
passes `WINEDLLOVERRIDES` with `native,builtin` for those families on every
launch (and the current prefix registry was updated for direct launches).
`gst-libav`, `gst-plugins-ugly` and `gst-plugins-bad` were installed to
resolve the `GStreamer doesn't support WMA decoding` warnings.

## Collection Edition build (DLC-capable, verified in v0.1.4)

The game installation was upgraded to the full **Call of Duty: Black Ops
Collection Edition** data and executable (`BlackOps.exe` 8,099,608 bytes,
2016 build; all zones and `main/iw_*.iwd` archives) so every Zombies DLC map
is available. The following addresses were re-verified live in Kino der Toten
and Ascension with that executable (image base `0x00400000`):

| Target | Pattern / address | Notes |
|--------|-------------------|-------|
| `Cbuf_AddText` | VA `0x0049b930`, pattern `6A 35 E8 ? ? ? ? 8B 4C 24 0C 83 C4 04 8B D1 85 C9 74 1F 8A 01` | Unique in the Collection Edition; the legacy 2010 pattern is kept as a fallback in `game_bridge.cpp`. Verified: `map zombie_theater`, `map zombie_cosmodrome`, `god`, `give`. |
| Entity array (`g_entities`) | VA `0x01A796F8` (immediate of `BE ?? ?? ?? ?? 7E 3A`) | 0x34C bytes per entity. `+0x18` feet pos, `+0xBE` type (16 = ET_ACTOR), `+0x110` bounding top, `+0x184` health, `+0x188` max health. |
| Entity count | VA `0x01C0314C` (immediate of `03 F1 A3 ?? ?? ?? ??`) | Live values ~640–660 in Kino/Ascension. |
| Refdef pointer variable | VA `0x02FF5354` (from `8B 11 A1 ?? ?? ?? ?? 89 90 ?? ?? ?? ??`) | Points at the cgame object. |
| Refdef offset | `0x8C100` (from `55 89 90 08 C1 08 00` minus 8) | `x/y/width/height` at +0x00, `fov_x/y` (tan half-FOV) at +0x10, `vieworg` at +0x20, 3×3 view basis at +0x34 (`a` forward, `b` screen-x axis, `c` screen-y axis). |
| View angles struct | cgame + `0x8A364`: pitch `+0x180`, yaw `+0x184` | The per-frame camera setup copies these into the refdef/matrix. |
| Camera setup block | VA `0x0079413C`, pattern `C6 80 A0 44 0A 00 00 E8 ? ? ? ? D9 9E B4 9C 0A 00 83 C4 04 F6 45 0C 08` | Unique in the Collection Edition. A 5-byte jump is patched to a trampoline that substitutes the aimbot's pitch/yaw while active and executes the original `mov byte [eax+0xA44A0], 0` otherwise. |

Verified world-to-screen projection (matches the rendered image and ESP boxes
in live screenshots): `tx = dot(P-eye, b)`, `ty = dot(P-eye, c)`,
`tz = dot(P-eye, a)`; `sx = cx*(1 - (tx/fov_x)/tz)`,
`sy = cy*(1 - (ty/fov_y)/tz)` for `tz > 0`.

Aimbot aim math (verified to 0.00° angular error against live zombie entities):
camera forward from angles is
`(cos(pitch)*cos(yaw), cos(pitch)*sin(yaw), -sin(pitch))` with pitch positive
looking down and yaw in `[0, 360)`. For a direction `d` from the camera eye to
the target: `yaw = atan2(dy, dx)`, `pitch = atan2(-dz, hypot(dx, dy))`.
Smoothing is normalised to 60 Hz (`1 - (1-alpha)^(dt*60)`). The override is
disabled whenever the lobby is open or the aim key (ADS: LT / right mouse)
is not held in ADS-only mode.

## Verified memory cheats (Collection Edition, v0.1.5–v0.1.6)

All of these live in `src/modmenu/memory_cheats.cpp` and are resolved at
runtime by unique byte-pattern scans; if a pattern is missing the feature
reports `Unavailable` instead of writing to a guess.

| Target | Pattern → resolved address | Notes / evidence |
|--------|---------------------------|------------------|
| Points pointer variable | `A3 ? ? ? ? E8 ? ? ? ? 6A 00 A3` → imm at `+1` = `0x028C4FE0` | Double dereference: `ptr = [0x028C4FE0]`, points `int32` at `ptr + 0xA0`. Verified live: read 5230 during play; writing 9999 updated the HUD to 10039 after a 40-point pickup. |
| Local player origin | `53 68 ? ? ? ? 89 15 ? ? ? ? E8 ? ? ? ?` → imm at `+2` = `0x01C08B40`, vector at `+0x24` (`0x01C08B64`) | `float x,y,z`; verified live by writing coordinates and watching the player move. |
| Ammo clamp / decrement | `23 D1 89 50 04 C3 8B` at `0x00697A0E` | 5-byte `E9 rel32` hook to a near trampoline. Original code `and edx, ecx; mov [eax+4], edx; ret` computes the remaining clip count. While `g_zm_ammo.active` the trampoline instead stores `g_zm_ammo.value` into `[eax+4]` and returns, so every shot leaves the clip at Magazine Size (default 420). Turning Unlimited Ammo off falls straight back to the original instruction path. |
| Zombie entities (shared with World/ESP) | entities `0x01A796F8`, count `0x01C0314C` | ET_ACTOR (`+0xBE` = 16) with health at `+0x184`, max health at `+0x188`. Weaken writes 1 to both fields. Freeze captures feet `+0x18` for up to 64 zombies and pins `+0x18` and interpolated copy `+0x11C` every frame. |
| Kill engine function `G_Damage` | pattern `83 EC 10 57 8B 7C 24 18 80 BF 57 01 00 00 00 0F 84` → `0x005405C0` | Called as `G_Damage(victim, inflictor=player, attacker=player, dir, point, damage=100000000, flags=0, mod=0, -1, hitlocIdx=0, 0, 0, 0)`. `mod` must be a real means of death: `-1` makes G_Damage drop the hit before applying damage (found empirically with a variant probe); `mod = 0` works. `hitlocIdx = 0` has damage scale 1.0 in the table at `0x1A564C0` (`index -1` is 0.0). Verified live: health 150 → `-999`, kill count + points awarded, round ends and advances normally. |
| Perk storage | client pointer at player entity `+0x13C` (→ `0x01C08B40` in solo); perk words `client + 0x4FC` and `client + 0x1B64` | Two bits per perk (`3 << (index*2)`), OR-ed into both words — exactly what the engine's `setperk` script-method handler (`0x007D8FF0`, table entry `0x00A53080`) writes; `hasperk` handler `0x007D90B0`, `unsetperk` `0x007D9170`. Index 0..14 resolved by the runtime specialty table at `0xBDF2CC` via string hash `sum(lower(c)*(0x77+i))` (engine function `0x00584480`): 0 `specialty_longersprint`, 3 `specialty_fastreload`, 6 `specialty_flakjacket`, 7 `specialty_armorvest`, 8 `specialty_quickrevive`, 10 `specialty_rof`, 13 `specialty_deadshot`, 14 `specialty_additionalprimaryweapon`. |
| Perk side effects | Juggernog: player entity `+0x184`/`+0x188`, client `+0x1AC0` = 160. Deadshot: client `+0xE4` bit 12. | From the `setmaxhealth` script handler (`0x007F5020`) and `setclientflag` handler (`0x008063C0`, flag index 12 = `_ZOMBIE_PLAYER_FLAG_DEADSHOT_PERK` from the scripts). Verified live: after Grant All Perks health/max = 160/160, flags `0x1000`, both perk words `0x3C33F0C3`; Remove All Perks → 100/100, flags 0, words 0. |
| Damage multiplier hook | Installed at `G_Damage` `0x005405C0` (same pattern). | The first 8 bytes (`83 EC 10 57 8B 7C 24 18`: sub esp,0x10; push edi; mov edi,[esp+0x18]) are copied to a near trampoline that jumps back to `G_Damage+8`; the entry is patched with `E9 rel32` to a cdecl C handler. The handler scales `damage` only when `g_zm_damage.active`, the victim is inside `[g_entities, g_entities + 4096*0x34C)`, `attacker == player entity (g_entities[0])` and `damage <= 50,000,000` (so Kill All's 1e8 and incoming zombie hits pass through unchanged). Verified live at 8.60x: `Damage multiplier: zombie hit 14 -> 120 (8.60x)` and the zombie lost the scaled health. |
| Health multiplier tuner | Per-frame over alive ET_ACTOR entities (`+0x184` health, `+0x188` max health). | Tracks up to 128 alive zombies by entity index with their unscaled `base_max`. Each frame writes `round(base_max * mult)` to max health and scales current health proportionally (`hp * target / max`, clamped 1..target). New zombies and late same-round spawns are picked up automatically; when Weaken Zombies sets 1/1 the slot is marked manual and is not rescaled while it holds. Verified live at 2.93x: round-1 zombies 150 → 440/440 (including mid-round spawns); Next Round at this multiplier compared scaled health (440 → 733 = 250 × 2.93) and left the next-round zombies alive. |

| Player speed dvar `g_speed` | Resolved by `DvarTunables` (v0.3.0) via the `dvar_t` name-pointer scan (type 5 int, base 190; earlier pointer-variable pattern `8B 0D 10 18 C0 01 F3 0F 2A 49 18` → `0x01C01810` also verified) | `g_speed` int value at `dvar + 0x18`. The tunables module writes `round(190 × mult)` while the slider is above 1.0 and restores the base at 1.0. Verified live at 2.5x: value 475 and player movement 262.7 units in 1.2 s. |
| Fullbright / fog | console `r_fullbright 1/0` via `Cbuf_AddText`; `r_fog` dvar (0 = off, base 1) via `DvarTunables` | `r_fog_disable` is not a registered dvar and was removed in v0.2.1. Verified live: scene fully lit with Fullbright; `r_fog` reads 0 when Disable Fog is on. |
| Triggerbot fire commands | console commands via `Cbuf_AddText` | `+attack` / `-attack` toggle the engine attack button. Verified live: repeated taps fired the M1911 without any mouse button held (zombie 125 → 2 HP, ammo decreasing). |
| Dvar tunables (v0.2.1, extended v0.4.0/v0.5.0) | `dvar_t` layout: `+0x00` name ptr, `+0x04` default string ptr, `+0x08` hash, `+0x0C` flags, `+0x10` type (0 int/bool, 1 float, 5 enum/int), `+0x14` flag byte (observed 0 or 1; e.g. `cg_fov` becomes 1 after the engine touches it — upper bytes must be zero), `+0x18` value. Resolver finds each name string in the module via pattern scan, scans writable memory for a pointer to that string, and validates the struct (default ptr in module, nonzero hash, matching type, flag-byte upper bytes zero, value range) before accepting it. Resolution runs on a worker thread started from `apply()` (the render thread never scans memory). | Resolved (v0.5.0 full set): `g_speed` (type 5, 190), `player_sprintUnlimited` (0), `player_meleeRange` (64.0), `player_bayonetRange` (85.0), `player_meleeWidth` (10.0), `bg_fallDamageMinHeight` (128.0), `bg_fallDamageMaxHeight` (350.0), `bg_viewKickScale` (0.20), `anim_disableWeaponSway` (0), `player_sprintSpeedScale` (1.50), `player_backSpeedScale` (0.70), `player_strafeSpeedScale` (0.80), `cg_fov` (65.0), `cg_thirdPerson` (type 5, 0), `cg_thirdPersonRange` (120.0), `r_fog` (1). Values verified live after enabling: 100 (FOV), 1 (third person), 220 (range), 25 (melee width 2.5x), 2.25 / 1.10 / 1.20 (sprint / back / strafe scales, restored to 1.50 / 0.70 / 0.80), plus the earlier 192/255/100000/0.0/1/0 set. Each frame compares the live value with the target and rewrites if different (engine resets during map load are re-applied); turning a toggle off restores the captured base. **Startup stall fixed in v0.4.0:** the original resolver scanned all writable memory synchronously inside the Present hook (≈1 s per attempt, every 3 s; one attempt during map load blocked ~1m38s), which made game/map startup hang for minutes when a tunable was enabled because one dvar (`g_speed`) only registers after the frontend finishes. Moving the scan to a worker thread restored launch→gameplay to ~65 s with tunables enabled (vs 3+ min timed out). |
| Super jump research (v0.2.1 → v0.4.0) | `jump_height` dvar (float 39.0, static pointer `0x00BCAE58`) and `bg_gravity` (float 800.0) | Writing `jump_height` 117/500 or `bg_gravity` 280 left the measured jump rise at ~39–40 units, so those dvars do not drive the player jump. Local playerState (`0x01C08B40`) layout verified live: `+0x24` origin[3] (same vector teleport writes), `+0x30` velocity[3]; a natural jump launches at vz 173–285 and rises ~65–76 units. **Velocity writes are overwritten by the engine within a frame** (writing vz 639 at takeoff; 70 ms later vz was back to the natural 246 and the arc was unchanged). **Origin-Z writes stick mid-jump:** adding +150 at takeoff raised the apex from ~76 to 189 units (measured start z 80.1 → 269.0). v0.4.0 ships `JumpBoost` using a one-shot origin-Z impulse of `(mult − 1) × 75` after a 3-frame steady-ground streak (prevents spurious boosts on spawn/map load; old velocity attempt fired 3 false times during a restart). Verified log: `Super jump: launch vz=213, origin z 90.5 -> 240.5 (+150, 3.00x)`. |
| Aimbot lead / jitter | Overlay-side (no engine change) | `world.cpp` tracks per-zombie feet velocity from consecutive frames; `aimbot.cpp` advances the target point by `velocity × lead_ms`. Jitter adds a random ±amp offset every 90–170 ms. |

Other verified addresses used by the overlay: `Cbuf_AddText` `0x0049B930`,
`g_entities` `0x01A796F8`, entity count `0x01C0314C`, cgame pointer variable
`0x02FF5354` (refdef at `+0x8C100`), camera view struct at cgame `+0x8A364`
(pitch/yaw at `+0x180`/`+0x184`), camera setup hook at `0x0079413C`.

Aimbot target heights measured from live ADS lock captures: the ESP box
(`feet.z` → `head.z` at `+0x110`) includes padding above the model, and the
visible face centre sits at **68%** of the box height (**46%** for torso).
`world.cpp::zombie_aim_point()` uses those fractions so aiming tracks the
actual head rather than the top edge of the box.

## Round number: why there is no fixed address

`level.round_number` is a GSC script variable stored in the script VM's
map-dependent data pool (the large RWX heap mapping around `0x18040000`).
A differential scan (snapshot every `int32 == 1` in round 1, keep candidates
that become 2, then 3, then 4, using real G_Damage kills to end rounds) leaves
a single address per map, but that address differs by map and is reused by
other VM data after a game-over/restart:

- Kino der Toten (`zombie_theater`): `0x2AB559D4` in one session (1→2→3→4);
  the same address held unrelated data (e.g. `1925`) after a restart.
- Ascension (`zombie_cosmodrome`): `0x2AB57A34` (1→2→3→4); context bytes
  around it differ from Kino and change after a restart.

A fixed anchor such as `0x1AFF920` was tested and **rejected** (it read 1, 1,
2, 6 across rounds while the round counter was 1, 2, 3, 4). Therefore no
round-number write is shipped; **Next Round** works by finishing the current
round through real G_Damage kills, and the overlay tracks same-round late
spawns by comparing zombie base max health (which strictly increases each
round, capped at 1,000,000). The next round's first zombie has max health
above the captured baseline; at that point clearing stops.

## Current status in v0.5.0

- IAT/vtable hooks, ImGui overlay, hotkeys, auto-map and console bridge:
  implemented and verified in-game on the Collection Edition build.
- Console-backed actions: available and working (`god` verified; `give ammo`
  refills clip + reserve; `give <weapon>` verified; others use the same
  verified `Cbuf_AddText` path).
- **World / ESP / aimbot:** entity list, entity count, refdef and camera view
  angles are verified and working. **ESP** boxes/health/distance/snaplines and
  the **Aimbot** (head/chest selection, FOV cone, ADS gating, smoothing,
  camera override hook) are live-verified in Kino der Toten, including hits
  and kills while locked.
- **Verified memory cheats:** points, teleport/position, unlimited ammo +
  magazine size, refill ammo, real G_Damage Kill All, weaken/freeze zombies,
  zombie health multiplier (1–10x) and zombie damage multiplier (1–100x via
  the G_Damage hook), perks (grant all / individual / remove all with
  Juggernog health and Deadshot flag), Next Round via finishing the round,
  weapons via console.
- **Visual / aimbot suite (v0.2.0):** ESP names/health bars/radar/crosshair,
  FOV circle toggle, fullbright + no-fog dvars, aimbot target priority / lead
  prediction / humanisation jitter, triggerbot via `+attack`, `g_speed`
  player speed multiplier — all verified live.
- **Player tunables (v0.2.1):** Infinite Sprint, No Fall Damage, No Recoil,
  No Weapon Sway, Melee Range multiplier (and `g_speed` speed multiplier)
  through the runtime dvar resolver; Teleport To Nearest Zombie. Dvar writes
  verified live; super jump researched and deferred (see table).
- **Modular tunables (v0.3.0):** `DvarTunables` (`src/modmenu/dvar_tunables.*`)
  owns the runtime dvar resolver and all dvar tunables including `g_speed`.
- **Power-Up Actions (v0.3.0):** Nuke (Kill All + 400 pts), Max Ammo
  (`give ammo`) and Insta-Kill (30 s x100 damage through the G_Damage hook)
  rows in the Zombies tab; built from verified primitives.
- **Camera (v0.4.0):** `cg_fov` (slider 55–120), `cg_thirdPerson` toggle and
  `cg_thirdPersonRange` (60–300) live in the Camera tab and `DvarTunables`;
  FOV 100 and third person 220 were verified visually and by dvar read-back.
- **Super Jump (v0.4.0):** `JumpBoost` module — toggle + 1–4x jump-strength
  slider in the Player tab; one-shot origin-Z impulse at takeoff; verified
  live (3x → 189-unit rise).
- **Startup fix (v0.4.0):** dvar resolution moved to a worker thread; startup
  with tunables enabled is back to ~65 s launch→gameplay (the previous
  synchronous scans stalled the game/map load for minutes).
- **Movement scales (v0.5.0):** Player tab sliders for
  `player_sprintSpeedScale` (1.0–3.0), `player_strafeSpeedScale` and
  `player_backSpeedScale` (0.5–1.5); values read back live (2.25 / 1.10 /
  1.20) and restored to defaults (1.50 / 0.70 / 0.80). In-game speed effect
  not conclusively isolated (Shift+W walk test 194.7 vs 241.3 units over
  1.2 s at sprint scale 2.25 vs 1.5 — both near base walk speed).
- **Group Zombies Around Me (v0.5.0):** Teleport tab row moves every living
  ET_ACTOR onto a ring 72–96 units around the player (same origin + 0x11C
  writes Freeze uses, z = player z − 2.5). Verified live: 6 zombies from
  285–730 units to exactly 72/96 units; log `Group zombies: moved 6 zombie(s)
  around the player`.
- **Triggerbot burst control (v0.5.0):** `triggerbot_burst` (1–10) and
  `triggerbot_burst_gap_ms` (40–500). Verified live with always-on aimbot:
  burst=1 fired 24 `+attack` taps in 5 s; burst=3 gap 400 ms fired 12 in 5 s.
- **Shoot Through Walls (v0.6.0 dvar attempt failed → v0.6.1 works via
  damage bridge):**
  - What does not work: `penetrationCount`, `penetrationCount_allies`,
    `penetrationCount_axis` (bases 2/0/0, registered max 5) at max have no
    effect — bullets still stop at walls even with penetrating weapons.
    `sv_SuperPenetrate` / `bullet_penetrationEnabled` are registered in the
    exe dvar table, but the pointer globals they store (`0x247fed4` /
    `0x1c01848`) are never read by code. The penetration decision lives in
    the engine bullet function `0x7d3cd0` (reads `penetrationCount` at
    `0x2899d0c` → value `+0x18`, team dvar `0x2866fb0`/`0x2866fb8`; its
    only caller is the weapon-fire routine at `0x4627b5`, with a
    non-penetrating twin `0x7d42f0` called from `0x4627c8`).
  - What works (v0.6.1): both bullet-trace entries are hooked with 9-byte
    jmp patches whose trampolines `inc [g_zm_shot_seq]` and replay the
    overwritten `sub esp, imm` + `xorps xmm0,xmm0` prologue. The G_Damage
    hook increments `g_zm_bullet_hit_seq` for every real player → zombie
    hit. `Cheats::tick_shoot_through_walls` runs each frame: real hits
    resolve pending shots; shots with no real hit get a pending ghost hit
    when the crosshair is on a zombie (triggerbot's angular test); after
    120 ms unmatched ghosts call `MemoryCheats::shoot_through_hit`, which
    invokes the original `G_Damage` (bypassing the hook) for 100 damage with
    mod 0 / hitloc -1. Verified live: hooks at `0x7d3cd0`/`0x7d42f0`,
    19+ ghost hits in ~45 s of auto-fire, zombie HP 150 → 50 after one
    ghost hit, kills/points normal.
- **Chams research (v0.6.0, unresolved — feature ships disabled):**
  - D3D9 device vtable indices confirmed in Wine `d3d9.h`: 81 DrawPrimitive,
    82 DrawIndexedPrimitive, 83 DrawPrimitiveUP, 84 DrawIndexedPrimitiveUP,
    94 SetVertexShaderConstantF. Per-frame draw statistics (DRAWSTATS):
    DrawPrimitive 0, DrawPrimitiveUP ~4/frame (prims=1, stride=12: HUD lines),
    DrawIndexedPrimitive 500–1800/frame (includes ImGui's own calls),
    DrawIndexedPrimitiveUP 0. All 3D geometry (world, props, gun, zombies)
    goes through DrawIndexedPrimitive with stride 32 or 44.
  - A full two-frame draw capture with all 96 VS constant registers per draw
    (`DRAWLOG` + `DRAWCONST` + `DRAWZOMBIE`/`DRAWWORLD` lines) was analysed
    against the entity snapshot. Non-world objects (props, gun, lamps) set
    `c4..c7` to a rotation+translation where the translation is
    `model_origin - eye` in world axes (floor objects show w z = −62.6 for
    floor z=80, eye z=142.6), sometimes only some rows are re-sent (c4/c5).
  - No draw in the captured frames had a `c4..c7` translation matching the
    visible zombies' positions (`feet - eye`), and no draw set more than 16
    VS constants (so no bone-matrix upload per draw was observed). Zombies
    therefore are not drawn like props: their per-draw transform is not in
    `c4..c7` (or is applied by a different shader path). Draw-count census
    with zombies on screen showed no model-space stride-32 texture other than
    the gun (1842/1764 mesh), hands (1659/1552, 761/788, …), small 4/2
    particle quads and prop batches — so the old "≥60 small draws" chams
    heuristic only ever learns props.
  - Probe results (research env `ZOMBIES_MANAGER_CHAMS_PROBE[_FILE]`):
    signature 1842/1764 verts/prims (`sig1842`) = **first-person gun model**
    (good candidate for a future weapon chams); 377ee718-like = glove/hand
    texture; carpet strips = ~180 small draws; rope stanchions 30a38238;
    sconces 30e5bda0/2ff12de8.
  - Next approach: identify zombie draws by matching per-draw VS constants
    (including the register sets used by the character shader, to be found via
    a capture taken when a zombie is guaranteed on-screen) or by hooking the
    engine's model draw path, or by texture whitelist learned once and keyed
    by texture dimensions/content hash. The research env switches are
    documented in `CHANGELOG.md` and are off by default (note: `DRAWCONST`
    captures are very slow and can freeze the game afterwards — research
    only).
- **Guide panel / diagnostics / tunable safety (v0.6.0):** in-game guide
  panel (`[guide]`), one-key BMP + `_state.txt` snapshot on `-` with per-frame
  trace, live `STATUS` line, dvar read-backs, and dvar resolver scan pausing
  around map/restart commands (`DvarTunables::pause_scan`, 120 s window;
  fixes a map-load freeze when `g_speed` was missing on the first scan).
- **Still not implemented (see `docs/feature-plan.md`):** arbitrary round
  number writes, power-up entity spawning, stop-spawning, working chams,
  skeleton ESP, world/item ESP, raycast visibility, silent aim, rapid fire /
  spread hooks, script HUD perk icons, solo Quick Revive lives.

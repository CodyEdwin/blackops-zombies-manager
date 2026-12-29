# Feature Plan — Complete Modded-Lobby Feature Set

This is the working plan for the requested full cheat suite, scoped to the
project's **solo/offline Call of Duty: Black Ops Zombies** environment. In
Zombies there are no other human players: the "enemies" are ET_ACTOR zombies,
so player-oriented items (team, enemy weapons, server-side silent aim) map to
zombie/offline equivalents or are intentionally out of scope.

Legend: **[done]** shipped and live-verified; **[next]** designed and
feasible with the existing hooks/offsets, not built yet; **[research]**
requires an engine structure/function not mapped yet; **[n/a]** not
applicable/not feasible in solo offline.

## 1. ESP / Wallhack

| Feature | Status | Notes / plan |
|---------|--------|--------------|
| 2D corner boxes | **[done]** | Feet → head-top projection (see `esp.cpp`), drawn through walls. |
| Names | **[done]** | `Zombie` / `Crawler` (bounding-box height below 46 units). Solo has no player names; team is always hostile (red). |
| Health text + health bars | **[done]** | `NNN HP` text and a vertical bar right of the box (health / max health). |
| Distance | **[done]** | Metres (world units × 0.0254). |
| Snaplines | **[done]** | Optional line from the bottom-centre of the screen. |
| FOV circle | **[done]** | Aimbot FOV ring, toggleable in ESP tab. |
| Custom crosshair | **[done]** | Green centre cross, toggleable in ESP tab; works with ESP off. |
| Radar / minimap | **[done]** | Custom top-right circular radar (1500-unit range) built from the world snapshot; shows all live zombies relative to the camera. |
| Fullbright | **[done]** | Console `r_fullbright 1/0` through the Cbuf bridge; verified live (scene fully lit). |
| No fog | **[done]** | Writes the `r_fog` dvar directly (0 = off, base 1) via the runtime dvar resolver; verified dvar value. |
| No sky | **[research]** | Candidate dvars `r_sky_intensity_factor0/1`; needs a live visual check before shipping a toggle. |
| Weapons / pickups / objectives ESP | **[research]** | Requires identifying non-actor entities by classname/model (entity list currently filters ET_ACTOR only). Plan: read entity model/classname pointers, then draw ET_ITEM / script_model power-ups and parts. |
| Grenade trajectory prediction | **[research]** | Needs grenade entity type + velocity (+ gravity dvar) and a world-to-screen polyline; defer until non-actor entity identification works. |
| Skeleton ESP | **[research]** | Needs per-actor bone matrices/tag positions from the animation/AI structures; not mapped. |
| Chams (material/depth recolour) | **[research]** | Experimental `chams` module + D3D9 `DrawIndexedPrimitive` hook exists (ESP tab: Chams ON/OFF, color, through walls; `[chams]` config), shipped **off by default**. The runtime heuristic (count stride-32 model-space draws per texture) still picks prop textures (carpet strips, railings, sconces, rope posts) instead of zombies — zombies are not identifiable by draw count. Research data and the next approach (per-draw model matrix / vertex-space matching) are in `docs/offset-research.md`. |

## 2. Aimbot

| Feature | Status | Notes / plan |
|---------|--------|--------------|
| Target selection | **[done]** | Target Priority cycles Crosshair angle / Nearest distance / Lowest health. |
| Bone / hitbox selection | **[done]** | Head (68% of box height, face centre) or Chest (46%). |
| FOV limit | **[done]** | Configurable half-angle 2–90°; red ring shows the cone. |
| Smoothing | **[done]** | Per-60 Hz-normalised exponential smoothing 0.02–1.00. |
| Humanisation | **[done]** | Jitter slider 0–5° adds a random offset refreshed every 90–170 ms. |
| Keybind / hold vs toggle | **[done]** | ADS Only (hold LT / right mouse) vs Always On; triggerbot has its own toggle + hotkeyable state via config. |
| Prediction / lead | **[done]** | Per-zombie feet velocity is tracked each frame in `world.cpp`; Lead slider 0–250 ms advances the aim point by `velocity × lead`. |
| Triggerbot | **[done]** | Fires `+attack` / `-attack` through the Cbuf bridge when the crosshair rests on a zombie body (angular body-width tolerance); configurable delay 0–300 ms and chance 1–100%. Verified live without any mouse press. |
| Burst control | **[done]** | Triggerbot settings **Triggerbot burst shots** (1–10 taps per burst, default 1) and **Triggerbot burst gap** (40–500 ms, default 90) in the Aimbot tab / `[aimbot]` (`triggerbot_burst`, `triggerbot_burst_gap_ms`). Delay and chance are rolled once per burst; each burst continues while the crosshair stays on a zombie. Verified live: burst=1 fired 24 `+attack` taps in 5 s; burst=3 gap 400 ms fired 12 in 5 s (ratio 2.0 as expected). |
| Visibility / raycast check | **[research]** | Needs an engine line trace function (or actor visibility flag) to avoid locking/shooting through walls; current triggerbot uses angular tolerance only. |
| Silent aim / PSilent | **[n/a] / [research]** | "Server-side" hits do not exist in solo offline; closest feasible approach is an in-process bullet-trace/hit-registration hook — advanced, deferred. |

## 3. Movement / Player

| Feature | Status | Notes / plan |
|---------|--------|--------------|
| God mode | **[done]** | Console `god`. |
| Noclip / fly | **[done]** | Console `noclip`. |
| Teleport | **[done]** | 3 save slots + manual X/Y/Z; memory origin vector. |
| Speed hack | **[done]** | `g_speed` dvar multiplier 1.0–3.0x (Player tab). Pattern-resolved pointer variable (`8B 0D 10 18 C0 01 …`); base captured from the live dvar (190). Verified live: 2.5x → dvar 475 and faster movement. |
| Jump height / gravity dvars | **[research]** | `jump_height` (39.0) and `bg_gravity` (800.0) were located and written live (117, 500 and 280), but the measured jump rise stayed ~39–40 units; the player jump uses cached/other state. Superseded by the origin-Z Super Jump below. |
| Super jump | **[done]** | Player tab **Super Jump** toggle + **Jump strength multiplier** 1.0–4.0x. `JumpBoost` module detects a natural takeoff from the local playerState (`origin +0x24`, `velocity +0x30`) after a steady ground streak and adds a one-shot origin-Z impulse of `(mult − 1) × 75` units. Verified live at 3x: rise 189 units (start z 80.1 → 269.0), log `Super jump: launch vz=213, origin z 90.5 -> 240.5 (+150, 3.00x)`. Scaling velocity directly had no effect (engine overwrites it within a frame). |
| Field of view | **[done]** | Camera tab **Field of view (cg_fov)** slider 55–120°, default 65. Verified live: `cg_fov` = 100 gave a visibly wider view; restored to 65. |
| Third-person camera | **[done]** | Camera tab **Third Person Camera** toggle (`cg_thirdPerson`) + **Third-person range** slider 60–300 (`cg_thirdPersonRange`, default 120). Verified live: view switched to the character from behind; range 90/220 visibly changed distance; both restored when off. |
| Melee width | **[done]** | Player tab **Melee width multiplier** slider 1–5x scales `player_meleeWidth` (base 10); 2.5x verified live as 25. |
| No fall damage | **[done]** | Toggle in Player tab sets `bg_fallDamageMinHeight` / `bg_fallDamageMaxHeight` to 100000 and restores 128 / 350; dvar writes verified live. |
| Infinite sprint | **[done]** | Toggle in Player tab sets `player_sprintUnlimited` 1 / 0; dvar value verified live. |
| Anti-flash / anti-stun | **[n/a]** | Zombies do not use flash/stun effects in solo. |
| Teleport to enemy / waypoint | **[done]** | **Teleport To Nearest Zombie** row in the Teleport tab: finds the closest live ET_ACTOR in the entity snapshot and writes the player origin 32 units toward the player from its feet (uses the verified position write). **Group Zombies Around Me** (v0.5.0) moves every living zombie to a ring 72–96 units around the player (origin `+0x18` and interpolated copy `+0x11C`, z = player z − 2.5); verified live: 6 zombies went from 285–730 units to exactly 72/96 units around the player. |
| No recoil | **[done]** | Toggle in Player tab sets `bg_viewKickScale` to 0.0 and restores 0.20; dvar value verified live. |
| No weapon sway | **[done]** | Toggle in Player tab sets `anim_disableWeaponSway` to 1 and restores 0; dvar value verified live. |
| Low gravity / world physics | **[research]** | `bg_gravity` can be added as its own slider; its effect on bullets/ragdolls/fall speed was not measured yet (it does not affect the player jump — see Super jump above). |
| Sprint / strafe / backpedal speed scales | **[done]** | Player tab sliders **Sprint speed scale** 1.0–3.0 (`player_sprintSpeedScale`, base 1.5), **Strafe speed scale** 0.5–1.5 (`player_strafeSpeedScale`, base 0.8) and **Backpedal speed scale** 0.5–1.5 (`player_backSpeedScale`, base 0.7), saved in `[player]`. Dvar values verified live (2.25 / 1.10 / 1.20 applied, defaults restored as 1.50 / 0.80 / 0.70); the in-game speed effect was not conclusively isolated in a 1.2 s walk test (194.7 vs 241.3 units at 2.25 vs 1.5, both near base walk speed — likely blocked/not sprinting). |

## 4. Weapons

| Feature | Status | Notes / plan |
|---------|--------|--------------|
| Infinite ammo / no reload | **[done]** | Ammo clamp hook leaves the clip at Magazine Size after each shot; no reload is needed while Unlimited Ammo is on. |
| Refill ammo | **[done]** | `give ammo`; verified 5/32 → 8/80. |
| All weapons / Pack-a-Punch | **[done]** | Weapon list + custom id via `give`; starter/wonder packs. |
| Weapon damage multiplier | **[done]** | Zombie damage multiplier 1–100x through the `G_Damage` hook. |
| Rapid fire | **[research]** | Candidate dvar `cg_weaponCycleDelay`; needs live testing. Alternatively hook the weapon fire-cycle timer. |
| No recoil | **[done]** | `bg_viewKickScale` toggle in Player tab (0.0 vs 0.20); dvar verified live. |
| No weapon sway | **[done]** | `anim_disableWeaponSway` toggle in Player tab (1 vs 0); dvar verified live. |
| No spread | **[research]** | Spread lives in weapon definitions/kick functions (`perk_weapSpreadMultiplier` etc.); needs a weapon-definition patch or fire hook. |
| Knife / melee range | **[done]** | Slider in Player tab 1.0x–5.0x scales `player_meleeRange` (64) and `player_bayonetRange` (85); dvar values verified live (192 / 255 at 3x). |
| Infinite stamina | **[done]** | Same as Infinite sprint above (`player_sprintUnlimited` toggle). |

## 6. Power-Up Actions (direct engine effects)

| Feature | Status | Notes / plan |
|---------|--------|--------------|
| Nuke (Kill All + 400 points) | **[done]** | Zombies tab row: verified `G_Damage` Kill All + 400 added to the verified points field. |
| Max Ammo | **[done]** | Zombies tab row: console `give ammo` (refills current weapon clip + reserve). |
| Insta-Kill (30 s) | **[done]** | Zombies tab toggle: raises the player damage multiplier to >= 100x for 30 s through the `G_Damage` hook; auto-expires, click again to end early. |
| Spawn actual power-up pickup entity | **[research]** | Power-ups are script-spawned `powerup` script_models handled by GSC threads; no engine spawn entry point mapped yet. |
| Double Points / Carpenter / Bonfire Sale / Death Machine | **[research]** | Pure GSC script state; needs script VM access or a script hook, not feasible from stable engine state today. |

## 5. Deferred / out of scope in solo offline

- Power-up spawning and Stop Spawning Zombies: both depend on map-specific
  GSC script state (`level.flag["spawn_zombies"]`, power-up drop threads) that
  is not reachable from a stable engine address.
- Arbitrary `level.round_number` writes: map-dependent script-VM heap block;
  Next Round finishes the round through real `G_Damage` kills instead.
- Server-side anti-cheat evasion, "PSilent" in the networked sense, and
  anything requiring other human players.

## Implementation order for [next]/[research] items

1. Live-test the candidate movement/melee/sprint dvars (`bg_gravity`,
   `player_sprintTime`, `player_sprintSpeedScale`, `player_backSpeedScale`,
   `player_strafeSpeedScale`, etc.) via the existing Cbuf bridge and add
   toggles/sliders (movement dvars done: sprint unlimited, fall damage, melee
   range/width, recoil, sway, FOV, third person; super jump done via the
   origin-Z impulse).
2. Extend entity ESP to non-actor entities (pickups/power-ups, objectives)
   once classname/model identification is mapped.
3. Investigate an engine trace/visibility call for aimbot and triggerbot.
4. Research D3D9 draw-call hooking for chams; skeleton via actor tag data.
5. Weapon fire-cycle/recoil hooks (rapid fire, no spread).

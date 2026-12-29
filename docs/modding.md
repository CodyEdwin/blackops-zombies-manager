# Black Ops Zombies modding suite (unofficial)

This project is growing its own modding toolchain for Call of Duty: Black Ops
Zombies under Wine. The goal is a real modding workflow — game modes, data
files and (later) custom maps and scripts — without depending on the official
Steam mod tools.

## Why not the official tools?

Treyarch did release **Call of Duty: Black Ops – Mod Tools (BETA)** on Steam
(App 42740): Radiant level editor, asset/script compilers and the linker for
custom maps and mods. They are tied to the Steam PC copy of Black Ops and are
not part of this installation (a standalone offline Collection Edition copy
without Steam, and the tools were never downloaded here). They are the right
reference for what a complete suite needs: level editor, script compiler,
zone linker, asset pipeline and a game-side loader.

## What we are building (and what already works)

| Piece | Status | Notes |
|---|---|---|
| In-game BLACK OPS ZOMBIES lobby | **done** | Full-screen front end replaces the stock menu; map select, game-mode selector, PLAY, Cheat Menu, Quit. Starts via `blackops-zombies` (launch + inject only). |
| Game mode definitions (`mode.ini`) | **done** | Data-driven rules loaded from `~/.config/blackops-zombies-manager/modes/<id>/mode.ini` plus built-ins (`standard`, `one_shot`, `gun_game`). |
| `zmtool` CLI | **done** | `init`, `check`, `list`, `install`, `remove` for modes; `ff-info`, `ff-unpack`, `ff-pack` for FastFiles. |
| FastFile (`.ff`) container unpack / pack | **done** | T5 `.ff` = 8-byte magic `IWffu100` + u32 `0x1d9` + one zlib stream + 24 zero bytes. Round-trip verified byte-identical payload (e.g. `zombie_theater.ff`: 48.8 MB → 111.2 MB raw → 44.3 MB repacked). |
| Zone asset parser (XAsset table, strings, scripts) | **next** | Needed to inspect/edit assets inside the decompressed payload. |
| GSC script tooling (compile/decompile/inject) | planned | Custom game scripts (e.g. DayZ rules beyond `mode.ini`). |
| Map tooling (`.d3dbsp` / Radiant-class editor) | planned (long term) | Largest piece; requires BSP + entity/brush compiler. |
| Custom assets (textures, models, sounds) | planned | Image/sound pipeline and zone linking. |

## zmtool

Installed as `~/.local/bin/zmtool` (also in `build/bin/zmtool` from a source
checkout).

```
zmtool init <id>                 scaffold modes/<id>/mode.ini
zmtool check <mode.ini|dir>      validate a mode definition
zmtool list                      list built-in + installed user modes
zmtool install <dir>             validate and copy a mode into the modes dir
zmtool remove <id>               remove an installed user mode
zmtool ff-info <file.ff>         FastFile header + payload summary
zmtool ff-unpack <in.ff> [raw]   inflate a .ff into its raw zone payload
zmtool ff-pack <raw> <out.ff>    compress a raw payload back into .ff
```

`--dir <modes dir>` overrides the default modes folder
(`~/.config/blackops-zombies-manager/modes`).

Example: write a mode, validate, install it, see it in the lobby:

```
zmtool init my-survival
$EDITOR ~/.config/blackops-zombies-manager/modes/my-survival/mode.ini
zmtool check ~/.config/blackops-zombies-manager/modes/my-survival
# start the game with: blackops-zombies
# in the lobby press LEFT / RIGHT to select "My Survival", ENTER to play
```

FastFile container inspection:

```
zmtool ff-info "zone/Common/zombie_theater.ff"
zmtool ff-unpack "zone/Common/zombie_theater.ff" theater.payload
zmtool ff-pack theater.payload theater_new.ff
```

## Game mode format (`mode.ini`)

```ini
[mode]
name = DayZ Survival
description = Scavenge random weapons from infected, fight hunger and bullet-sponge zombies.

[settings]
zombie_health_mult = 2.5      # zombie HP multiplier (stacks with the mod's slider, clamped 1..10)
player_damage_mult = 1.0      # player -> zombie damage multiplier (e.g. 100 = one shot)
hunger_interval_ms = 20000    # survival hunger tick (0 = off)
hunger_damage = 8             # HP lost per tick (applied through engine G_Damage)
kill_heal = 18                # HP restored per zombie kill
kill_reward = random_weapon   # none | next_weapon | random_weapon
kill_reward_list = mp5k_zm, ak74u_zm, m14_zm, ray_gun_zm
```

The mod evaluates the selected mode live in game with the engine's own
`G_Damage` hook (kill events, player damage/heal), the dvar tunables
(`g_speed`, ...) and the console bridge (`give <weapon>`), and draws a compact
status pill at the top of the screen (mode name, HP, kills, last weapon).

Built-in modes:

- **Standard Survival** – untouched zombies.
- **One Shot** – player damage ×100.
- **Gun Game** – every kill gives the next weapon in the ladder, ending on the
  Ray Gun.

Shipped example (installed by `install.sh`): `modes/dayz-survival/mode.ini`
– **DayZ Survival**: 2.5× zombie health, hunger every 20 s (−8 HP), each kill
heals 18 HP and scavenges a random weapon.

## Roadmap (in order)

1. **Zone payload reader** – parse the decompressed payload header, asset
   table and XAsset blocks of T5 zones: list assets, extract raw strings and
   scripts; enables diffing zones and building modified zones.
2. **GSC tooling** – disassemble/assemble or patch compiled scripts and build
   custom script mods.
3. **Zone patcher** – write modified payloads back (`ff-pack` + loader with
   `fs_game mods/<name>` where the engine supports it).
4. **Map tooling** – BSP/entity editing and a Radiant-style map compiler; a
   much larger effort, but the DayZ-style ruleset already runs on the shipped
   maps in the meantime.

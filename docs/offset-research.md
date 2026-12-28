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

## Memory research methodology (next targets)

No player, points, round, perk, entity or position offsets are verified yet.
The overlay's memory API and `signatures.hpp` are ready for them:

1. Launch Kino der Toten via the manager and attach a scanner to the Wine
   process (or add a temporary scan helper to the overlay).
2. Find points (starts at 500 solo): scan writable private memory for int32
   `500`; kill a zombie; refine on the new value; repeat.
3. Pointer-scan from the resulting heap address to a static module address
   (+ offsets); restart and validate the path twice.
4. Fill `signatures::Profile` in `src/modmenu/signatures.hpp` (player path,
   points/round/position offsets, zombie manager) and set `verified = true`.
   The Player/Round/Teleport tabs automatically enable their memory controls
   and readouts when paths become valid.
5. For perks/entity controls, locate the perk bitfield / entity manager and
   extend `Profile` before enabling the corresponding actions.
6. Update this document with each verified offset, pattern and validation
   evidence.

## Current status in v0.1.0

- IAT/vtable hooks, ImGui overlay, hotkeys, auto-map and console bridge:
  implemented and verified in-game.
- Console-backed actions: available and working (`god` verified; others use
  the same verified `Cbuf_AddText` path).
- Memory-backed actions (points, round, teleport, weapon-loadout override,
  perk grant, zombie entity controls): reported `Unavailable` until verified
  offsets are added. No guesses are written to game memory.

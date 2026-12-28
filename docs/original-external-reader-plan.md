# Original Task: External Process-Memory Reader for Black Ops Zombies

This document preserves the original engineering plan that started the project.
The goal was an **external** tool that runs as its own process and observes the
game through the operating system's debugging / process-memory interfaces.
The plan is retained here for the next phase of development; the current
`v0.1.0` release instead ships an in-process overlay because an in-game modded
lobby menu was requested first. Both approaches share the same reverse
engineering targets and semantics.

## Scope and assumptions

- Target: *Call of Duty: Black Ops* (2010) PC build, 32-bit PE, running under
  Wine on Linux.
- Mode: solo / offline Zombies only. No online components.
- Access: **read-only** initially. Memory writes (for cheat features) are a
  later, explicitly stored phase.
- The external tool is a native Linux process. Under Wine the game is a normal
  Linux process; 32-bit Windows guest pointers map directly to the process's
  virtual address space on the tested Wine configuration.

## Conceptual pipeline

1. **Open a handle** to the target process with read access.
2. **Enumerate modules** to find the main executable and engine libraries.
3. **Read memory** at chosen addresses.
4. **Walk pointers** from a module base to live game objects.
5. **Interpret bytes** as structs: positions, health, team, view angles,
   points, round, zombie entities and so on.

## Linux / Wine implementation notes

### 1. Locate the game process

```bash
pgrep -af -i 'BlackOps.exe'
```

Useful diagnostics:

```bash
cat /proc/<pid>/maps | grep -i -E 'blackops|\.exe|\.dll'
file /proc/<pid>/exe
tr '\0' ' ' < /proc/<pid>/cmdline
```

### 2. Open a memory view

Options on Linux:

- `pread()` on `/proc/<pid>/mem` (simple, page-aligned reads; short reads and
  `EIO` on unmapped pages must be handled).
- `process_vm_readv()` (fast, partial reads, subject to the same ptrace checks).
- A ptrace-based reader as a fallback for unusual kernels.

Permissions: Yama `kernel.yama.ptrace_scope` often restricts access to
descendants. Run the reader with `CAP_SYS_PTRACE` (`setcap cap_sys_ptrace+ep`)
or as root, or temporarily relax `ptrace_scope` during development only.

### 3. Module enumeration under Wine

Wine maps PE images into the process address space. `/proc/<pid>/maps` contains
file-backed mappings for the main executable and DLLs. The image base is the
lowest mapping for the executable; verify by reading `MZ` at the base and
`PE\0\0` at `base + *(uint32_t *)(base + 0x3c)`.

For newer Wine WoW64 configurations where 32-bit Windows code runs inside a
64-bit Unix host process, verify that guest pointers map one-to-one to Linux
virtual addresses before relying on direct `/proc` walks. A Windows helper PE
runs under the same Wine prefix can enumerate modules with
`CreateToolhelp32Snapshot` as a fallback and publish bases to the Linux side.

### 4. Pointer walking

A static path has the shape:

```
moduleBase + staticOffset -> deref -> + off1 -> deref -> ... -> object
```

On 32-bit Black Ops, pointers are 4 bytes and little-endian. Every dereference
must be range-checked and null-checked. Candidate paths are discovered with a
pointer scanner (Cheat Engine under Wine, PINCE, or a custom scanner): scan heap
and module memory for pointers to a known object, repeat two or three levels
until one path starts at a static module address, restart the game and confirm
the path resolves again.

### 5. Struct interpretation

Read raw bytes and decode with explicit offsets/field sizes; never cast an
unvalidated buffer directly to a packed struct. Typical Zombies targets:

- Player origin / velocity / view angles: `float[3]`, `float[2]`.
- Health, points, round, ammo: `int32` or `float` depending on field.
- Team / alive / downed flags: `uint8` or bitfields.
- Entity list: pointer + count, array of entity pointers; entities contain
  position, health, type and state flags.

## Planned phases (future)

### Phase A — Process and module layer
- [ ] Linux process discovery and attach diagnostics.
- [ ] `/proc/<pid>/maps` parser and PE header validation.
- [ ] Safe `read`/`write` wrappers with caching and error reporting.
- [ ] Optional Windows helper PE module enumeration fallback.

### Phase B — Scanner and pointer maps
- [ ] Value scanner (int32 / float32) with region filtering.
- [ ] Changed/unchanged / increased/decreased refinement passes.
- [ ] Pointer scanner with restart validation.
- [ ] Persistent pointer-map file tied to executable build hash.

### Phase C — Struct and game model
- [x] Local player struct (origin, angles, health, points) — camera origin,
      view angles and entity-0 player origin verified for the Collection
      Edition build (see `docs/offset-research.md`).
- [x] Zombie entity list walk with bounds checks — verified live (Kino der
      Toten, Ascension); drives ESP and aimbot.
- [ ] Round counter, game state, perk flags, weapon/ammo model.
- [ ] Read-only validation console (dump live values).

### Phase D — Controlled write operations
- [ ] Points set/add.
- [ ] Round set/freeze.
- [ ] Health and status flags.
- [ ] Weapon / loadout / ammo edits.
- [ ] Teleport with save/load slots.

### Phase E — External overlay / automation
- [ ] Optional external X11 overlay for radar/ESP demos on solo saves.
- [ ] Hotkeys through an external daemon.

## Why the first release is an in-process overlay

The in-game modded-lobby menu requested for `v0.1.0` needs to draw over the
D3D9 swap chain and respond to input. Running inside the game process via an
injected DLL is the most reliable way to do that under Wine and lets the same
pointer maps and offsets discovered for the external reader be reused directly.
The external reader plan remains the roadmap for a future standalone monitor and
for offline offset research tooling.

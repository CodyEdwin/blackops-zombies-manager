# Changelog

All notable changes to this project are documented here. The format follows
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/) and the project uses
semantic versioning.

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

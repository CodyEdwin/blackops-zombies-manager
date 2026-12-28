# Third-Party Notices

This project includes the following third-party software:

## Dear ImGui

- Project: https://github.com/ocornut/imgui
- Version: 1.90.9 (vendored under `third_party/imgui/`)
- License: MIT

```
The MIT License (MIT)

Copyright (c) 2014-2024 Omar Cornut

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```

## Build/runtime dependencies

- GTK 3, GLib, Cairo, Pango (LGPL-2.1+ / other open-source licenses) — system
  libraries linked dynamically, not vendored.
- Wine (LGPL-2.1+) — used to run the game and the 32-bit helper/DLL, not
  vendored.
- MinGW-w64 runtime (GPL with GCC exception / public domain components) —
  statically linked into the Windows helper/DLL as required by the toolchain.
- JetBrains Mono Nerd Font (SIL Open Font License 1.1) — optional system
  dependency installed via `ttf-jetbrains-mono-nerd`; loaded at runtime by the
  GTK manager and by non-classic overlay themes from
  `Z:\usr\share\fonts\TTF\JetBrainsMonoNerdFont-Regular.ttf` when present. Not
  vendored in this repository.
- Alegreya Sans (SIL Open Font License 1.1, Copyright 2013 The Alegreya Sans
  Project Authors, https://github.com/huertatipografica/Alegreya-Sans) — the
  Regular and Bold TTFs are vendored under `assets/fonts/` and embedded into
  `zombies_modmenu.dll` as RCDATA resources for the in-game lobby typography.
  The full license text is in `assets/fonts/OFL.txt`.

```
Copyright 2013 The Alegreya Sans Project Authors (https://github.com/huertatipografica/Alegreya-Sans)

This Font Software is licensed under the SIL Open Font License, Version 1.1.
This license is copied below, and is also available with a FAQ at:
http://scripts.sil.org/OFL
```
- GStreamer plugins (`gst-libav`, `gst-plugins-ugly`, `gst-plugins-bad`) —
  optional runtime packages used by Wine for WMA/cutscene audio decoding.

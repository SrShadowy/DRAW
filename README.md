<div align="center">

# 🎨 DRAW

**English** · [Português (Brasil)](README.pt-BR.md)

**A lightweight, free digital painting app for Linux and Windows, inspired by the feel of PaintTool SAI.**

[![Platform](https://img.shields.io/badge/Platform-Linux%20%7C%20Windows-lightgrey.svg?style=flat-square)](https://github.com/SrShadowy/DRAW/releases/latest)
[![C++20](https://img.shields.io/badge/C%2B%2B-20-blue.svg?style=flat-square&logo=c%2B%2B)](https://en.cppreference.com/w/cpp/20)
[![Qt 6](https://img.shields.io/badge/Qt-6.x-green.svg?style=flat-square&logo=qt)](https://www.qt.io/)
[![License: GPL v3](https://img.shields.io/badge/License-GPLv3-blue.svg?style=flat-square)](LICENSE)

[**Download**](https://github.com/SrShadowy/DRAW/releases/latest) · [Website](https://srshadowy.github.io/DRAW/) · [Discussions](https://github.com/SrShadowy/DRAW/discussions)

<br/>

<img src="docs/prints/principal.png" alt="DRAW's main window with a painting open" width="900" />

</div>

---

DRAW started because there is no SAI for Linux. It aims for the same feeling: opens fast, answers the pen right away and stays out of your way, even on modest machines. The program, its brush engine and its features are its own.

- **Feels light.** Its own brush engine, with a stroke stabilizer (levels 1–15 and S-1 to S-7).
- **Brings your work along.** Opens and saves `.sai2` and `.psd`, opens `.sai` and `.kra`, and imports brushes from Photoshop, GIMP and Krita.
- **Paint together.** Several people on the same canvas, over a local network or VPN.

<div align="center">
<img src="docs/prints/pintura_em_rede.png" alt="Two people painting on the same canvas with Draw Coop" width="760" />
<p><em>Vavakin and me doodling on the same canvas, back when I finished the first stages of coop. The blue-haired girl is by both of us: I drew her and laid down the flat colors, he painted the details, like the shirt.</em></p>
</div>

> [!NOTE]
> DRAW is in beta, and **its interface is available in English and Brazilian Portuguese** (it follows your system; change it in Preferences → General → Language and restart). This page describes the current source code, so the newest features may not be in the latest download yet. Keep backups of important work, and please [report what breaks](https://github.com/SrShadowy/DRAW/issues), in English or Portuguese.

## 📦 Download

Get the latest version from the [releases page](https://github.com/SrShadowy/DRAW/releases/latest).

| System | File | How to run |
|---|---|---|
| **Windows** (64-bit) | `DRAW-Windows-x64-Setup.exe` | Run the installer; it also updates an older version |
| **Windows**, portable | `DRAW-Windows-x64.zip` | Extract it and open `DRAW.exe`; nothing to install |
| **Linux** (x86-64) | `DRAW-standard-x86_64.AppImage` | Mark it as executable and open it |

On Linux, newer processors can use the `avx2` AppImage (roughly 2013 and later) or the `sse4` one (2008 and later). If unsure, take `standard`.

## 🖼️ Screenshots

The illustration below was painted by DRAW's own brush engine (airbrush, oil, marker and pen, on ten layers).

| Zoomed and rotated view, with the navigator | Black-and-white view, to check values |
|---|---|
| <img src="docs/prints/vista_girada.png" alt="View zoomed to 200% and rotated, with the Navigator panel" width="440" /> | <img src="docs/prints/vista_preto_e_branco.png" alt="The same painting in the black-and-white view" width="440" /> |

<div align="center">
<img src="docs/prints/editor_pincel.png" alt="Brush editor with its test area" width="760" />
<p><em>Brush editor: the test area uses the same engine as the canvas.</em></p>
<img src="docs/prints/pintura_em_rede_2.png" alt="Canvas painted over the network, with a winged character, doodles and Sumi" width="760" />
<p><em>Another day, with Ana: she made Morrigan, from Darkstalkers, and I painted Sumi, DRAW's mascot. Morrigan's silly face is my fault.</em></p>
</div>

## ✨ Features

**Brushes**
- Pen, brush, watercolor, airbrush, marker, eraser, blur and smudge, plus oils with pigment mixing.
- Stroke stabilizer, pen pressure (with an adjustable curve) and tilt.
- Brush editor with tip, texture and sensors, and a live test area.
- Brush import from Photoshop (`.abr`), GIMP (`.gbr`, `.gih`) and Krita (`.kpp`, `.bundle`).
- Favorite brushes on the toolbar, each with its own shortcut and an icon you can draw yourself.
- Shared texture library.

**Layers and color**
- 28 blend modes, opacity, clipping, folders, and masks on layers and folders.
- Vector line layers (*Linework*) with editable nodes.
- Color wheel in several shapes; RGB, HSV, LAB, CMYK and grayscale sliders; named palettes and recent colors.
- Eyedropper with a magnifier that compares the new color with the current one.

**Tools**
- Selection (rectangle, lasso, magic wand), free transform, liquify, crop and multi-color gradients.
- Bucket with gap closing, reference layer and drag-to-fill.
- Shapes: line, rectangle, ellipse, triangle, polygon, star, arrow, heart and more.
- Auto shape: hold the pen still at the end of a stroke and it becomes a line, ellipse, rectangle or triangle.
- Symmetry: mirror, radial, or loose mirror lines, each with its own place and angle.
- Rulers the stroke follows: straight (parallel strokes, or right on the ruler), ellipse and curve. Place several and the stroke takes the nearest one.
- Perspective guides with 1, 2 or 3 vanishing points.
- Rulers on the canvas edges, guide lines and sheet margins that tools snap to.
- Filters: Gaussian blur, hue/saturation and brightness/contrast.

**View and interface**
- Zoom, rotate and flip the view, a navigator and a black-and-white view.
- Reference board with tabs and a saved library; references can also sit loose around your drawing, with notes, crop, mirror and black-and-white.
- Four interface layouts (Classic, Studio, Essential and Immersive), dark and light themes, and a creator to build your own.
- Document tabs, a detachable canvas, and Tab to hide the panels.
- Custom shortcuts, layout profiles and a theme editor.

**Files**
- Native `.draw` format, with autosave.
- Reads and writes `.sai2`, `.psd` and `.psb`; reads `.sai` and `.kra`. DRAW warns you about what each format can't keep; in `.sai2`, for example, masks are saved already applied.
- Imports PNG, JPEG, BMP and WebP; exports PNG, JPEG, BMP and PDF.

**Draw Coop**
- Paint together over a local network or VPN (Tailscale, Radmin, Hamachi), with one person as the host.
- If your connection drops, you return to the same session.
- Everyone in the room needs the same version of DRAW.

## 🛠️ Building from source

You need a C++20 compiler (GCC 12+, Clang 15+ or MSVC 2022), [CMake](https://cmake.org/) 3.20+, [Ninja](https://ninja-build.org/), [Qt 6](https://www.qt.io/) (`Widgets`, `Network` and `Svg`) and [zlib](https://zlib.net/).

**Linux**
```bash
git clone https://github.com/SrShadowy/DRAW.git
cd DRAW
cmake -B build/Desktop_Debug -G Ninja -S .
ninja -C build/Desktop_Debug
./run.sh
```

**Windows.** The script finds your Qt Creator kit, builds, and writes a portable package to `dist\DRAW-Windows-x64.zip`:
```powershell
powershell -ExecutionPolicy Bypass -File Program\scripts\build_windows.ps1
```

**Windows build, from Linux.** Needs `mingw-w64-gcc`, `mingw-w64-binutils`, `cmake`, `ninja`, `curl` and the system's `qt6-base`:
```bash
Program/scripts/build_windows_cross.sh
```

CPU targets, script options and the manual Windows build are covered in the [Portuguese README](README.pt-BR.md#️-como-compilar-e-executar).

**Tests** run without opening a window:
```bash
QT_QPA_PLATFORM=offscreen ctest --test-dir build/Desktop_Debug
```

## 🏛️ How it is built

- **Tiled canvas**: the image is split into 256 × 256 tiles, and only painted areas take up memory.
- **Engine without Qt**: `core/`, `brush/`, `render/` and `io/` do not depend on Qt, so the engine builds, runs and is tested without an interface.
- **Deterministic strokes**: replaying a recorded stroke gives the same pixels, which makes reference-image tests and network painting possible.

| Looking for… | It is in |
|---|---|
| Brush engine | [`Program/src/brush/`](Program/src/brush/) |
| Layers, tiles, undo and redo | [`Program/src/core/`](Program/src/core/) |
| Blend modes and compositing | [`Program/src/render/`](Program/src/render/) |
| File formats and brush import | [`Program/src/io/`](Program/src/io/) |
| Tools | [`Program/src/tools/`](Program/src/tools/) |
| Network painting | [`Program/src/net/`](Program/src/net/) |
| Interface | [`Program/src/ui/`](Program/src/ui/) |
| Tests | [`Program/tests/`](Program/tests/) |

The code comments and most technical documents, such as the [architecture](docs/ARCHITECTURE.md) and the [roadmap](.agentes/ROADMAP.md), are in Portuguese.

## 📖 How DRAW came to be

I started DRAW around the middle of 2026. It was a mix of things: I wanted to make a cool drawing program, to have something like SAI on Linux, and to test my own skills.

At first it wasn't even on GitHub. It was a folder on my machine and a huge list of names, all of them puns: RIP (*Raster Illustrator Program*), POP (*Paint On Pixel*), DOT (*Draw On Tablet*), PAL (*Painting & Art Layers*), TIP (*Tablet Inking Program*)... I only pushed it to a private repository once the list was down to about three. DRAW (*Digital Raster Art Workspace*) was only the working title. It stuck.

<div align="center">
<img src="docs/prints/historia_gato.png" alt="An early version of DRAW on Windows, with a winking cat and the word Work!! in red" width="760" />
<p><em>DRAW in its early days, running on Windows. Vavakin asked for a build, so I switched to my Windows partition, compiled it, made a few fixes and tried it with my tablet. Work!! It used 48.7 MB of RAM, and layer grouping was still garbage.</em></p>
</div>

<div align="center">
<img src="docs/prints/historia_sumi.png" alt="Sketch of Sumi in an early version of DRAW, with the light sketch under the line art" width="760" />
<p><em>A sketch of Sumi, the mascot, from around that time, made in DRAW itself: the rough on a layer at 13% and the line art on top.</em></p>
</div>

One of my favorite bugs: you could pan away from the canvas forever. I only found out when I changed the zoom, it broke, threw me far away and I couldn't find my drawing anymore. Today at least 10% of the canvas always stays in view.

Coop was Vavakin's idea. He asked, just out of curiosity, whether it would be very hard for two people to draw at the same time. I said it depended: both would need the same brushes, so custom brushes might be left out. The first version was done that same day, and custom brushes made it in later.

The code was messy and full of my jokes in the comments. In December I cleaned it all up and opened this repository from scratch, which is why the history looks short.

I use AI a lot for programming, and there are whole functions in here written by it. What goes in and how it has to work is my call. I test by drawing, and so do my friends, over hours of voice calls. What still needs testing is in the [roadmap](.agentes/ROADMAP.md) (in Portuguese), and if something breaks for you, tell me and I'll fix it.

## 🤝 Contributing

Bug reports, ideas and drawings made with DRAW are all welcome in the [issues](https://github.com/SrShadowy/DRAW/issues) and [discussions](https://github.com/SrShadowy/DRAW/discussions), in English or Portuguese. When reporting a bug, include your system, graphics card and tablet model. For code, read the [contribution guide](CONTRIBUTING.md) (in Portuguese) first.

## 🛡️ Independent implementation

DRAW is its own program, not a copy of PaintTool SAI. No proprietary or decompiled code enters the repository; behavior is defined by the project's own [specifications](specs/) and tests. `.sai` and `.sai2` support exists so artists keep access to their own work. See the [clean-room policy](docs/CLEANROOM_POLICY.md) (in Portuguese).

## 🙏 Thanks

**To my guinea pigs**, who used DRAW when it still broke all the time: Caio Carmo, Vavakin (who also came up with coop and founded Tiny Software, a company that may or may not exist), Ana / Maktolina, SmoLL_iCe, Gabi, Tony / Bolonha and Flam. 🐀 And to the "Work!!" cat, who was selected, stretched and skewed without ever complaining. 🐈

DRAW exists because other programs showed the way. None of them is affiliated with this project, and their names belong to their owners.

- **PaintTool SAI** (SYSTEMAX): the starting point, for its lightness, compact interface and stabilizer.
- **Krita**: the main reference for the brush editor.
- **Harmony**: the procedural brushes behind the Sketch mode idea.
- **Clip Studio Paint**: interface ideas such as layer color and the floating selection bar.
- **GIMP** and **MyPaint**: open brush formats and algorithm references for smudging.
- **Adobe Photoshop**: the `.abr` format, a common currency for brushes.
- **Qt, zlib, Noto Sans, CMake and Ninja**: the foundation the program is built on.

## 📄 License

DRAW is free software under the [GNU General Public License v3.0](LICENSE).

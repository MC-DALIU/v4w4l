# V4W4L — ViPER4Windows-style DSP for PipeWire

**English** | [简体中文](README.zh-CN.md)

[![License: GPL-3.0-only](https://img.shields.io/badge/license-GPL--3.0--only-blue.svg)](LICENSE)

A native Linux reimplementation of the **playback-side DSP** of ViPER4Windows 1.0.5.4,
running as a PipeWire filter with a Qt6 control panel. 2-channel only, `.vpf` and
`.irs` compatible, GPL-3.0-only.

Current release: **1.0.0-rc21** — see [Releases](https://github.com/MC-DALIU/v4w4l/releases).

![V4W4L control panel, equalizer page](docs/assets/app-eq-light.png)

## What it does

Eleven ViPER effects plus a level of output protection that the original never had:

| Effect | Notes |
|---|---|
| 18-band equalizer | 65 Hz … 20 kHz, peaking biquads, theoretical response curve shown in the UI |
| ViPER Bass | natural / pure modes, level follows the speaker-size parameter |
| ViPER Clarity | natural (air shelf), OZone+ (presence), X-HiFi (bright) — three distinct curves |
| ViPER Cure+ | level-dependent crossfeed with a high-frequency shelf |
| Tube | asymmetric soft saturation with DC blocking |
| Compressor | threshold / ratio / attack / release / makeup, soft knee |
| Smart Volume | RMS-based leveling with a gain ceiling |
| Reverb | Freeverb-style room / damping / wet / width |
| 3D surround | mid/side width |
| VHE | damped comb network with all-pass cross-feed |
| Convolver | mono / stereo / 4-channel WAV and `.irs`, partitioned FFT |
| Safety limiter | always-on true-peak look-ahead limiter, 4 ms, ceiling −1 dBFS by default |

The safety limiter is an addition, not part of the original: it keeps a heavily
boosted preset (big EQ low-shelf + Bass) from clipping the DAC, and can be
disabled or re-targeted between −12 and 0 dBFS in the settings page.

## Screenshots

| Light | Dark |
|---|---|
| ![Equalizer](docs/assets/app-eq-light.png) | ![Equalizer (dark)](docs/assets/app-eq-dark.png) |

## How it works

```
application ──► v4w_sink (null audio sink) ──► v4wd (PipeWire filter + DSP)
                                                   │
                                                   ▼
                                          default output device
        ▲
        └── v4w-gui (Qt6) ── JSON over a Unix socket ($XDG_RUNTIME_DIR/v4w.sock)
```

`v4wd` creates a virtual sink and moves every playback stream onto it
(`--stream-route`, the default), so the hardware sink stays the system default and
its volume keys keep working. `--takeover` is available for the older
"become the default sink" behaviour.

## Installation

### From source

Dependencies (Arch names): `cmake ninja gcc pkgconf qt6-base fftw libsndfile nlohmann-json pipewire`.

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

System-wide install (`/usr`) plus a systemd user unit and desktop entry:

```bash
sudo cmake --install build          # configure with -DCMAKE_INSTALL_PREFIX=/usr
systemctl --user daemon-reload
systemctl --user enable --now v4w.service
v4w-gui
```

Uninstall the files again without touching your settings:

```bash
systemctl --user disable --now v4w.service
sudo sh packaging/uninstall.sh build/install_manifest.txt
```

Run straight from the build tree instead (no install, no autostart):

```bash
./build/v4wd --stream-route &
./build/v4w-gui
```

### Prebuilt packages

Every tagged release ships native packages built in CI (`.github/workflows/packages.yml`):

| Format | File | Built on |
|---|---|---|
| pacman | `v4w4l-<version>-1-x86_64.pkg.tar.zst` | Arch Linux container |
| deb (Ubuntu) | `v4w4l_<version>_ubuntu24.04_amd64.deb` | Ubuntu 24.04 |
| deb (Debian) | `v4w4l_<version>_debian13_amd64.deb` | Debian 13 (trixie) container |
| rpm | `v4w4l-<version>-1.x86_64.rpm` | Fedora container |

```bash
sudo pacman -U v4w4l-1.0.0rc21-1-x86_64.pkg.tar.zst   # Arch
sudo apt install ./v4w4l_1.0.0.rc21_ubuntu24.04_amd64.deb  # Ubuntu 24.04
sudo apt install ./v4w4l_1.0.0.rc21_debian13_amd64.deb     # Debian 13 (trixie)
sudo dnf install ./v4w4l-1.0.0rc21-1.x86_64.rpm       # Fedora
systemctl --user daemon-reload && systemctl --user enable --now v4w.service
```

The debs are built separately on Ubuntu 24.04 and Debian 13 because their
library package names differ (Ubuntu's t64 transition); pick the one matching
your release. The rpm is built on current Fedora. The packages install the same files as
`cmake --install`, and removing them leaves your settings in `~/.config/v4w` untouched. The pacman recipe lives in
[`packaging/aur/`](packaging/aur/) and the deb/rpm metadata in the CPack block of
`CMakeLists.txt`.

## Using it

- **Presets**: the preset page is a library of files and folders *you* add (Add →
  file/folder). Double-click an entry to load it; “从库中移除” (remove from library)
  hides just that entry instead of dropping the whole folder. Saving overwrites the
  file the current sound came from, and “另存为…” (Save As) is a separate button.
- **Formats**: JSON (`v4w4l-preset` v1/v2) and ViPER `.vpf` import/export. EQ-only
  presets (`v4w4l-eq-preset`) carry the 18 gains and nothing else. See
  [`docs/JSON-FORMAT.md`](docs/JSON-FORMAT.md).
- **Impulse responses**: any `.irs`/WAV the convolver accepts; a missing IR disables
  convolution with a warning instead of failing the whole preset.
- **Reset**: the “重置” button to the left of “保存” asks for confirmation, then
  restores every effect parameter (including the Advanced/Debug tuning) while
  leaving the output device, sample rate, Quantum and safety-limiter settings alone.
- **About page**: version, licence, live backend/target/engine state and a
  “copy diagnostics” button for bug reports.
- **System tray**: closing the window hides it into the tray while audio keeps
  running; the tray menu toggles global bypass, resets effects, opens the About
  page and quits. `v4w-gui --tray` starts hidden (what the optional
  “登录时自动启动” entry uses). Two settings-page toggles control both behaviours;
  neither is stored in a preset.
- **Advanced page**: the left sidebar's “高级” page hosts the internal DSP
  constants (EQ Q, clarity curves, reverb/VHE/Cure+/Tube internals, limiter
  release and margin, …) and a raw JSON patch box. Each field has a slider for
  fast coarse sweeps plus a spin box for exact keyboard input; changes are
  applied to the running audio chain on the next processing block (hot reload,
  no restart). These values belong to the current effect preset: JSON presets
  save and restore them (VPF compatibility export cannot carry them), and the
  top-bar Reset restores their baked defaults. `v4w-gui --debug` jumps to this
  page.
- **High-quality output**: Settings → 输出格式（高音质） selects the engine and
  PipeWire graph sample rate (44.1 / 48 / 88.2 / 96 / 176.4 / 192 / 352.8 /
  384 kHz) and the hardware output sample format (auto, 16/24/32-bit where the
  DAC advertises it). A sample-rate change is saved immediately and applied by
  restarting the backend (the daemon forces the PipeWire graph clock and runs
  the DSP at that rate); the bit-depth choice is applied to the current ALSA
  sink on the fly. Both are app-level settings and never enter presets.

## Build and test

- C++20, CMake + Ninja, Qt6 Widgets/Network/Test, FFTW3f, libsndfile, nlohmann/json.
- 15 CTest cases cover the DSP chain, limiter, `.vpf` parsing, protocol/policy, GUI
  behaviour and offscreen rendering across window sizes and DPI scales.
- The test suite needs no external fixtures: presets are generated at test time.

## Status and limitations

- The DSP is a **behavioural approximation**. It has not been ABX-tested or
  sample-accurately calibrated against the original, and this project does not claim
  to reproduce it bit-for-bit.
- 2-channel playback only; no virtualization or multichannel support.
- PipeWire only (PulseAudio clients work through `pipewire-pulse`).
- The GUI is Chinese-only.
- With the safety limiter disabled, output can exceed full scale and clip at the device.

## Legal

This is an unofficial interoperability project and is **not affiliated with ViPERs
Audio**. The repository contains no ViPER4Windows binaries, impulse responses, presets
or language files, and the program does not read or embed any original EQ values.
See [`docs/LEGAL.md`](docs/LEGAL.md).

Licensed under **GPL-3.0-only** — see [LICENSE](LICENSE).

## Documentation

- [Project plan and decisions](docs/PLAN.md)
- [Reverse-engineered V4W 1.0.5.4 specification](docs/V4W-SPEC.md)
- [JSON configuration format](docs/JSON-FORMAT.md)
- [Release notes and feature matrix](docs/RELEASE.md)
- [Legal boundaries](docs/LEGAL.md)
- [Milestone index (engineering log)](docs/milestones/README.md)

---

[简体中文说明（完整版）](README.zh-CN.md)：安装、使用、构建测试、限制与法律说明的完整中文翻译。

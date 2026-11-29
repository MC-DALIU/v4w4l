# V4W4L — ViPER4Windows-style DSP for PipeWire

[![License: GPL-3.0-only](https://img.shields.io/badge/license-GPL--3.0--only-blue.svg)](LICENSE)

A native Linux reimplementation of the **playback-side DSP** of ViPER4Windows 1.0.5.4,
running as a PipeWire filter with a Qt6 control panel. 2-channel only, `.vpf` and
`.irs` compatible, GPL-3.0-only.

Current release: **1.0.0-rc2**.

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

### Arch Linux (AUR)

`v4w4l` and `v4w4l-git` PKGBUILDs are ready in [`packaging/aur/`](packaging/aur/);
they are not published to the AUR yet.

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

### Flatpak

`packaging/flatpak/` contains a local manifest that builds from a `git archive`
tarball (`packaging/make-source-archive.sh`). It is not published on Flathub.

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
- **Reset**: 预设 → 更多 → 重置全部效果 restores every effect parameter while leaving
  the output device, Quantum and safety-limiter settings alone.
- **About page**: version, licence, live backend/target/engine state and a
  “copy diagnostics” button for bug reports.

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

# V4W4L — Linux 上的 ViPER4Windows 音效（中文）

把 **ViPER4Windows 1.0.5.4** 的播放端音效重写为 Linux/PipeWire 原生实现：
`v4wd` 是一个 PipeWire filter 守护进程，`v4w-gui` 是 Qt6 控制台，两者通过
`$XDG_RUNTIME_DIR/v4w.sock` 上的 JSON 协议通信。仅 2 声道，兼容 `.vpf` 与 `.irs`，
GPL-3.0-only。

**当前版本 1.0.0-rc2**：11 类效果、七页控制界面 + 关于页、始终在线的真峰值安全限幅
（4 ms 前瞻，默认上限 −1 dBFS，可关闭）、预设库与保存/另存为、`.vpf` 导入导出。

### 安装（Arch）

```bash
# 从源码构建
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr
cmake --build build && ctest --test-dir build
sudo cmake --install build
systemctl --user daemon-reload && systemctl --user enable --now v4w.service
v4w-gui
```

卸载（保留 `~/.config/v4w` 中的设置）见上一节。

### 说明

- DSP 是**行为近似**实现，没有与原版做 ABX 或逐样本校准，不宣称完全复刻。
- 仓库不包含任何原版二进制、IRS、预设或语言文件；程序也不读取、不内嵌原版 EQ 数值。
- 安全限幅是本项目新增的保护级；关闭后输出可能越过满刻度并在设备端削波。
- 界面目前只有简体中文，只有 2 声道。

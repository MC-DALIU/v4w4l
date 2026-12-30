# V4W4L — Linux 上的 ViPER4Windows 音效

[English](README.md) | **简体中文**

[![License: GPL-3.0-only](https://img.shields.io/badge/license-GPL--3.0--only-blue.svg)](LICENSE)

把 **ViPER4Windows 1.0.5.4** 的播放端 DSP 重写为 Linux / PipeWire 原生实现：
`v4wd` 是一个 PipeWire filter 守护进程，`v4w-gui` 是 Qt6 控制台，两者通过
`$XDG_RUNTIME_DIR/v4w.sock` 上的本地 JSON 协议通信。仅 2 声道，兼容 `.vpf` 与 `.irs`，
许可为 GPL-3.0-only。

当前版本：**1.0.0-rc22** — 见 [Releases](https://github.com/MC-DALIU/v4w4l/releases)。

![V4W4L 控制台，均衡器页](docs/assets/app-eq-light.png)

## 功能

11 类 ViPER 效果，另加一层原版没有的输出保护：

| 效果 | 说明 |
|---|---|
| 18 段均衡器 | 65 Hz … 20 kHz，峰值型 biquad，界面显示理论响应曲线 |
| ViPER Bass | Natural / Pure 两种模式，强度跟随扬声器口径参数 |
| ViPER Clarity | Natural（空气感）、OZone+（人声存在感）、X-HiFi（明亮）三条不同曲线 |
| ViPER Cure+ | 电平相关的交叉馈送 + 高频收敛 |
| Tube | 非对称软过载 + DC 阻断 |
| 压缩器 | 阈值 / 比率 / 启动 / 释放 / 补偿增益，软拐点 |
| Smart Volume | 基于 RMS 的电平控制，带最大增益上限 |
| 混响 | Freeverb 风格，房间 / 阻尼 / 湿度 / 宽度 |
| 3D 环绕 | mid/side 宽度 |
| VHE | 阻尼梳状网络 + 全通交叉 |
| 卷积器 | 单声道 / 立体声 / 4 声道 WAV 与 `.irs`，分区 FFT |
| 安全限幅 | 始终在线的真峰值前瞻限幅，4 ms，默认上限 −1 dBFS |

安全限幅是本项目新增的，不属于原版行为：它避免"大 EQ 低架 + Bass"这类重度增益预设
把 DAC 推爆，可在设置页关闭，或把上限在 −12 … 0 dBFS 之间调整。

## 截图

| 浅色主题 | 深色主题 |
|---|---|
| ![均衡器](docs/assets/app-eq-light.png) | ![均衡器（深色）](docs/assets/app-eq-dark.png) |

关于页（版本、许可、运行环境与诊断）：

![关于页](docs/assets/app-about-light.png)

## 工作原理

```
应用 ──► v4w_sink（null audio sink）──► v4wd（PipeWire filter + DSP）
                                            │
                                            ▼
                                    默认输出设备
        ▲
        └── v4w-gui（Qt6）── 通过 Unix socket 收发 JSON（$XDG_RUNTIME_DIR/v4w.sock）
```

`v4wd` 创建虚拟 sink 并把每个播放流搬到它上面（`--stream-route`，默认行为），
物理声卡仍然是系统默认设备，音量快捷键照常工作。旧的"接管默认 sink"行为保留为
`--takeover`。

## 安装

### 从源码构建

依赖（Arch 包名）：`cmake ninja gcc pkgconf qt6-base fftw libsndfile nlohmann-json pipewire`。

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

安装到系统（`/usr`），同时装好 systemd 用户单元和桌面菜单项：

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr
cmake --build build
sudo cmake --install build
systemctl --user daemon-reload
systemctl --user enable --now v4w.service
v4w-gui
```

卸载时不会动你的设置：

```bash
systemctl --user disable --now v4w.service
sudo sh packaging/uninstall.sh build/install_manifest.txt
```

不想安装、只想直接运行（无菜单项、无开机自启）：

```bash
./build/v4wd --stream-route &
./build/v4w-gui
```

### 预编译包

每个打标签的版本都会由 CI（`.github/workflows/packages.yml`）构建原生安装包：

| 格式 | 文件 | 构建环境 |
|---|---|---|
| pacman | `v4w4l-<版本>-1-x86_64.pkg.tar.zst` | Arch Linux 容器 |
| deb（Ubuntu） | `v4w4l_<版本>_ubuntu24.04_amd64.deb` | Ubuntu 24.04 |
| deb（Debian） | `v4w4l_<版本>_debian13_amd64.deb` | Debian 13 (trixie) 容器 |
| rpm | `v4w4l-<版本>-1.x86_64.rpm` | Fedora 容器 |

```bash
sudo pacman -U v4w4l-1.0.0rc22-1-x86_64.pkg.tar.zst   # Arch
sudo apt install ./v4w4l_1.0.0.rc22_ubuntu24.04_amd64.deb  # Ubuntu 24.04
sudo apt install ./v4w4l_1.0.0.rc22_debian13_amd64.deb     # Debian 13 (trixie)
sudo dnf install ./v4w4l-1.0.0rc22-1.x86_64.rpm       # Fedora
systemctl --user daemon-reload && systemctl --user enable --now v4w.service
```

两个 deb 分别针对 Ubuntu 24.04 与 Debian 13 构建（两个发行版的 Qt6 / PipeWire 库包名不同，
Ubuntu 24.04 带 `t64` 后缀），请按发行版选择对应的包。安装内容与 `cmake --install` 相同；
卸载这些包不会删除 `~/.config/v4w` 里的设置。
pacman 的 PKGBUILD 在 [`packaging/aur/`](packaging/aur/)，deb/rpm 的元数据在
`CMakeLists.txt` 的 CPack 段落里。

## 使用方法

- **预设库**：预设页是一个由你自己添加的文件/文件夹库（工具栏「添加」→ 文件或文件夹）。
  双击条目加载；「从库中移除」只隐藏该条目，不会把整个文件夹移出库。保存会覆盖当前音效
  的来源文件，「另存为…」是独立按钮。
- **格式**：JSON（`v4w4l-preset` v1/v2）与 ViPER `.vpf` 导入导出；EQ 专用预设
  （`v4w4l-eq-preset`）只含 18 段增益。详见 [`docs/JSON-FORMAT.md`](docs/JSON-FORMAT.md)。
- **脉冲响应**：任意卷积器能读取的 `.irs` / WAV；IR 缺失时只关闭卷积并给出提示，
  不会让整份预设加载失败。
- **重置**：顶栏「保存」左侧的「重置」按钮会先弹出确认对话框，确认后恢复所有效果参数
  （包括「高级」页的调参），但保留输出设备、采样率、Quantum 与安全限幅设置。
- **关于页**：版本、许可、后端/设备/引擎的实时状态，以及「复制诊断信息」按钮，方便反馈问题。
- **系统托盘**：关闭窗口会收进托盘，音频处理不中断；托盘菜单可以切换全局旁路、重置音效、
  打开关于页和退出。`v4w-gui --tray` 表示启动后直接收在托盘里（「登录时自动启动」用的就是它）。
  设置页的两个开关控制这两件事，都不会写进预设。
- **高级页**：左侧导航栏新增「高级」页，承载内部 DSP 参数（EQ Q 值、Clarity 各模式的
  频点/斜率/倍率、混响、VHE、Cure+、Tube、限幅器的释放时间与插值余量等）以及原始 JSON 补丁框。
  每项都有滑块（快速粗调）和输入框（键盘精确输入）；修改在下一个音频处理块即可生效，不需要重启。
  这些参数属于当前音效预设：JSON 预设会保存和恢复它们（VPF 兼容格式不含这些字段），
  顶栏「重置」会把它们恢复为代码默认值。`v4w-gui --debug` 会直接跳到该页面。
- **高音质输出**：「设置 → 输出格式（高音质）」可以选择引擎/PipeWire 图采样率
  （44.1 / 48 / 88.2 / 96 / 176.4 / 192 / 352.8 / 384 kHz）以及硬件输出采样格式
  （自动，或设备支持的 16/24/32-bit）。采样率修改后点「重启后端」生效——守护进程会把
  PipeWire 输出时钟强制到所选采样率并按该采样率运行 DSP；位深则直接作用于当前 ALSA
  输出设备。两者都是应用级设置，不写进预设。

## 构建与测试

- C++20，CMake + Ninja，Qt6 Widgets/Network/Test，FFTW3f，libsndfile，nlohmann/json。
- 15 项 CTest 覆盖 DSP 链、限幅器、`.vpf` 解析、控制协议与策略、GUI 行为，以及在多种
  窗口尺寸与 DPI 缩放下的离屏渲染。
- 测试不需要任何外部夹具：预设文件在测试运行时生成。

## 状态与限制

- DSP 是**行为近似**实现，没有与原版做 ABX 或逐样本校准，本项目不宣称逐比特复刻。
- 仅 2 声道播放；没有虚拟化/多声道支持。
- 只支持 PipeWire（PulseAudio 应用通过 `pipewire-pulse` 兼容）。
- 界面目前只有简体中文。
- 关闭安全限幅后，输出可能越过满刻度并在设备端削波。

## 法律说明

本项目是非官方互操作实现，**与 ViPERs Audio 无任何关联**。仓库不包含 ViPER4Windows 的
二进制、脉冲响应、预设或语言文件；程序也不读取、不内嵌任何原版 EQ 数值。
详见 [`docs/LEGAL.md`](docs/LEGAL.md)。

以 **GPL-3.0-only** 许可发布，见 [LICENSE](LICENSE)。

## 文档

- [项目计划与决策](docs/PLAN.md)
- [V4W 1.0.5.4 逆向规格](docs/V4W-SPEC.md)
- [JSON 配置格式](docs/JSON-FORMAT.md)
- [发布说明与功能矩阵](docs/RELEASE.md)
- [法律边界](docs/LEGAL.md)
- [里程碑索引（工程记录）](docs/milestones/README.md)

# V4W4L 1.0.0-rc22 — 功能与限制

> 日期：2026-12-30
> 许可：GPL-3.0-only
> 状态：功能齐备的 release candidate；已在第二台机器完成源码构建、系统安装与卸载验证（见 M4-33），并在本机完成托盘单实例、KDE Wayland 启用态及包升级验证（见 M4-35～M4-37）；随 GitHub Release 提供 pacman / deb / rpm 三种原生包。

## 功能矩阵

| 模块 | 状态 | 说明 |
|---|---|---|
| PipeWire 虚拟 sink + filter | ✅ | `v4w_sink` / `v4w_filter`，2ch |
| 默认 sink | ✅ | `--stream-route`（默认推荐）；`--takeover` 兼容 |
| 18 段 EQ | ✅ | 65…20k，biquad peaking，理论响应曲线 |
| Compressor | ✅ | threshold/ratio/attack/release/makeup（M4-23 修正） |
| Smart Volume | ✅ | RMS AGC + max gain |
| ViPER Bass | ✅ | low-shelf，Natural/Pure；按扬声器口径校准（M4-22） |
| ViPER Clarity | ✅ | high-shelf，3 种模式 |
| Cure+ | ✅ | level-dependent crossfeed + 高频收敛（M4-23） |
| Tube | ✅ | 非对称软过载 + DC 阻断（M4-23） |
| Reverb | ✅ | Freeverb 风格 |
| 3D Surround | ✅ | mid/side 宽度 |
| VHE | ✅ | 阻尼梳状 + 全通交叉（M4-23） |
| Convolver | ✅ | mono/stereo/4ch WAV/IRS，分区 FFT |
| 安全限幅 | ✅ | 常开真峰值前瞻限幅，默认 −1 dBFS，上限可调 −12…0，可关闭 |
| `.vpf` 导入/导出 | ✅ | 字段越界会回退/夹限（M4-25），不会再整份加载失败 |
| Qt6 GUI | ✅ | 九页：均衡器/音色/动态/空间/卷积/预设/设置/高级/关于 |
| 高级页（内部调参） | ✅ | 70 个内部 DSP 参数 + JSON 补丁；随 JSON 预设保存/加载，顶栏重置恢复默认（M4-49） |
| 默认内部调音 | ✅ | 2026-12-27 用户调校集已固化为 `DebugTuning` 默认值；EQ 预览 Q 跟随 `eq_q`（M4-41） |
| 高音质输出 | ✅ | 采样率 44.1–384 kHz（重启后端生效）+ 硬件位深/格式自动或 16/24/32-bit（实时）；不写入预设（M4-42） |
| 预设库 | ✅ | 用户自选文件或文件夹来源；双击加载；隐藏单项；保存覆盖源文件 |
| Unix socket JSON | ✅ | get/meters/set/set_quantum/load_json/load_preset/load_ir/save_json/save_preset/quit |
| JDSP 互斥 | ✅ | 默认拒绝接管，`--allow-jdsp` 可覆盖 |
| CMake + CTest | ✅ | 15 项测试；干净克隆 0 警告、全部通过 |
| systemd user unit | ✅ | `packaging/v4w.service.in` |
| AUR | ⏸ 待上传 | `packaging/aur/v4w4l` 与 `v4w4l-git` 已本地实测（`makepkg` + 15/15 CTest）；AUR 新账号注册暂停，暂不上传 |
| pacman / deb / rpm | ✅ 发布包 | 标签触发 CI 构建 Arch / Ubuntu 24.04 / Debian 13 / Fedora 原生包并附到 release；Debian 13 与 Ubuntu 24.04 的 deb 分开构建（库包名不同） |
| 与 V4W 的 ABX / 逐样本校准 | ❌ | 未做，因此不宣称复刻 |

## 应用级设置（不写入音效预设）

- `output_safety_enabled`、`output_ceiling_db`：安全限幅开关与上限。
- `preset_label`、`preset_path`：当前音效的显示名与来源文件，仅用于界面显示和“保存覆盖源文件”。
- `quantum`：处理块大小，需重启后端生效。

## 构建/运行

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build build
ctest --test-dir build --output-on-failure

sudo cmake --install build
systemctl --user daemon-reload
systemctl --user enable --now v4w.service
v4w-gui
```

源码归档（只含 git 跟踪文件）：

```bash
sh packaging/make-source-archive.sh 1.0.0-rc2
```

## 已知限制

- 只支持 2ch 与 PipeWire 后端；虚拟化/多声道、真 PulseAudio 后端都未实现。
- 与原版仍是行为近似；`example preset` 这类重低音预设已被安全限幅兜住，但不等于等效原版听感。
- 界面只有简体中文。
- 关闭安全限幅后，输出可能越过满刻度并在设备端削波。
- 三种原生包随 release 提供；AUR 包已就绪，等 AUR 恢复新账号注册后再上传。

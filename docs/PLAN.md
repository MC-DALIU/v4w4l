# ViPER4Windows for Linux — 项目计划（v0.2，范围已确认）

> 项目代号：**V4W4L**（ViPER4Windows for Linux）
> 工作目录：`<repo>`
> 状态：**只做计划与可行性验证，尚未开始写实现代码**
> 证据与参数规格：见 [`V4W-SPEC.md`](./V4W-SPEC.md)

---

## 0. 结论先行

1. **可行**。PipeWire 原生支持“虚拟 sink + 自定义 filter + 手动 link”，
   JDSP4Linux 已经用这套架构跑通；我们不需要内核驱动，也不需要 root。
2. **建议技术栈**：C++20 + CMake + PipeWire `pw_filter` + Qt6 Widgets。
   自研 DSP 核心与 daemon 分离，GUI 通过本地 socket 控制。
3. **先锁定 V4W 1.0.5.4 的真实功能集**：v1.0 做 11 个 DSP 效果 + 基础音量/声道控制，**只做 2ch**。
   它**没有** DDC、频谱扩展、动态系统、Analog-X、差分环绕、独立限幅器——那些是 V4A 的。
4. **按你的选择，虚拟化/多声道后置到 v1.0 之后**；v1.0 的最大工程风险变成
   `.vpf` 预设格式逆向和“专有算法/许可”，而不是虚拟化。
5. 当前机器环境已满足大部分依赖（PipeWire 1.6.9 / Qt 6.11.2 / libsndfile / FFTW），
   只缺 `cmake`、`ninja`、`catch2`。

---

## 1. 先对齐范围：V4W 到底有哪些效果？

你给的是 `V4W_Setup_x64.exe`，本机 Windows 分区里已经安装了 1.0.5.4。我直接读取了
它的控制面板 .NET 元数据和参数结构体，结论如下（详见 `V4W-SPEC.md`）：

### 1.1 真实效果清单

| # | 效果 | 类型 | 备注 |
|---:|---|---|---|
| 1 | Convolver（脉冲反馈） | 线性卷积 | `.irs` 是标准 WAV，支持 4 声道 true-stereo |
| 2 | ViPER Bass（低音） | 非线性/滤波 | Natural / Pure Bass |
| 3 | ViPER Clarity（清晰度） | 谐波/动态 | Natural / OZone+ / X-HiFi |
| 4 | 3D Surround | 空间 | Movie / Freestyle |
| 5 | VHE（耳机核擎） | 空间/混响 | Music / Freestyle，5 档房间 |
| 6 | Reverberation（环境模拟） | 混响 | 9 个预设 + 8 个连续参数 |
| 7 | Equalizer | 滤波 | **18 段**，不是 10 段 |
| 8 | Compressor | 动态 | FET 风格，含 auto/meta 参数 |
| 9 | Smart Volume | AGC | Movie / Freestyle |
| 10 | Cure+（听觉保护） | 动态/保护 | 3 档 |
| 11 | Tube（胆机模拟） | 非线性 | 开关 |
| 12 | 虚拟化 | 空间 | 9 种扬声器布局 + 角度 + 7 种环境；V4W 特有；**post-1.0，不在 v1.0** |
| — | 前置/后置音量、声道平衡、总开关、三种模式 | 基础 | 所有模式共享/独立参数 |

### 1.2 不在这个版本里的效果

以下都是 V4A 的功能，**V4W 1.0.5.4 的参数结构体里没有对应字段**：

- ViPER-DDC
- Spectrum Extension（频谱扩展）
- Dynamic System（动态系统）
- Analog-X
- Differential Surround（差分环绕）
- Speaker Optimization（扬声器优化）
- Master Gate（独立限幅器）

所以“拥有 V4W 全部音效功能”这句话，按你手头的版本，实际是 **12 类**，不是 V4A 的二十多项。
你已选择：**v1.0 先做 11 类、只做 2ch，虚拟化/多声道放到 post-1.0**。
V4A 的 DDC/频谱扩展等也不进 v1.0。

### 1.3 为什么 JDSP4Linux 听起来“差些意思”

JDSP4Linux 是 JamesDSP 的 Linux 移植，DSP 算法、滤波器设计、动态处理曲线都和 ViPER 不同；
它只是“功能看起来类似”。我们的目标不是再做一个 JDSP，而是复刻 ViPER 的**参数语义和听感走向**。
架构上 JDSP 很有参考价值（null sink + `pw_filter` + `link-factory`），但 DSP 不能复用。

---

## 2. 目标与非目标

### 2.1 目标（v1.0）

- **系统级播放处理**：所有走默认输出的应用（浏览器、播放器、游戏、视频会议）都能经过效果链。
- **V4W 1.0.5.4 功能对齐（v1.0 范围）**：11 类效果、三种模式、18 段 EQ、压缩器、混响、卷积、3D Surround、VHE。
- **只做 2ch（耳机/立体声）**：不做多声道虚拟化；相关 UI 可以保留占位，但不承诺 v1.0 可用。
- **参数语义对齐**：滑块范围、默认值、单位、档位、模式差异尽量与 V4W 一致。
- **预设/IRS 兼容**：导入现有 `.vpf` 预设和 `.irs` 脉冲；导出 `.vpf`（至少能回读）。
- **PipeWire 一等公民**：低延迟、无 xrun、设备热插拔、默认设备切换后自动跟随。
- **PulseAudio 兼容**：通过 `pipewire-pulse` 覆盖 PA 应用；不单独维护“真 PulseAudio”后端。
- **无 root、无内核模块、无驱动签名问题**。
- **可维护**：DSP 核心与 PipeWire/Qt 解耦，有单元测试和参考音频回归。

### 2.2 非目标（v1.0 不做）

- 麦克风/录音处理（V4W 本身是播放端 APO）。
- Windows APO/驱动兼容层、Wine 方案。
- 与 V4W **bit-exact**（逐样本相同）。目标改为“测量接近 + ABX 不可区分/偏好不劣化”。
- 移动端/Android。
- 云同步、在线预设市场。
- **虚拟化/多声道**：post-1.0；v1.0 不做 9 种布局、角度矩阵、7 种环境。
- **真 PulseAudio（非 PipeWire）**：post-1.0；v1.0 只保证 `pipewire-pulse`。

---

## 3. 现有方案对比

| 方案 | 做法 | 优点 | 致命问题 |
|---|---|---|---|
| Viper4Linux | GStreamer + 私有 `libviperfx.so`（V4A 引擎） | 现成的 ViPER 算法 | 2018 年后停更；私有 x86_64 二进制，依赖旧环境；你实测不可用；不可维护/不可再分发 |
| JDSP4Linux | PipeWire `pw_filter` + null sink；PA 用 GStreamer | 活跃、架构正确 | DSP 是 JamesDSP，不是 V4W；功能/听感不同 |
| EasyEffects | PipeWire + LV2 宿主 | 成熟、插件多 | 不是 V4W；没有 V4W 模式/预设/虚拟化语义 |
| Wine 跑 V4W | Windows APO 在 Wine 里加载 | 理论上原样 | APO 依赖 audiodg/驱动，Wine 不支持；不可系统级 |
| 直接搬 `ViPER4Windows.dll` | 逆向/加载 DLL | 声音最像 | 专有二进制、x64 Windows PE、依赖驱动；法律/可移植性都不可行 |
| **本项目** | 自研 DSP + PipeWire 原生 filter | 可控、可维护、低延迟、可分发 | 工作量大；`.vpf` 格式需逆向；虚拟化后置 |

结论：**没有现成可复用的“V4W Linux 实现”**。JDSP 的 PipeWire 集成是唯一值得借鉴的工程骨架，
DSP 必须自己写（或 clean-room 重写）。

---

## 4. 技术选型

### 4.1 推荐方案

| 层 | 选择 | 理由 |
|---|---|---|
| 语言 | C++20 | PipeWire/ALSA/FFT 生态原生；DSP 性能可控；与 ViPERFX_RE 参考代码同语言 |
| 构建 | CMake + Ninja | 跨发行版；Qt/ PipeWire 都好找 |
| 音频后端 | PipeWire `pw_filter`（自定义 filter 节点） | 最低延迟、参数可实时更新、IR/预设切换不用重载整条链、进程隔离 |
| 虚拟 sink | `support.null-audio-sink` + `link-factory` | JDSP 验证过的稳定做法；WirePlumber 能识别 |
| GUI | Qt6 Widgets | 与 V4W 的密集滑块/对话框最匹配；本机已装 6.11.2 |
| IPC | Unix socket + JSON-RPC | 简单、可测试、Flatpak 友好；后续可加 D-Bus |
| DSP 基础库 | libsndfile, FFTW3, libsamplerate/soxr | 读 IRS、FFT 卷积、重采样 |
| 测试 | Catch2 + Python(numpy/scipy) 分析脚本 | 单元测试 + 频响/THD/瀑布图 |
| 配置 | JSON（nlohmann/json） | 易读、易迁移；`.vpf` 作为兼容层 |

### 4.2 为什么不只用 `module-filter-chain` + LV2

`module-filter-chain` 很香：PipeWire 自带虚拟 sink、自动路由、内建 convolver/sofa/biquad。
但它有三个硬限制：

1. **动态控制不自然**：改参数要走 PipeWire `Props`/`set-param`，批量更新和预设切换容易爆音/延迟。
2. **IR/预设切换**：LV2 state 或 config 变更往往要重建节点，产生音频空洞。
3. **故障域**：插件跑在 PipeWire 进程里，一个 DSP bug 可能拖垮整个音频服务。

自研 `pw_filter` 虽然多写几百行 PipeWire 代码，但换来：
- 参数更新走自己的无锁快照；
- IR 在后台线程加载/重采样，RT 线程只做交叉淡化；
- daemon 崩了只影响自己的节点，重启即可；
- 可以做 per-app 路由、设备跟随、meter 等产品化功能。

**备选**：把 DSP 核心同时编译成 LV2 插件（phase 6），方便 Carla/Ardour/EasyEffects 用户，
但 v1.0 不作为主路径。

### 4.3 为什么不选 GStreamer

Viper4Linux/JDSP 的 PulseAudio 路径都用 GStreamer，能跑，但：
- 时钟/延迟控制不如 PipeWire 原生；
- pipeline 状态机复杂，设备切换/暂停恢复容易出问题；
- 额外依赖大。

PipeWire 是 Manjaro/Arch 的默认，直接用它。

### 4.4 PulseAudio 策略

- **PipeWire 上的 PulseAudio 应用**：`pipewire-pulse` 自动走 PipeWire graph，
  我们的虚拟 sink 对它们完全透明。这是主路径。
- **真正的 PulseAudio（非 PipeWire）**：你已确认 v1.0 不做。若以后需要，可选：
  - 方案 A：LADSPA 版 `libv4w` + `module-ladspa-sink`（控制端口有限）；
  - 方案 B：`module-pipe-sink` + daemon 读写 FIFO（延迟/时钟差）；
  - 方案 C：GStreamer 元素（JDSP 路线）。
  - 三条都不如 PipeWire 干净，放到 post-1.0。

---

## 5. 架构

### 5.1 组件

```
┌──────────────────────────────────────────────────────────────┐
│                        v4w-gui (Qt6)                         │
│  主窗口 / 18 段 EQ / 压缩器 / 混响 / 3D / VHE / 托盘 / 预设    │
└───────────────────────────┬──────────────────────────────────┘
                            │ JSON-RPC over Unix socket
┌───────────────────────────▼──────────────────────────────────┐
│                        v4wd (daemon)                          │
│  ┌─────────────┐  ┌──────────────┐  ┌─────────────────────┐  │
│  │ Preset/Config│  │ PipeWire     │  │ DSP chain (libv4w)  │  │
│  │ Store        │  │ Router       │  │ 11 effects + virt.  │  │
│  └─────────────┘  └──────┬───────┘  └──────────┬──────────┘  │
└──────────────────────────┼─────────────────────┼─────────────┘
                           │                     │
                  ┌────────▼────────┐   ┌────────▼─────────┐
                  │ v4w_sink        │   │ pw_filter node   │
                  │ null-audio-sink │──▶│ RT process       │
                  │ Audio/Sink      │   │ FL/FR ... 8ch    │
                  └────────┬────────┘   └────────┬─────────┘
                           │ apps                 │
                           ▼                      ▼
                     播放器/浏览器          默认输出设备/耳机
```

### 5.2 启动流程

1. `v4wd` 连接 PipeWire，创建 `v4w_sink`（null-audio-sink，`media.class=Audio/Sink`，
   `node.virtual=true`，`audio.position=FL,FR`）。
2. 创建 `pw_filter` 节点（`media.category=Filter`，`node.passive=true`），
   添加输入/输出端口（FL/FR；多声道时 8 个）。
3. 用 `link-factory` 把 `v4w_sink` 的 monitor 输出连到 filter 输入；
   把 filter 输出连到当前默认 sink（或用户指定的目标设备）。
4. 记住原默认 sink，把 `default.audio.sink` 指向 `v4w_sink`；
   GUI 显示“正在接管系统输出”，退出时恢复。
5. 监听 registry：设备热插拔、默认设备变化时，重新 link 输出端。
6. GUI 连上后拉取完整状态；之后增量推送参数。

### 5.3 路由模式

| 模式 | 行为 | 适用 |
|---|---|---|
| 全局接管（默认） | 把 `v4w_sink` 设为默认 sink，所有应用走效果链 | 大多数用户 |
| 按应用 | 不改默认 sink，只把选中应用的 `target.node` 元数据指向 `v4w_sink` | 只想处理音乐/视频 |
| 旁路 | 不接管，filter 只做直通 | 调试/对比 |

实现上参考 JDSP：用 `pw_metadata_set_property` 设置 `target.node`/`target.object`；
全局模式则设置默认 sink metadata，并监听 WirePlumber 的改动。

### 5.4 设备跟随/热插拔

- 监听 `pw_registry` 的 Node/Device 事件；
- 记录“目标 sink”的 `object.serial`，默认设备变化时重新 link；
- 拔耳机时若目标消失，回退到当前默认 sink，并提示 GUI；
- 禁止把 filter 输出 link 回 `v4w_sink`（防自激）。

### 5.5 延迟

- PipeWire quantum 建议 128/256/512 frames；默认 256 @48k ≈ 5.33ms。
- 卷积器用“头部零延迟 + 分区 FFT 尾部”，报告实际 latency。
- 卷积/重采样可能增加延迟；在 GUI 显示“当前延迟”，对应 V4W 的 latency 设置。
- 目标：48k/2ch/256 下，整条链 **≤ 10ms**（不含设备自身缓冲），CPU ≤ 单核 5%。
- **场景可选**：GUI 提供“音乐（默认）/电影/游戏/自定义”四档；音乐优先音质，
  游戏优先低延迟，电影优先稳定/长尾。场景只改 latency/卷积质量，不改效果参数。
- V4W 的 1024/2048/4096/8192/16384 档位映射为“卷积/3D 质量档”，
  不是直接等于 PipeWire quantum；具体映射 M0 确认。

### 5.6 实时（RT）规则

- `pw_filter` 的 process 回调中**禁止**：malloc/free、锁、文件 IO、日志、GUI 调用、异常。
- 参数用双缓冲/RCU 快照：GUI 线程写新快照，RT 在 block 边界原子交换；
  增益/pan 做 5–20ms 平滑，避免 zipper noise。
- IR 加载/重采样在 worker 线程；完成后用交叉淡化替换卷积器。
- EQ/压缩器系数在非 RT 线程计算；RT 只读系数。
- 开启 FTZ/DAZ（x86）防 denormal；输入 NaN/Inf 保护；DC blocker。
- 采样率/声道数变化：停止 filter，重建，重新 link；不要原地改 buffer 大小。

### 5.7 参数/预设更新

- GUI 每次拖动滑块 → JSON-RPC `set_param`（带版本号/序列号）；
- daemon 合并到“待应用快照”，在下一个 block 边界生效；
- 预设切换：一次性提交整棵参数树，避免中间态爆音；
- 所有参数有 `min/max/default/step/unit` 元数据，GUI 从 daemon 拉取，避免前后端写死。

### 5.8 故障处理

- PipeWire 断开：daemon 进入重连循环，GUI 显示“等待 PipeWire”；
- filter 创建失败：回退直通，GUI 报错；
- IRS 丢失：保持上一个 IR/旁路，GUI 标红；
- 默认 sink 恢复失败：提供 `v4wctl restore` 手动恢复。

---

## 6. DSP 效果实现

### 6.1 总表

| 效果 | 关键参数 | 实现思路 | 参考 | 难度 | 阶段 |
|---|---|---|---|---|---|
| 前置/后置音量、pan | dB、L/R | 增益 + 平衡律 + 平滑 | 通用 | ★ | M2 |
| 18 段 EQ | 18×gain | 待定 IIR peaking 级联或 FIR；先提取频点/Q | V4W IL + 测量 | ★★ | M2 |
| Compressor | threshold/knee/ratio/attack/release/makeup/auto/meta | FET 增益计算器 + 软拐点 + 程序相关 | ViPERFX_RE `FETCompressor` | ★★★ | M2 |
| Smart Volume | strength/max gain/target | AGC + 峰值/RMS 检测 + limiter | `PlaybackGain`/`SoftwareLimiter` | ★★ | M2 |
| Convolver | IR、gain、true-stereo | 分区 FFT 卷积；WAV 读取/重采样；4ch 矩阵 | `Convolver`/`PConvSingle` | ★★★ | M3 |
| Reverb | size/damping/density/bandwidth/decay/predelay/early/wet | Freeverb/CRevModel 结构；9 预设 | `Reverberation`/`CRevModel` | ★★ | M3 |
| ViPER Bass | speaker size、factor、mode | 低频搁架/动态低音 + 谐波 | `ViPERBass`/`Subwoofer` | ★★ | M3 |
| ViPER Clarity | mode、factor | 高频激励/谐波/动态 EQ | `ViPERClarity`/`Harmonic` | ★★ | M3 |
| Cure+ | level | 动态限幅/极端频段保护 | `Cure` | ★★ | M3 |
| Tube | on/off | 波形整形 + 偏置/滤波 | `TubeSimulator` | ★★ | M3 |
| 3D Surround | stereo/image | 早期反射/相位去相关/立体声拓宽 | `Stereo3DSurround` | ★★★ | M4 |
| VHE | room size | 多抽头延迟/混响/HRTF 近似 | `VHE` | ★★★ | M4 |
| 虚拟化（post-1.0） | 9 布局、9×9 角度、7 环境、dry、pre/post | SOFA HRIR + 早期反射 + 下混/上混；需逆向 | 无现成；需研究 | ★★★★★ |  backlog |

### 6.2 关键说明

**Convolver**
- `.irs` 是 WAV，用 libsndfile 读；24-bit/48k 样本已确认。
- 会话采样率不同则重采样（soxr 高质量，离线；或 libsamplerate）。
- 4 声道按 true-stereo：`L_out = L_in*LL + R_in*RL`，`R_out = L_in*LR + R_in*RR`（通道顺序待确认）。
- 分区卷积：头部小分区保证低延迟，尾部大分区省 CPU；IR 换用交叉淡化。
- IR gain 用 dB 映射，和 V4W 的 “样本能量” 对齐。

**18 段 EQ**
- 参数数组是 `float[18]`，UI 是 18 个垂直滑块。
- 频点/Q/滤波器类型未知；M0 从 `frmEqualizer` IL、`ViPER4Windows.dll` 反汇编和实测确定。
- 如果是固定频点 graphic EQ，用 18 个 peaking biquad 级联即可；如果是 FIR，则用 FFT 卷积。
- “实时调节”开关对应 V4W 的 `EQUALIZER_REALTIME_ADJUST`，影响系数更新方式/CPU。

**Compressor**
- V4W 的参数与 ViPERFX_RE 的 `FETCompressor` 高度一致（threshold/knee/ratio/attack/release/
  makeup/auto knee/auto gain/auto attack/auto release/no clip/knee mult/max attack/max release/
  crest/adapt）。
- 先按 `FETCompressor` 的增益计算器/软拐点实现，再用 V4W 的静态曲线校准。
- “No Clip” 是输出限幅/软削波；meta 参数只 Freestyle 有。

**Smart Volume**
- 类似 AGC：检测输入电平，缓慢调整增益到目标；限制最大增益；峰值限幅。
- 参数：控制力度、最大倍数、期望音量（dB）。
- 要和 V4W 的“响应速度/抽吸感”对齐，需要听感 + 电平阶跃测试。

**Bass / Clarity / Cure / Tube**
- 这四类是 ViPER 的“味道”核心，ViPERFX_RE 有对应类；先理解其滤波器/谐波结构，
  再 clean-room 重写（或确认许可后移植）。
- Bass 的 speaker size 影响低通/搁架频率；Natural/Pure 是两种谐波/动态策略。
- Clarity 的 OZone+/X-HiFi 是不同谐波/动态；不是简单的高频增益。
- Cure 是对极端频段的动态保护，不是固定 EQ。
- Tube 是轻度过载/偶次谐波 + 输出滤波。

**3D Surround / VHE**
- 3D Surround：stereo/image 两个参数，可能是早期反射/相位去相关/中频提取。
- VHE：5 档房间，可能是多抽头延迟 + 混响 + 交叉馈送；ViPERFX_RE 的 `VHE` 可实现。
- 二者在 Freestyle 可同时开；Music 只有 VHE，Movie 只有 3D。

**虚拟化（post-1.0）**
- 已确认 v1.0 不做；见 `V4W-SPEC.md` 第 7 节的风险说明。
- post-1.0 再评估“控件兼容 + SOFA HRIR/房间早期反射”的可用版本。
- 如果以后做 5.1/7.1，需要多声道端口和通道映射。

**链序**
- 先用假设链序实现，再用“单效果 + 组合效果”的黑盒测量/反汇编校正。
- 链序错误会导致压缩器/ EQ/ 3D/VHE 的听感明显不同，必须校准。

---

## 7. 兼容性设计

### 7.1 预设

- **原生格式**：JSON，字段与 `_ParamOfBaseSystem`/`_ParamOfMusicMode`/`_ParamOfMovieMode`/
  `_ParamOfFreestyle` 一一对应；带 `schema_version`。
- **`.vpf` 导入/导出**：M0 反编译 `frmMain`/`ConfigProxy` 的序列化；先支持导入，
  再支持导出；round-trip 测试（导入→导出→再导入，参数一致）。
- **`.vpf` 缺失字段**：按模式默认值补齐；未知字段保留（向前兼容）。
- **IRS 路径**：`.vpf` 里存的是 Windows 绝对路径（`C:\Program Files\...`）。
  导入时只取文件名，在 Linux 的 IRS 搜索路径里找；找不到则提示用户重新选择。
- **预设目录**：`~/.local/share/v4w/presets/`，支持用户自建子目录。

### 7.2 IRS

- 搜索路径：`~/.local/share/v4w/irs/`、`~/.config/v4w/irs/`、用户自定义；
- 支持 WAV PCM 16/24/32、单声道/立体声/4 声道；
- 采样率不匹配时重采样，缓存重采样结果（按 IR 文件 mtime + 目标 rate）；
- 文件名/路径大小写、中文/空格要能处理。

### 7.3 模式

- Music/Movie/Freestyle 三套独立参数，切换模式不丢参数；
- UI 根据模式显示/隐藏效果（与 V4W 一致）；
- 预设可以绑定模式（V4W 托盘菜单有“模式”字段）。

### 7.4 语言/术语

- 默认中文，提供英文；术语尽量沿用 V4W 的 `.lan` 翻译（“脉冲反馈”“耳机核擎”“醇氧+”等）；
- 语言文件不直接复制 V4W 的 `.lan` 进仓库（版权/许可），但可参考术语；
- Qt Linguist `.ts` → `.qm`。

### 7.5 通道/采样率

- v1.0 **只做 2ch**（耳机/立体声），这是你的主场景；
- 虚拟化/多声道布局需要 4/6/8ch，放到 post-1.0；v1.0 不暴露相关 UI（或只显示“未实现”）；
- 采样率 44.1/48/88.2/96/192kHz；内部 float32，必要时 64-bit 系数；
- 通道数/采样率变化时重建链路，不原地改。

### 7.6 延迟档位

- GUI 提供“场景”选择：**音乐（默认）**、电影、游戏、自定义；
  每档映射到 PipeWire quantum + 卷积分区 + 重采样质量；
- 音乐：256 frames @48k，高质量卷积，优先音质；
- 游戏：128/256 frames，短分区/低延迟卷积，优先响应；
- 电影：512 frames，长尾卷积，优先稳定；
- 自定义：用户直接选 quantum 和卷积档；
- 显示当前实际延迟（PipeWire + DSP）。

---

## 8. 路线图

> 估算是“一个人 + AI 辅助、每天有效 4–6 小时”的量级；不是承诺。
> 每个里程碑都有可验收的产出，避免“写了很久但听不出对”。

### M0 — 规格锁定与工具链（约 3–5 天）

**任务**
- 反编译控制面板，提取：所有滑块的 min/max/default/step、EQ 频点/Q、模式默认值；
- 解码 `.vpf` / `LocalPreset.bin` / `EffectConfig.bin`；
- 用 `frmLatency` 确定滤波长度/延迟映射；
- 反汇编 `ViPER4Windows.dll`，确认效果链顺序；
- 写 `docs/SPEC.md`（可执行的参数表 + JSON schema）；
- 搭 Windows 参考录制工具（见 §9.2）；
- 安装 `cmake/ninja/catch2`，跑通一个最小 PipeWire filter demo。

**验收**
- 参数表覆盖 100% 字段，含范围/默认值/单位；
- 3 个 `.vpf` 样本可解析并转 JSON，再转回 `.vpf` 参数一致；
- 最小 demo 能把系统声音经 filter 直通到耳机，`pw-top` 无 xrun。

### M1 — 音频骨架（约 1–2 周）

**任务**
- `v4wd`：PipeWire 连接、虚拟 sink、filter、link、默认 sink 接管/恢复；
- `v4w-gui`：Qt6 主窗口骨架、托盘、连接 daemon、显示状态；
- JSON-RPC、配置存储、日志；
- 直通/旁路、音量/pan（先做最简单的）；
- 设备热插拔、默认设备切换；
- systemd user service、安装脚本。

**验收**
- 浏览器/MPV/Spotify 声音都经过 `v4w_sink`；
- 退出 daemon 后默认 sink 恢复，无“静音/找不到设备”；
- 48k/2ch/256 下直通 null test 通过（bit-exact 或 ≤ -120dB 残差）；
- 连续播放 1 小时无 xrun/崩溃。

### M2 — 核心效果（约 2 周）

**任务**
- 18 段 EQ（含 UI/曲线/预设）；
- Compressor（含 auto/meta）；
- Smart Volume + 输出限幅/no-clip；
- 前置/后置音量、pan、总开关；
- 参数平滑/无爆音；
- 与 V4W 的静态曲线/频响对比。

**验收**
- EQ 每个频点增益误差 ≤ ±0.5dB（与 V4W 测量对比）；
- 压缩器静态曲线（输入-输出）误差 ≤ ±0.5dB，attack/release 趋势一致；
- 拖动滑块无 zipper noise/爆音；
- CPU（48k/2ch/256）≤ 单核 2%（仅 M2 效果）。

### M3 — 音色与时间效果（约 2–3 周）

**任务**
- Convolver（WAV/4ch/重采样/IR gain/切换淡化）；
- Reverb（9 预设 + 8 参数）；
- ViPER Bass、Clarity、Cure、Tube；
- `.vpf` 导入/导出、预设管理、模式切换；
- 与 V4W 的 ABX/测量。

**验收**
- IRS 卷积 null test：与参考卷积结果残差 ≤ -100dB；
- Reverb RT60/频响与 V4W 同预设偏差 ≤ 10–15%；
- Bass/Clarity/Cure/Tube 在 ABX 中“不差于 V4W”（目标，不保证全胜）；
- 预设 round-trip 100% 字段一致。

### M4 — 3D Surround / VHE（2ch，约 1–2 周）

**任务**
- 3D Surround（stereo/image）；
- VHE（5 档房间）；
- 2ch 下的早期反射/去相关/立体声拓宽；
- 与 V4W 的声场宽度、ITD/ILD、ABX 对比。

**验收**
- VHE/3D 的声场宽度、ITD/ILD 趋势与 V4W 同向；
- 开关/档位切换无爆音；
- 不引入明显相位/梳状滤波问题；
- 若某项不达标，可单独 disable，不影响其他效果。

> 虚拟化/多声道是 **post-1.0 backlog**：9 布局、角度矩阵、7 环境、SOFA HRIR。
> 预计额外 1–3 周，且需要 Windows 参考录制；不影响 v1.0 交付。

### M5 — 产品化（约 1–2 周）

**任务**
- UI 完整对齐 V4W（三模式、所有对话框、托盘、延迟设置）；
- 中英文翻译、主题/高 DPI；
- AUR PKGBUILD、Flatpak（可选）、`.desktop`、图标；
- 文档/故障排查/卸载；
- 性能/稳定性/安全收尾。

**验收**
- 全新安装 → 启动 → 出声 ≤ 3 步；
- 卸载干净（服务、socket、配置保留策略明确）；
- 1 小时混合负载（浏览器+游戏+视频）无 xrun/崩溃；
- 通过 `shellcheck`/`clang-tidy`/单元测试。

### 总估算

| 阶段 | 乐观 | 保守 |
|---|---:|---:|
| M0 | 3 天 | 5 天 |
| M1 | 1 周 | 2 周 |
| M2 | 1.5 周 | 2.5 周 |
| M3 | 2 周 | 3 周 |
| M4 | 1 周 | 2 周 |
| M5 | 1 周 | 2 周 |
| **合计** | **~7 周** | **~13 周** |

> post-1.0 的虚拟化/多声道另计 1–3 周；真 PulseAudio 后端另计 1–2 周。

> v1.0 的 M4 只包含 2ch 的 3D Surround / VHE；虚拟化不在关键路径上。

---

## 9. 测试与验收

### 9.1 测试层级

| 层级 | 内容 | 工具 |
|---|---|---|
| 单元 | biquad、FFT 卷积、压缩器增益计算、重采样、V4W 参数映射 | Catch2 |
| 组件 | 单效果频响/THD/阶跃/脉冲 | Python + numpy/scipy |
| 集成 | PipeWire 虚拟 sink、link、设备切换、暂停/恢复 | `pw-cat`、`pw-top`、脚本 |
| 参考 | 与 V4W 的 golden capture 对比（11 效果 + 3D/VHE） | Windows 录制 + 离线分析 |
| 主观 | ABX、偏好测试 | `abx` 脚本/foobar2000 ABX |
| 稳定性 | 1h/8h soak、xrun、内存/CPU | `pw-top`、`time`、valgrind/ASan |

### 9.2 Windows 参考录制工具（M0 交付）

目的：在 Windows 上把 V4W 处理后的声音录成 WAV，作为 Linux 实现的“金标准”。

两种做法：

1. **WASAPI loopback（推荐，无需虚拟声卡）**
   - 小工具（C# + NAudio）枚举默认 render device，`WasapiLoopbackCapture` 录到 WAV；
   - 同时播放测试信号（`ffplay`/`play`），V4W 挂在默认设备上；
   - 输出 48k/32f 或 48k/24bit WAV。
2. **虚拟声卡（VB-Cable/VoiceMeeter）**
   - 把 V4W 输出路由到虚拟设备，再用 ffmpeg/audacity 录；
   - 适合没有开发环境的情况。

测试信号集：

- 20Hz–20kHz 对数扫频（5–10s）
- 粉红噪声（30s）
- 狄拉克脉冲
- 多音（100Hz/1kHz/10kHz）
- 1kHz 正弦，-20/-6/0 dBFS 阶跃
- EBU R128 测试片段（或用粉噪）

每个效果单独开、以及典型组合，导出 3–5 个预设的参考文件。
这些 WAV 只在本机分析，不进仓库（避免版权/体积）。

### 9.3 关键指标

- 频响：20Hz–20kHz，1/12 oct 平滑，±0.5dB（线性效果）
- THD/THD+N：1kHz，-6dBFS，对比 V4W
- 压缩器：静态曲线、attack/release 时间常数、增益缩减
- 混响：RT60、早期/晚期比、频响
- 空间（3D/VHE）：ITD/ILD、串音、声场宽度趋势
- 延迟：loopback 脉冲，P50/P99
- 稳定性：xrun/1h、CPU、内存

### 9.4 CI

- GitHub Actions/Gitea：Ubuntu 容器装 PipeWire + 头less null sink；
- 单元测试 + 离线 DSP 测试（不需要声卡）；
- 集成测试用 `pipewire` + `pw-cat` + `support.null-audio-sink`；
- 不在 CI 跑主观测试。

---

## 10. 风险与法律

| 风险 | 影响 | 应对 |
|---|---|---|
| 虚拟化（post-1.0）算法未知 | 以后做多声道时无法“完全还原” | v1.0 不受影响；post-1.0 再做控件兼容 + HRTF 近似，需要 Windows 参考录制 |
| V4W 专有算法/许可 | 不能公开分发衍生代码/素材 | clean-room；不打包 V4W 二进制/IRS/预设；GPLv3/MIT 明确；注明非官方 |
| ViPERFX_RE 许可不清晰 | 直接移植有法律风险 | 只作行为参考；如移植需确认 GPLv2 覆盖范围并合规 |
| 听感“差些意思” | 用户不满意 | 以 V4W 参考录制 + ABX 为准，不靠“我觉得像” |
| PipeWire 路由/默认设备竞争 | 无声/双声/切设备失败 | 参考 JDSP 的 metadata/link 策略；集成测试覆盖热插拔/暂停恢复 |
| 延迟/CPU | 游戏/视频不可用 | 分区卷积、SIMD、可选低延迟档；默认 256 |
| 发行版依赖/Flatpak | 安装困难 | 先 AUR；Flatpak 后置；提供源码构建 |
| 代理不稳定 | 拉取依赖/参考代码失败 | 本地缓存/镜像；节点挂掉立即通知你 |

### 法律底线

- 不把 `ViPER4Windows.dll`、`ViPER4WindowsCtrlPanel.exe`、`.irs`、`.vpf`、`.lan`
  放进仓库/安装包；
- 不反编译后直接复制大段代码；算法用公开文献/黑盒测量重写；
- 项目名不冒充官方，README 注明 “not affiliated with ViPERs Audio”；
- 如果未来公开分发，建议做一次 license review。

---

## 11. 环境、依赖与目录

### 11.1 当前环境

```
OS:        Manjaro Linux (Arch-like)
Kernel:    6.18.55-1-MANJARO
PipeWire:  1.6.9 (pipewire-pulse 15.0.0)
Qt:        6.11.2
GCC:       16.2.1
已装:      libpipewire-0.3, Qt6 Widgets/Quick/DBus, libsndfile, fftw3,
           libsamplerate, rubberband, dbus-1
缺失:      cmake, ninja, catch2
```

建议安装（**尚未执行**，等你确认）：

```bash
sudo pacman -S --needed cmake ninja catch2 nlohmann-json cli11 \
  qt6-base qt6-tools libpipewire libsndfile fftw libsamplerate soxr
```

### 11.2 目录规划

```
viper4linux-ng/
├── README.md
├── docs/
│   ├── PLAN.md          # 本文
│   ├── V4W-SPEC.md      # 逆向规格/证据
│   └── DECISIONS.md     # 后续架构决策记录（ADR）
├── src/
│   ├── core/            # libv4w：DSP、参数、预设编解码（无 PipeWire/Qt 依赖）
│   ├── daemon/          # v4wd：PipeWire、路由、IPC、配置
│   ├── gui/             # v4w-gui：Qt6
│   └── cli/             # v4wctl
├── tests/
│   ├── unit/
│   ├── integration/
│   └── golden/          # 本地参考音频（gitignore）
├── assets/              # 图标、翻译、桌面文件
├── packaging/           # PKGBUILD、Flatpak、systemd
├── tools/               # vpf codec、IR 重采样、Windows capture kit
├── _vendor/             # 本地分析用，gitignore（V4W 安装副本/样本）
└── research/            # 参考项目 clone，gitignore
```

### 11.3 代码边界

- `src/core` 不 include PipeWire/Qt；只依赖标准库 + libsndfile/FFTW/soxr；
- `src/daemon` 不 include Qt；只依赖 core + PipeWire + JSON；
- `src/gui` 只通过 IPC 与 daemon 通信，不直接碰 PipeWire；
- 这样 core 可以单独跑测试、以后包成 LV2。

---

## 12. 已确认的决策（2026-11-15）

| 项 | 决策 |
|---|---|
| 范围 | **严格 V4W 1.0.5.4**；v1.0 做 11 个 DSP 效果 + 基础控制；不加 V4A 扩展 |
| 虚拟化/多声道 | **post-1.0**；v1.0 只做 2ch，虚拟化/9 布局/角度矩阵不做 |
| PulseAudio | **PipeWire 优先**；PA 应用通过 `pipewire-pulse`；不做真 PA 后端 |
| 预设/IRS | **必须兼容 `.vpf` + `.irs`**；`.vpf` 要能导入，尽量能导出 |
| UI/分发 | **Qt6 原生 + AUR/Flatpak + GPLv3** |
| 参考测试 | **可以配合 Windows capture**；M0 交付 capture kit |
| 主场景 | **可选**：音乐（默认）/电影/游戏/自定义；不锁死单一场景，默认音乐优先 |

### 已开工

- 主场景改为 **可选**，默认音乐优先；不再锁死单一场景。
- M0 已开始：构建环境、`.vpf` 解码、参数表、最小 PipeWire 直通 demo。

---

## 13. 下一步（决策已确认）

1. 冻结 v1.0 范围（本文第 12 节）。
2. 安装构建依赖（`cmake`/`ninja`/`catch2` 等），初始化 git 仓库/目录。
3. **M0**：
   - 反编译控制面板，产出完整参数表（范围/默认值/单位/EQ 频点）；
   - 解码 `.vpf` / `LocalPreset.bin` / `EffectConfig.bin`，写 codec 原型 + round-trip；
   - 反汇编 `ViPER4Windows.dll` 确认效果链顺序；
   - 做最小 PipeWire filter demo（直通，`pw-top` 无 xrun）；
   - 交付 Windows capture kit（测试信号 + 录制工具 + 预设清单）。
4. **M1**：daemon + GUI 骨架，系统声音“经过我们但不改变”。
5. 之后按 M2–M5 推进，每个里程碑给你可试听的构建。

---

## 14. 里程碑文档约定

- 每完成一个可验收的进度，新增一篇独立文档：
  `docs/milestones/M<阶段>-<两位序号>-<英文短名>.md`
- **不覆盖历史文档**；需要修正时在文末追加 `## 补记（YYYY-MM-DD）`。
- 每篇包含：目标、完成内容、证据/验收、产物、限制/风险、下一步。
- 新增后更新索引：[`docs/milestones/README.md`](milestones/README.md)。
- 阶段汇总（如 `docs/M0-REPORT.md`）只做概述和索引，细节以单篇里程碑为准。
- 模板：[`docs/milestones/TEMPLATE.md`](milestones/TEMPLATE.md)。

---

## 附：当前网络/代理状态

- `github.com`、`raw.githubusercontent.com` 经 `127.0.0.1:7897` 可用；
- `api.github.com` 返回 403（不影响 raw/HTML 拉取）；
- `codeload.github.com` 大仓库下载多次超时（已改用 raw 单文件/浅克隆）；
- 目前节点还活着；后续如果拉取依赖/参考代码时节点挂掉，我会立即告诉你换节点，
  不会静默重试或假装成功。

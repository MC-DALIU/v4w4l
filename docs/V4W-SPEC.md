# ViPER4Windows 1.0.5.4 逆向规格（工作稿）

> 本文只记录**从本机已安装的 V4W 中直接提取/观察到的事实**，以及明确标注为“待确认”的推断。
> 不包含 V4W 的二进制、IRS、预设或任何可直接再分发的版权素材。
>
> 证据日期：2026-11-15
> 样本：Windows 分区上的 ViPER4Windows 安装（`V4W_Setup_x64.exe`，安装版本 1.0.5.4）
>
> **v1.0 范围说明**：按已确认决策，v1.0 只实现 11 个 DSP 效果 + 2ch；
> 第 7 节的虚拟化/多声道属于 post-1.0 backlog。本文仍完整记录它，作为后续依据。

---

## 1. 安装与二进制

安装路径（Windows 分区挂载点）：

```
C:/Program Files/ViPER4Windows/
├── ViPER4Windows.dll              # 859,528 B, PE32+ x86-64, APO/DSP 核心
├── ViPER4WindowsCtrlPanel.exe     # 3,357,232 B, PE32 .NET (x86) 控制面板
├── ConfigProxy.dll                # 109,552 B, PE32+ x86-64
├── Utils.dll                      # 154,488 B, PE32+ x86-64
├── Config.ini                     # UTF-16, 语言/托盘设置
├── LocalPreset.bin                # 2,666 B, 本机当前配置（全部模式）
├── DriverComm/EffectConfig.bin    # 2,700 B, 驱动程序侧配置块
├── Language/{zh-CN,en-US}.lan     # UTF-16 文本语言文件
├── ImpulseResponse/*.irs          # 脉冲响应（RIFF/WAVE）
├── Presets/*.vpf                  # 预设（二进制）
└── Configurator/                  # APO 注册/设备配置脚本与 .reg
```

关键观察：

- `ViPER4Windows.dll` 是 native x64，导出 9 个函数，RTTI 中可见：
  - `ViPER4WindowsProcessor`
  - `ViPER4WindowsAPO`
- 控制面板是 .NET 程序集，元数据共 **61 个 TypeDef、952 个 Field、654 个 Method**。
  参数结构体、UI 范围、预设序列化逻辑都在这个程序集里，可离线反编译，不需要 Windows。
- 安装包本身是 Advanced Installer 引导器；真正的 MSI 位于
  `%AppData%\ViPERs Audio, Inc\ViPER4Windows 1.0.5.4\install\<id>\V4W_Setup_x64.msi`。
- `zh-CN.lan` 共 184 个键，覆盖全部 UI 文案；是效果清单的权威来源之一。

---

## 2. 效果清单（该版本真实存在）

V4W 1.0.5.4 并不是 V4A 的“全功能移植”。它只有下面这些效果：

### 2.1 全局/基础

| 功能 | 参数（来自参数结构体） | 说明 |
|---|---|---|
| 总开关 | `m_bEffectEnabled` | 旁路/启用 |
| 效果模式 | `m_nEffectMode` | Music / Movie / Freestyle |
| 前置音量 | `m_rPreVolume` | dB |
| 后置音量 | `m_rPostVolume` | dB |
| 声道平衡 | `m_rChannelPan` | L/R pan |
| 延迟/滤波长度 | `m_nFilterShortLen`, `m_nFilterMediumLen`, `m_nFilterLongLen` | UI 中出现 1024/2048/4096/8192/16384，疑似滤波/卷积分区长度档位 |
| 虚拟化 | `m_bVirtApplied`, `m_rpChannelAngle_00..08`, `m_bEnvRealizeEnabled`, `m_bEnvRealizePreprocess`, `m_nEnvRealizePreset`, `m_rEnvRealizeDrySignal` | 多声道/房间虚拟化，V4W 特有 |
| 预设 | `.vpf`，Music/Movie/Freestyle 三套独立参数 | 托盘菜单也可切换 |

### 2.2 各模式效果矩阵

`✓` = 该模式有该效果；`—` = 参数结构体中不存在。

| 效果 | Music | Movie | Freestyle | 备注 |
|---|---:|---:|---:|---|
| Convolver（脉冲反馈） | ✓ | ✓ | ✓ | IRS 文件 + IR gain |
| ViPER Bass（低音） | ✓ | ✓ | ✓ | Freestyle 有 Natural/Pure 模式；Music/Movie 无 mode 字段 |
| ViPER Clarity（清晰度） | ✓ | ✓ | ✓ | Music/Freestyle 有 Natural/OZone+/X-HiFi mode；Movie 无 mode 字段 |
| 3D Surround | — | ✓ | ✓ | `m_r3DSurroundStereo`, `m_r3DSurroundImage` |
| VHE（耳机核擎） | ✓ | — | ✓ | `m_nVHERoomSize` 5 档 |
| Reverberation（环境模拟） | ✓ | ✓ | ✓ | 9 个预设 + 8 个连续参数 |
| Equalizer | ✓ | ✓ | ✓ | **18 段**（18 个 vSlider + `float[18]`） |
| Compressor | ✓ | ✓ | ✓ | Freestyle 额外有 meta/no-clip 参数 |
| Smart Volume | — | ✓ | ✓ | AGC；`m_rSVRatio`, `m_rSVVolume`, `m_rSVMaxGain` |
| Cure+（听觉保护） | ✓ | — | ✓ | 3 档 |
| Tube（胆机模拟） | ✓ | — | ✓ | 开关 |
| 虚拟化 | ✓ | ✓ | ✓ | 属于 base system，所有模式共享 |

> **重要范围结论**：DDC、Spectrum Extension（频谱扩展）、Dynamic System（动态系统）、
> Analog-X、Differential Surround（差分环绕）、Speaker Optimization、Master Gate（独立限幅器）
> **不在这个 V4W 版本的参数结构体/UI 中**。这些是 V4A 的效果；如果要做，属于额外范围。

### 2.3 音乐/电影/自由模式差异（来自参数结构体）

- **Music**：Convolver、Bass、Clarity、VHE、Reverb、EQ、Compressor、Cure、Tube。
  没有 3D Surround、没有 Smart Volume。
- **Movie**：Convolver、Bass、Clarity、3D Surround、Reverb、EQ、Compressor、Smart Volume。
  没有 VHE、没有 Cure、没有 Tube。
- **Freestyle**：以上全部；Bass/Clarity 可选模式；Compressor 增加 meta 参数。

这一点决定了 UI 不能只做一套控件，而要像 V4W 一样按模式显示/隐藏，并维护三套独立参数。

---

## 3. 参数模型（从 .NET 元数据提取）

字段类型按 .NET 签名解析；`i4`/`u4`/`r4`/`char[]` 分别对应 Win32 的
`int32`/`uint32`/`float`/宽字符数组。`i4` 的布尔字段实际是 Win32 `BOOL`。

### 3.1 `_ParamOfBaseSystem`（20 字段）

```c
struct ParamOfBaseSystem {
    int32_t  m_bEffectEnabled;        // BOOL
    uint32_t m_nEffectMode;           // 0/1/2
    int32_t  m_nFilterShortLen;       // 1024? 2048? ...
    int32_t  m_nFilterMediumLen;
    int32_t  m_nFilterLongLen;
    float    m_rChannelPan;
    int32_t  m_bVirtApplied;          // BOOL
    float    m_rpChannelAngle_00[9];  // 9 个声道角度数组，每数组 9 个 float
    float    m_rpChannelAngle_01[9];
    float    m_rpChannelAngle_02[9];
    float    m_rpChannelAngle_03[9];
    float    m_rpChannelAngle_04[9];
    float    m_rpChannelAngle_05[9];
    float    m_rpChannelAngle_06[9];
    float    m_rpChannelAngle_07[9];
    float    m_rpChannelAngle_08[9];
    int32_t  m_bEnvRealizeEnabled;    // BOOL
    int32_t  m_bEnvRealizePreprocess; // BOOL：虚拟化放在效果前/后
    int32_t  m_nEnvRealizePreset;     // 0..6，7 个环境
    float    m_rEnvRealizeDrySignal;
};
```

`m_rpChannelAngle_00..08` 的 `float[9]` 尺寸由 `FieldMarshal` 的
`ByValArray size=9 element=R4` 证实；具体每个数组代表“9 个扬声器 × 9 个角度”
还是“每个声道 9 个预设角度”，待结合 UI/驱动逻辑确认。

### 3.2 `_ParamOfMusicMode`（39 字段）

```c
struct ParamOfMusicMode {
    float    m_rPreVolume;
    int32_t  m_bConvolverEnabled;
    float    m_rConvolverIRGain;
    wchar_t  m_szConvolverIR[260];    // 260 个 UTF-16 字符
    int32_t  m_bViPERBassEnabled;
    int32_t  m_nViPERBassSpkSize;
    float    m_rViPERBassFactor;
    int32_t  m_bViPERClarityEnabled;
    int32_t  m_nViPERClarityMode;
    float    m_rViPERClarityFactor;
    int32_t  m_bSurroundEnabled;
    int32_t  m_nVHERoomSize;
    int32_t  m_bReverbEnabled;
    float    m_rReverbSize;
    float    m_rReverbPredelay;
    float    m_rReverbDamping;
    float    m_rReverbDensity;
    float    m_rReverbBandwidth;
    float    m_rReverbDecay;
    float    m_rReverbEarlyMix;
    float    m_rReverbMix;
    float    m_rReverbGain;
    int32_t  m_bEqualizerEnabled;
    float    m_rpEqualizerBands[18];
    int32_t  m_bCompressorEnabled;
    int32_t  m_bCompAutoKnee;
    int32_t  m_bCompAutoGain;
    int32_t  m_bCompAutoAttack;
    int32_t  m_bCompAutoRelease;
    float    m_rCompThreshold;
    float    m_rCompRatio;
    float    m_rCompKneeWidth;
    float    m_rCompGain;
    float    m_rCompAttack;
    float    m_rCompRelease;
    int32_t  m_bCureEnabled;
    uint32_t m_uiCureLevel;
    int32_t  m_bTubeEnabled;
    float    m_rPostVolume;
};
```

### 3.3 `_ParamOfMovieMode`（40 字段）

与 Music 的差异：

- 没有 `m_nViPERClarityMode`（清晰度模式固定）
- `m_bSurroundEnabled` 后是 `m_r3DSurroundStereo`, `m_r3DSurroundImage`
- 没有 Cure / Tube
- 增加 `m_bSmartVolumeEnabled`, `m_rSVRatio`, `m_rSVVolume`, `m_rSVMaxGain`

### 3.4 `_ParamOfFreestyle`（53 字段）

包含全部效果，并额外有：

```c
int32_t m_nViPERBassMode;
int32_t m_b3DSurroundEnabled;
int32_t m_bVHESurroundEnabled;
int32_t m_bCompAutoMetaNoClipping;
float   m_rCompMetaKneeMult;
float   m_rCompMetaMaxAttack;
float   m_rCompMetaMaxRelease;
float   m_rCompMetaCrest;
float   m_rCompMetaAdapt;
```

`m_uiCureLevel` 为 `uint32`（0/1/2），对应轻微/适中/极端。

### 3.5 固定尺寸汇总

| 项 | 尺寸 | 证据 |
|---|---:|---|
| EQ 段数 | **18** | `m_rpEqualizerBands` = `ByValArray 18 × R4`；`vSlider1..18` |
| IRS 路径 | **260 个 UTF-16 字符** | `m_szConvolverIR` = `ByValArray 0x104 × I2` |
| 声道角度 | **9 组 × 9 个 float** | `m_rpChannelAngle_00..08` |
| 环境预设数 | **7** | `$VIRT_ENVIR_*` 共 7 个 |
| 虚拟化布局 | **9 种** | Mono/Stereo/Headset/RearStereo/Quad/5.1/6.1/7.1/8.1 |
| VHE 房间 | **5 档** | `$VHE_*` |
| Cure 等级 | **3 档** | `$*_CURE` |
| Reverb 预设 | **9 个** | `$REVERB_PRESET_*` |
| EQ 预设 | **11 个** | `$EQUALIZER_PRESET_*` |

---

## 4. 文件格式

### 4.1 `.irs`（脉冲响应）

抽样检查：`ASPR Optimization.irs` 是标准 RIFF/WAVE：

```
RIFF <size> WAVE
fmt : PCM, 2ch, 48000 Hz, 24-bit
bext: ...
```

结论：按 WAV 读取即可，使用 libsndfile；需要支持 PCM 16/24/32、单声道/立体声/4 声道，
并在会话采样率不同的时候重采样。V4W 的 “4 声道脉冲反馈/立体声脉冲反馈” 对应
true-stereo（LL/LR/RL/RR）卷积，需要按 4 通道处理。

### 4.2 `.vpf`（预设）

样本：`Presets/*.vpf`，762–814 B。

```
00000000: 56 69 50 45 52 34 57 69 6e 64 6f 77 73 58  ViPER4WindowsX
00000010: 01 00 9a 99 19 3e 01 00 00 00 00 00 80 3f  ...
...
00000020: 43 00 3a 00 5c 00 ...                    C:\Program Files\...
```

- 文件头是 ASCII `ViPER4WindowsX`。
- 后面是版本/字段标记 + float/整型；包含 UTF-16 的 IRS 路径。
- 不是简单地把 `_ParamOf...` 结构体原样 dump；更像“字段 ID + 值”的序列化。
- `LocalPreset.bin`（2,666 B）保存全部三个模式 + base system，头部同样以
  `ViPER4WindowsX` 开始。
- `EffectConfig.bin`（2,700 B）是驱动侧配置块，布局与上面两者相关但不同。

**待办**：从 `frmMain` 的 `SaveAppSettings`/`singleButton_SavePreset_*`、
`ConfigProxy` 的 `Marshal*Parameter` 方法反编译出精确的 `.vpf` 读写逻辑。
这是 M0 的硬任务；在完成之前不要承诺 100% 预设兼容。

### 4.3 `.lan`（语言文件）

UTF-16 LE 文本，`$KEY=值`，可解析成翻译表。我们已经提取了全部键；
可用于生成 Qt 翻译或保持与 V4W 相同的中文术语。

---

## 5. 延迟/滤波长度

UI/字符串中出现的数值：

```
1024  2048  4096  8192  16384
0.00ms  0.10ms  2.00x  5.00ms  13dB  -120dB
```

- `frmLatency` 有“当前延迟/期望延迟”，单位 ms。
- base system 有 `m_nFilterShortLen` / `m_nFilterMediumLen` / `m_nFilterLongLen` 三个长度。
- 推测这三者对应卷积/虚拟化的短/中/长滤波档位，1024..16384 是候选长度；
  具体映射（哪个档位对应哪个 ms）需要看 `frmLatency` 的 IL 或实测。

---

## 6. 效果链顺序（待验证）

不能把 V4A 的顺序直接当成 V4W 的顺序。当前假设（按 ViPERFX_RE 的 V4A 顺序裁剪）：

```
PreVolume
  → Virtualization (pre 模式)
  → Convolver
  → VHE / 3D Surround
  → Reverb
  → EQ
  → Compressor
  → Bass
  → Clarity
  → Cure
  → Tube
  → Smart Volume
  → Virtualization (post 模式)
  → PostVolume / no-clip
```

验证方法（M0/M1）：

1. 反汇编 `ViPER4Windows.dll`，找 `ViPER4WindowsProcessor::Process` 的调用序列；
2. 用只开两个效果的组合做黑盒探测（例如“压缩器 + EQ”互换顺序会产生不同失真）；
3. 与 ViPERFX_RE 的 `ViPER::process` 对照，但以 V4W 实测为准。

---

## 7. 虚拟化：最高风险项

已知：

- UI 有 9 种音频系统布局、9 个声道角度、7 个环境预设、dry signal、pre/post 开关。
- 参数结构体有 9×9 个 float 角度；没有发现 HRTF/SOFA 文件路径。
- 这更像“按扬声器布局做房间化/空间化”，而不是简单的立体声 widening。
- ViPERFX_RE（V4A）没有对应实现；JDSP/EasyEffects 也没有可直接复用的同款算法。

未知：

- 它到底对立体声输入做什么？上混到 5.1/7.1 再虚拟化？还是只对多声道输入做下混？
- 环境预设是早期反射/混响参数，还是 HRTF 数据库？
- 角度是方位角/仰角，还是“虚拟扬声器位置”？

建议：

- 如果用户实际只用耳机 + VHE/3D Surround，虚拟化可以后置，先交付 11 个效果；
- 如果必须还原，需要 Windows 参考录制 + 反汇编 + 主观 ABX，工期会显著增加；
- 实现上可先用 SOFA HRIR + 早期反射网络做出“同控件、同听感方向”的版本，
  并明确标注与 V4W 非 bit-exact。

---

## 8. 与现有项目的关系

| 项目 | 技术路线 | 状态 | 可复用性 |
|---|---|---|---|
| Viper4Linux | GStreamer + 私有 `libviperfx.so`（V4A 引擎） | 2018 年后基本停更；用户实测不可用 | 架构参考；库不可靠/不可再分发 |
| JDSP4Linux | PipeWire `pw_filter` + null sink + `link-factory`；PulseAudio 用 GStreamer | 活跃 | **PipeWire 路由架构参考**；DSP 是 JamesDSP，不是 V4W |
| EasyEffects | PipeWire + LV2 插件宿主 | 活跃 | LV2/UI 参考；不是 V4W |
| ViPERFX_RE | V4A 的 C++ 逆向实现 | 维护中 | **算法/参数语义参考**；许可需确认 |
| PipeWire filter-chain | 内建 LADSPA/LV2/sofa/convolver 图 | 随 PipeWire 发布 | 可作为备选后端；动态控制不如自研 daemon |

### 许可注意

- `ViPERFX_RE` 的 Magisk 模块目录带 **GPLv2**；仓库根目录没有统一 LICENSE。
  如果直接移植其代码，项目需要 GPL 兼容并保留 attribution；且它本身是对专有
  V4A 的逆向，分发存在法律风险。
- `JDSP4Linux` 是 GPLv3；只参考架构，不复制代码。
- V4W 本身是免费专有软件；**不要**把 `ViPER4Windows.dll`、IRS、DDC、预设
  打包进我们的仓库或安装包。用户需自备。
- 建议本项目使用 GPLv3（若移植 GPL 代码）或 MIT（若完全 clean-room），
  并在 README 中注明 “not affiliated with ViPERs Audio”。

---

## 9. 本机环境事实

```
OS:        Manjaro Linux (Arch-like)
Kernel:    6.18.55-1-MANJARO
PipeWire:  1.6.9 (pipewire-pulse 15.0.0)
Qt:        6.11.2 (Widgets/Quick/DBus 开发包已装)
libsndfile 1.2.2, fftw 3.3.11, libsamplerate 0.2.2, rubberband 4.0.0
GCC:       16.2.1
缺失:      cmake, ninja, catch2
```

网络：

- `github.com` / `raw.githubusercontent.com` 经 7897 代理可用；
- `api.github.com` 返回 403（代理或 GitHub 侧限制，不影响 raw/HTML）；
- `codeload.github.com` 大文件下载多次超时（代理不稳），已改用 raw 单文件；
- 后续如果代理节点挂掉，会按你的要求立即通知，不静默重试。

---

## 10. 待确认清单（M0 必须关闭）

- [ ] `.vpf` 精确布局（字段 ID、版本、模式、IRS 路径编码）
- [ ] `LocalPreset.bin` / `EffectConfig.bin` 与 `.vpf` 的关系
- [ ] EQ 18 段的中心频率、Q、增益范围、滤波器类型（IIR/FIR）
- [ ] 各滑块的 min/max/默认值/步进（从 `HSlider`/`VSlider` IL 提取）
- [ ] 三种模式的默认参数（V4W 初次安装的 Music/Movie/Freestyle 值）
- [ ] 效果链真实顺序
- [ ] 虚拟化算法与 9×9 角度矩阵语义
- [ ] `m_nFilterShortLen/Medium/Long` 与延迟档位的映射
- [ ] `.irs` 是否全部为 PCM WAV；4 声道 IRS 的通道顺序
- [ ] 预设/语言文件中的术语表（中英对照）

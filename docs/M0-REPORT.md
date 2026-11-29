# M0 报告 — 规格/工具/最小验证

> 日期：2026-11-15
> 状态：**进行中**。`.vpf` 格式、默认值、最小 PipeWire filter 已打通；
> 效果链顺序、完整 UI 参数映射尚未完成。

## 里程碑文档

从 2026-11-15 起，每完成一个可验收进度都会单独写一篇文档，放在
[`docs/milestones/`](milestones/README.md)，本报告只做阶段汇总。

| ID | 标题 | 状态 |
|---|---|---|
| M0-00 | [计划、范围与决策确认](milestones/M0-00-plan-and-scope.md) | done |
| M0-01 | [`.vpf` 容器与 codec](milestones/M0-01-vpf-container.md) | done |
| M0-02 | [参数 schema、默认值与 IL 工具](milestones/M0-02-params-and-tooling.md) | done |
| M0-03 | [最小 PipeWire filter 直通](milestones/M0-03-pipewire-passthrough.md) | done |

## 1. 已交付

| 交付物 | 路径 | 说明 |
|---|---|---|
| `.vpf` 结构 schema | `schema/vpf_schema.json` | 3 种模式共 132 个字段 + base system |
| 默认值 | `schema/defaults.json` | 从 `LoadDefaultParameter` IL 提取 |
| `.vpf` codec | `tools/vpf_codec.py` | decode/encode/roundtrip + LocalPreset 解码 |
| schema 生成器 | `tools/gen_vpf_schema.py` | 从 .NET 元数据生成字段/偏移/大小 |
| 默认值提取器 | `tools/gen_defaults.py` | 从 IL 提取默认值 |
| IL 反汇编工具 | `tools/ildump.py` | 解析 token、字段、方法名，便于继续逆向 |
| 最小 PipeWire filter | `demo/pipewire-passthrough/` | 2in/2out 直通，已验证 process 回调 |
| Windows 参考录音 | （未随仓库发布） | 采集工具与录音数据只在开发本机保留 |

## 2. `.vpf` 格式：已确认

容器结构：

```
14 bytes   "ViPER4WindowsX"
 4 bytes   mode/version flags（当前写入器为 [0,1,0,0] 表示 music）
 N bytes   native struct（Marshal.StructureToPtr 输出）
```

模式与 payload 大小：

| 模式 | payload | 文件总大小 | 字段数 |
|---|---:|---:|---:|
| Music | 740 | 758 | 39 |
| Movie | 744 | 762 | 40 |
| Freestyle | 796 | 814 | 53 |

验证：

- 本机安装的 9 个 814B 预设 + 你的 762B 电影预设，共 **10 个**，
  `decode → encode` **逐字节完全一致**。
- 字段偏移与 `Marshal.SizeOf` 语义一致：所有标量 4B，IR 路径 `wchar[260]` = 520B，
  EQ `float[18]` = 72B。
- `LocalPreset.bin`（2,666B）= 18B 头 + base(368) + music(740) + movie(744) + freestyle(796)，
  已能完整解码；base 的 9×9 扬声器角度默认值也能读出（例如 L/R ±30°、C ±90° 等）。

关键字段（完整见 schema）：

```text
music:    preVolume, convolver(IR path + gain), bass, clarity, VHE,
          reverb(9 params), EQ(18), compressor, cure, tube, postVolume
movie:    ... + 3D surround(stereo/image) + smart volume; no cure/tube
freestyle:全部；bass/clarity 有 mode；compressor 有 meta/no-clip
```

## 3. 默认值：已提取

`schema/defaults.json` 覆盖 20 + 39 + 40 + 53 个字段，数组按 schema 长度补零。
示例（Music）：

```
preVolume=1.0, convolver=off, IR="", IRGain=1.0
bass=off, spkSize=60, factor=0.0
clarity=off, mode=0, factor=0.0
VHE room=0, reverb=off, EQ=off/全 0dB
compressor=off, cure=off, tube=off, postVolume=1.0
```

这些是“新建/重置”时的值，后续导入缺失字段时用它们补齐。

## 4. 最小 PipeWire filter：已跑通

`demo/pipewire-passthrough/main.cpp`：

- 创建 `pw_filter`，2 个输入 + 2 个输出（FL/FR）；
- `PW_FILTER_FLAG_RT_PROCESS`；
- process 回调中 `pw_filter_get_dsp_buffer` → 逐样本复制 → 输出；
- 编译：`g++ -std=c++20 $(pkg-config --cflags --libs libpipewire-0.3)`。

实测：

- `pw-cli ls Node` 能看到 `v4w-demo`，`media.category=Filter`；
- 把 `pw-play` 的 `output_FL/FR` 直接 link 到 `v4w-demo:input_FL/FR`，
  输出 link 到 物理声卡后，filter 进入 `streaming`；
- 输入 1kHz、幅度 0.2 的正弦，filter 统计 `peak=0.199982`，说明回调/缓冲/直通正确；
- `pw-top` 无 xrun。

> 注意：本次为了快速验证，直接把 `pw-play` 流 link 到 filter，而不是通过
> null sink 路由。null sink → filter → null sink 的完整路由留给 M1。
> 这也说明 M1 需要一个“驱动端”处于 active，否则 passive filter 会停在 paused。

## 5. 开发环境

| 项 | 状态 |
|---|---|
| `cmake` / `ninja` | 已通过项目 `.venv` 安装（4.4.5 / 1.13.2）；系统包也可用 |
| `catch2` / `nlohmann-json` / `cli11` | 用户已安装系统包 |
| PipeWire | 1.6.9，`libpipewire-0.3` 开发包可用 |
| Qt6 | 6.11.2（Widgets/Quick/DBus） |
| libsndfile / FFTW / libsamplerate | 已安装 |
| soxr | 未安装；v1.0 用 libsamplerate，不阻塞 |

## 6. 尚未完成（M0 剩余）

1. **效果链顺序**：反汇编 `ViPER4Windows.dll` 的 `ViPER4WindowsProcessor::Process`，
   确认 11 个效果的真实调用顺序；目前只有 V4A/ViPERFX_RE 的假设。
2. **完整 UI 参数映射**：
   - EQ 18 段的中心频率/Q/滤波器类型；
   - 压缩器各滑块的 raw↔物理量映射（threshold/ratio/attack/release 等）；
   - 各滑块的显示单位/步进/默认位置。
   已提取部分：post=6×p、bass gain=7×p、clarity=2×p、3D=1+2×p、
   SVCS=0.5+4.5×p、SVMax=1+9×p、SVLevel=0.2+0.8×p、speaker size=40+(1-p)×85。
3. **`EffectConfig.bin`**（2,700B）：与 LocalPreset 不同，疑似驱动侧带偏移表/头的配置块；
   不影响 `.vpf` 兼容，但 M1 的“当前生效配置”会用到。
4. **Windows 参考录音**：需要自备 Windows + 原版软件自行采集；
   先录 00_bypass + 01_eq + 03_bass + 07_conv 四条即可开始校准。

## 7. 下一步（M1）

- `v4wd` 骨架：PipeWire 连接、虚拟 sink、filter、link、默认 sink 接管/恢复；
- `v4w-gui` 骨架：Qt6 主窗口 + 托盘 + JSON-RPC；
- 直通/旁路 + 音量/pan；
- 把 M0 的 `.vpf` codec 移植为 C++（`libv4w`），先支持导入；
- 用自备的参考录音做第一条 null/AB 对比。

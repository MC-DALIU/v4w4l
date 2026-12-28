# M4-42 — 高音质输出设置（采样率 / 位深）

> 状态：`done`；日期：2026-12-28
> 关联：`src/daemon/main.cpp`、`src/daemon/ControlPolicy.h`、`src/core/LookaheadLimiter.h`、
> `src/gui/MainWindow.{h,cpp}`、`src/gui/EffectPages.cpp`、`tests/`

## 背景

用户使用 USB DAC（WISNOV CX31993 MAX97220PRO）时发现 PipeWire 下始终是 48 kHz/S32LE，
而 DAC 实际支持 44.1/48/88.2/96/176.4/192/352.8/384 kHz 以及 S16/S24/S32。希望像 Windows
声音设置那样在 V4W4L 里调整采样率与位深。

## 实现

- **应用级设置**（`state.json`，不进入 JSON 预设/VPF，reset 保留）：
  - `sample_rate`：44100/48000/88200/96000/176400/192000/352800/384000，默认 48000。
  - `output_format`：`AUTO`/`S16LE`/`S24LE`/`S32LE`，默认 `AUTO`。
  - ControlPolicy 校验取值；`effects_document`、`load_json` 移除/忽略它们；v2 音效预设携带
    这些字段会被拒绝（或加载时忽略）。
- **采样率**：
  - `v4wd` 启动时读取配置的 `sample_rate`，用 `chain.set_sample_rate()` 配置全部 DSP 滤波器、
    混响/VHE/限幅器和 IR 重采样；`v4w_sink`/`v4w_filter` 的 `node.latency` 使用
    `quantum/<rate>`；限幅器前瞻帧数按 `rate × 4 ms` 计算。
  - 通过 PipeWire settings metadata（`pw-metadata -n settings`）设置
    `clock.allowed-rates = [ 44100 48000 88200 96000 176400 192000 352800 384000 ]` 和
    `clock.force-rate = <rate>`，让整个图与 DAC 真正跑在该采样率；退出时恢复之前的
    `clock.allowed-rates`/`clock.force-rate`。
  - 修改采样率只保存配置并返回 `restart_required: true`；点击「重启后端」后守护进程重启并
    应用。`get` 同时返回当前实际 `sample_rate`（active）与 `configured_sample_rate`。
  - `LookaheadLimiter` 支持到 384 kHz（kCapacity 4096 足够 4 ms 前瞻）。
- **位深/输出格式**：
  - daemon 为每个绑定节点保存 `pw_node` proxy；在目标 ALSA sink 上通过 `SPA_PARAM_Props`
    的 `params` 键 `"audio.format"` 设置 `S16LE`/`S24LE`/`S32LE`（`AUTO` 用 `UNKNOWN`
    恢复设备自动选择）。这在 PipeWire ALSA PCM 节点运行时生效（`alsa-pcm.c` 解析
    `audio.format` 并重新协商格式），无需重启。
  - 目标切换/节点信息变化时由主循环重新应用；状态保存并在启动后恢复选择。
  - 新命令 `output_formats` 运行 `pw-dump` 解析当前目标 sink 的 `Format`/`EnumFormat`，
    返回 `current_format`、`current_rate`、`formats`；GUI 的位深下拉框只列出设备实际支持的
    格式。
- **GUI**：设置页新增「输出格式（高音质）」卡片：
  - 采样率下拉框（对象名 `sampleRate`）+ 状态文字「当前引擎 … · 已保存 …（需重启后端生效）」。
  - 位深/输出格式下拉框（`outputFormat`）+ 当前格式/支持列表 + 「刷新输出设备格式」按钮。
  - 修改采样率/位深分别通过 `set` 发送 `sample_rate`/`output_format`；不写入预设。
- **测试**：ControlPolicy 校验与预设隔离；daemon protocol 覆盖默认值、`restart_required`、
  configured/active 分离、reset 保留、state.json 持久化、预设不改变输出设置；GUI 测试检查
  下拉框反映状态与“需重启”提示。15/15 CTest 通过。

## 已知限制

- 采样率切换是全局 PipeWire 图时钟（所有应用/流一起切换到该采样率），不是 per-stream
  bit-perfect 直通；音频播放器会由 PipeWire 重采样到所选图采样率。
- 位深选择作用于当前 ALSA 目标设备；若目标设备不支持所选格式，`pw_node_set_param` 可能
  导致该节点重新协商失败，GUI 的格式列表来自设备当前 `EnumFormat`，请只选列表中的项。
- 采样率改变必须重启后端（`v4w.service`）；位深实时生效。

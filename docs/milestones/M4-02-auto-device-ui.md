# M4-02 — 自动跟随输出设备 + GUI 数值显示

> 状态：`done`（首版）
> 日期：2026-11-16
> 关联：`src/daemon/main.cpp` · `src/gui/main.cpp`

## 自动跟随输出设备

之前 `v4wd` 只在启动时确定 target；切换到蓝牙/模拟设备后，
默认 sink 被改走，音频绕过 v4wd。

现在：

- 监听 `default.audio.sink` / `default.configured.audio.sink` metadata；
- 用户选择新设备时：
  - 销毁旧的 filter→target 输出 link；
  - 保留 sink→filter 输入 link；
  - 将 target 指向新设备，重新把默认 sink 设回 `v4w_sink`；
  - 用 `pactl move-sink-input` 把已有应用流迁回 v4w_sink；
- 如果 PipeWire port 注册有延迟，用 `pw-link` 作为兜底；
- 每 250ms 通过 eventfd 在主循环里重试 link，避免 UIA/端口时序问题。

验证：

```text
[v4wd] output device changed -> alsa_output...
[v4wd] output linked via pw-link to alsa_output...
[v4wd] output device changed -> bluez_output...
[v4wd] output linked via pw-link to bluez_output...
```

默认 sink 始终回到 `v4w_sink`。

## GUI 数值显示

- 基础页显示前置/后置 dB、pan；
- 均衡器 18 段每段下面显示增益 dB；
- 压缩器每个参数旁显示当前值；
- Bass/Clarity/Reverb/3D/VHE/Convolver 滑块旁显示当前值；
- 状态栏显示当前 target，例如：
  `已连接 · 输出: bluez_output.8A_30_B1_51_14_61.1`。

## 限制

- 设备切换的流迁移依赖 `pactl`，没有直接用 PipeWire API；
- `pw-link` 兜底是 CLI，不是纯库实现；
- GUI 仍是首版布局，后续继续按 JamesDSP/EasyEffects 的分组/卡片优化。

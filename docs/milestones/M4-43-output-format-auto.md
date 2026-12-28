# M4-43 — 高音质输出：自动位深恢复修复

> 状态：`done`；日期：2026-12-28
> 关联：`src/daemon/main.cpp`

## 问题

实测 rc12 时：把位深从「自动」切到 `S24LE` 后，DAC 成功变为 s24le 96000 Hz；但再切回「自动」
（`output_format=AUTO`）时，硬件仍停留在 S24LE。原因是 ALSA PCM 节点收到 `audio.format=UNKNOWN`
只重置内部默认值，不保证对正在运行的节点重新协商回默认格式。

## 修复

- `apply_output_format()` 对 `AUTO` 不再发送 `UNKNOWN`，而是查询当前目标 sink 的 `EnumFormat`
  （`pw-dump`）并选择其中最高位深的格式（S32LE > S24LE > S16LE）；如果当前格式已经等于该格式，
  则直接标记为已应用，不做多余重配。
- 增加 `format_applied_mode` 缓存，避免每次节点信息/周期事件都调用 `pw-dump`。
- 其余（采样率图时钟、节点 Props 设置、输出格式查询命令）不变。

## 验证

- 实机 rc12 验证采样率切换：`clock.force-rate=96000` 后，播放时 DAC 与 `v4w_sink` 都运行在
  96000 Hz（S32LE）；`v4wd get` 报告 `sample_rate=96000`、`output_latency_frames=384`。
- 实机验证位深：`output_format=S24LE` 时 DAC 变为 `s24le 96000 Hz`。
- 修复后 15/15 CTest 通过；rc13 安装后由 daemon 启动时将 AUTO 解析为设备最高支持格式。

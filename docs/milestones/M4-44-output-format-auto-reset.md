# M4-44 — 自动输出格式：恢复被约束的 ALSA 格式

> 状态：`done`；日期：2026-12-28
> 关联：`src/daemon/main.cpp`

## 背景 / 问题

rc13 试图把 `AUTO` 解析成当前 sink `EnumFormat` 中最高的位深（S32LE），但实测仍失败：
当用户先选 `S24LE` 后，ALSA PCM 节点的 `EnumFormat` 被 `audio.format` 约束成只剩 `S24LE`，
所以查询出来的“最高格式”还是 `S24LE`，无法回到 `S32LE`。这是 rc12 的 `UNKNOWN` 与 rc13 的
“枚举最高格式”两种方案各自的坑：前者在运行节点上不保证重新协商，后者被已约束的枚举误导。

## 正确做法（rc14）

- `AUTO` 时向目标 ALSA sink 发送 `audio.format = "UNKNOWN"`，这会把 `alsa-pcm.c` 的
  `default_format` 清回 0，`EnumFormat` 重新展开为设备全部支持格式（S32LE/S24LE/S16LE），
  ALSA/PipeWire 自动选择默认最高格式。
- 实测在 `pw-cli set-param <sink> Props {"params":["audio.format","UNKNOWN"]}` 后，
  `EnumFormat` 从仅 S24LE 恢复为 S32LE/S24LE/S16LE，`pactl` 回到 `s32le`。
- 保持 `format_applied_mode` 缓存，避免周期性重复发送；显式格式仍直接发 `S16LE/S24LE/S32LE`。

## 验证

- 实机：采样率 96 kHz 下 `S24LE` 成功（DAC `s24le 2ch 96000Hz`），48000/96000 切换正常。
- rc14 启动后 AUTO 发送 UNKNOWN，目标 DAC 恢复 `s32le`；状态显示 AUTO。
- 15/15 CTest 通过。

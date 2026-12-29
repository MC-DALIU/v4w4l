# M4-47 — 输出设置自动检测与快捷采样率

> 状态：`done`；日期：2026-12-29
> 关联：`src/gui/MainWindow.{h,cpp}`、`src/gui/EffectPages.cpp`、`src/gui/BackendRestart.cpp`、`src/daemon/main.cpp`、`tests/gui_ui_test.cpp`

## 改动

- **设置页同一行**：采样率与位深/输出格式下拉框并排放在同一行（`outputSettingsRow`），下方保留自动检测出的当前引擎/输出设备状态。
- **自动检测当前状态**：
  - 设置页进入、切换输出设备（`target` 变化）以及自动重启后都会重新查询 `output_formats`。
  - 设备切换时立即清掉旧设备的支持格式/当前格式，避免先显示旧值；查询结果与当前 target 不一致时自动重查。
  - daemon 的 `query_output_formats` 在 `pw-dump` 的 `Format[]` 为空（空闲 ALSA 节点挂起）时，回退解析 `pactl list sinks` 的 `Sample Specification`，得到实际协商的格式与采样率。
  - 新输出设备实际协商的采样率与已保存采样率不一致时（例如从 384 kHz USB DAC 切到 48 kHz 内置模拟输出），自动保存新采样率并重启后端，使引擎与设备一致；界面同时显示当前引擎与输出设备采样率。
- **自动重启后端**：修改采样率（设置页或左下角快捷下拉）或位深后，等参数确认完成自动调用现有 `restartBackend()`（`systemctl --user restart v4w.service`），重启完成后自动刷新格式状态。
- **左下角快捷采样率**：状态区域“引擎采样率”旁新增 `footerSampleRate` 下拉框，与设置页下拉框双向同步；更改同样自动重启后端。

## 验证

- `ctest` 15/15 通过。
- `gui_ui_test` 新增/更新：
  - `outputSettingsReflectState`：采样率与位深控件在同一行、左下角快捷下拉同步、状态文字显示报告值。
  - `deviceChangeRefreshesFormatsAndAutoRestarts`：模拟设备从 384 kHz 旧设备切到 48 kHz/32-bit 新设备 → 自动查询格式 → 自动改为 48 kHz → 自动重启后端（假 `systemctl`）→ 重启后刷新格式；再通过左下角下拉改为 96 kHz 并自动重启；再修改位深为 S24LE 并自动重启，验证三次重启与状态更新。

## 限制

- 采样率自动适配依赖主机的 `pw-dump`/`pactl` 报告的实际协商状态；未做 ABX。

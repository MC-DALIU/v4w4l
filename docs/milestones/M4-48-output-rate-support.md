# M4-48 — 输出设备支持采样率过滤

> 状态：`done`；日期：2026-12-30
> 关联：`src/daemon/main.cpp`、`src/gui/MainWindow.{h,cpp}`、`tests/gui_ui_test.cpp`

## 问题

M4-47 虽然自动刷新了当前格式与“支持格式”（S16LE 等），但采样率下拉框仍固定列出全部
44.1–384 kHz 八档。切换到仅支持 48 kHz/S16LE 的 Razer Barracuda X 后，下拉仍能看到并选择
88.2/96/192/384 kHz，与 `/proc/asound/card2/stream0` 的 `Rates: 48000` 不符。

## 修复

- daemon 的 `output_formats` 新增 `rates` 字段：
  - 从 `pw-dump` 节点 props 读取 `api.alsa.pcm.card`/`alsa.card`，解析
    `/proc/asound/cardN/stream0` 的 Playback 段所有 `Rates:`（USB 音频 altset 的权威列表）；
  - 没有 stream0 的内核 HDA 设备回退到 PipeWire `EnumFormat` 的 `rate` 区间/scalar；
  - 最后与支持的采样率集合（44.1–384 kHz）求交并排序。
- GUI 首次同步、切换输出设备及重启后自动查询 `output_formats`，并据此重建设置页与左下角
  两个采样率下拉框；设备不支持的旧档位会消失；过渡期若保存值尚不在列表内，暂时以
  “（当前设备可能不支持）”保留并随后自动切换/重启。
- 首次同步与设备切换都会自动检查新设备实际协商采样率，不一致时保存并自动重启后端（与 M4-47 一致）。

## 验证

- 离线调用 `query_output_formats` 实测：
  - Razer Barracuda X：`format=S16LE rate=48000 rates=48000`；
  - 内置 PCI 模拟：`format=S32LE rate=48000 rates=44100,48000`。
- `gui_ui_test`：模拟 384 kHz 旧设备切换到仅支持 48 kHz 的设备 → 两个采样率下拉数量变为 1，
  只有 48000；再切到宽支持设备恢复 8 档并测试快捷修改/自动重启。
- `ctest` 15/15 通过。

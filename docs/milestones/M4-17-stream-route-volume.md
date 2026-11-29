# M4-17 — Stream-route 模式：保留物理默认 sink，修复音量滚轮

> 状态：`done`（本机切换验证）
> 日期：2026-11-18
> 关联：`src/daemon/main.cpp` · `packaging/v4w.service.in`

## 问题

`v4w_sink` 被设为默认 sink 后，KDE 音量图标滚轮调整的是虚拟 sink，
物理设备（物理声卡）音量不变；必须点开音量面板选物理设备才能调。

## 参考 JDSP

JamesDSP **不接管默认 sink**：

- 创建 `jamesdsp_sink`；
- 默认 sink 仍是物理设备；
- 用每个 stream 的 metadata `target.node` / `target.object`
  把应用流指向虚拟 sink；
- 因此音量图标滚轮调整的是物理设备。

## 实现

新增 daemon `--stream-route` 模式：

- 不写 `default.audio.sink`；
- 保持默认 sink 为物理设备；
- 识别 `Stream/Output/Audio` 节点，写 metadata：
  - `target.node = v4w_sink node id`
  - `target.object = v4w_sink serial`
- 已存在的 stream 在 sink 就绪后重新路由；
- filter 输出继续连接物理 target；
- 默认 sink 切换时只 retarget filter，不再抢回默认 sink；
- service 改为 `--stream-route`。

仍然保留旧的 `--takeover` 模式用于兼容/实验。

## 验收

```text
default sink = alsa_output.usb-1532_物理声卡...iec958-stereo
v4w_sink 存在，filter 输出 FL/FR -> 物理声卡 playback FL/FR
应用 stream 出现在 v4w_sink:playback_FL/FR
get: input_linked=true, output_linked=true
CTest 12/12
```

KDE 音量图标现在调整物理 物理声卡 sink；虚拟 sink 不再抢音量。

## 限制

- JDSP 与 V4W 同时运行时仍可能争抢 stream target；互斥策略待定；
- 不保证所有客户端都遵守 target metadata；
- 切换默认 sink 时旧 stream 可能需要重新路由；
- 旧 `--takeover` 模式仍会改默认 sink。

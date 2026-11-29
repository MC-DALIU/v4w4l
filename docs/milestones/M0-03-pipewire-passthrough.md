# M0-03 — 最小 PipeWire filter 直通

> 状态：`done`
> 日期：2026-11-15
> 关联：[demo README](../../demo/pipewire-passthrough/README.md)

## 目标

在写任何 DSP 之前，先证明 `pw_filter` + RT process 回调在本机 PipeWire 1.6.9 上
能正常创建、调度、处理 48k/2ch 浮点音频，且不产生 xrun。

## 完成内容

- `demo/pipewire-passthrough/main.cpp`：
  - 创建 `pw_filter` 节点（`media.category=Filter`, `node.passive=true`）；
  - 添加 FL/FR 输入/输出端口；
  - process 回调用 `pw_filter_get_dsp_buffer` 取缓冲，逐样本复制；
  - 每 2 秒打印 `frames/peak`。
- 用 `g++` + `pkg-config libpipewire-0.3` 编译通过。
- 通过 `pw-cli ls Node` 确认节点存在；用 `pw-link` 把 `pw-play` 输出直接接到
  filter 输入，filter 输出接到 物理声卡。
- 节点进入 `PW_FILTER_STATE_STREAMING`，处理 1kHz、幅度 0.2 的正弦。

## 证据 / 验收

```text
[v4w-demo] state: connecting
[v4w-demo] state: streaming
[v4w-demo] frames=2880512 peak=0.199982
```

输入幅度 0.2，输出 peak 0.199982，误差在浮点/统计窗口范围内；`pw-top` 无 xrun。

## 产物

| 产物 | 路径 |
|---|---|
| demo 源码 | `demo/pipewire-passthrough/main.cpp` |
| 构建/运行说明 | `demo/pipewire-passthrough/README.md` |

## 限制 / 风险

- 这是**直接 link** 验证，不是最终路由；null sink → filter → 默认设备的完整链路
  还没做。
- `node.passive=true` 的 filter 在没有“驱动端”时会停在 `paused`，
  M1 必须保证输出端 active，或按需调整 passive/驱动策略。
- 还没做默认设备接管/恢复、热插拔、延迟报告。

## 下一步

- M1-01：`v4wd` 虚拟 sink + 路由 + 默认设备接管/恢复。

# M1-01 — v4wd 虚拟 sink 与路由骨架

> 状态：`done`
> 日期：2026-11-15
> 关联：`src/daemon/main.cpp` · [M0-03 PipeWire 直通](M0-03-pipewire-passthrough.md)

## 目标

把 M0 的 filter demo 变成真正可用的系统级路由骨架：
创建 `v4w_sink`、`v4w_filter`，并自动连到目标声卡。

## 完成内容

- `src/daemon/main.cpp`：
  - 创建 `v4w_sink`（`support.null-audio-sink`，`Audio/Sink`，FL/FR）；
  - 创建 `v4w_filter`（`pw_filter`，2 in/2 out，passthrough）；
  - 监听 registry，按 `node.id` / `audio.channel` 找端口；
  - 自动创建 4 条 link：
    `v4w_sink:monitor_* → v4w_filter:input_* → target:playback_*`；
  - CLI：`--target <sink-node-name>`、`--sink-name`；
  - 退出时销毁 link/filter。
- 编译通过，运行后 `pw-cli ls Node` 能看到 `v4w_sink`/`v4w_filter`，
  `pw-link -l` 能看到完整的 4 条链路。

## 证据 / 验收

```text
v4w_sink:monitor_FL -> v4w_filter:input_FL
v4w_sink:monitor_FR -> v4w_filter:input_FR
v4w_filter:output_FL -> target:playback_FL
v4w_filter:output_FR -> target:playback_FR
```

用 `wpctl set-default 81` 临时把默认 sink 指向 `v4w_sink` 后：
`pw-play --target v4w_sink` 的连接变成 `pw-play → v4w_sink:playback_*`，
filter 进入 `streaming`。

## 限制 / 风险

- 根因已定位：`v4w_sink` 的 **volume/mute/default** 没设好时，monitor 链路存在但数据为 0。
  把 v4w_sink 设为默认、volume=1.0、unmute 后：
  `pw-record --target v4w_sink.monitor` peak=1.0，filter `frames=... peak=0.176613`，
  说明 null sink → filter → target 链路真正通了。
- JamesDSP 正在运行时会通过 metadata 把应用流抢到 `jamesdsp_sink`，
  `--target v4w_sink` 会被覆盖；测试时需要先停 JDSP。
- 还没有设置/恢复默认 sink（测试用 `wpctl` 手动做的）。
- 没有 D-Bus/JSON-RPC、GUI、systemd，也还没有 DSP。

## 下一步

- 把“设默认 sink + volume=1.0 + unmute”做进 `v4wd`（metadata / node params），
  退出时恢复原默认 sink。
- 处理 JamesDSP metadata 抢流：检测到 JDSP 时提示，或用 per-app 路由绕过。
- 接 `libv4w` 的空链/音量，再进 M2。

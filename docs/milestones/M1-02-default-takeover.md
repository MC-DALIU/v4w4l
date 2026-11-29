# M1-02 — 默认 sink 接管/恢复

> 状态：`done`
> 日期：2026-11-15
> 关联：`src/daemon/main.cpp` · [M1-01 路由骨架](M1-01-v4wd-routing.md)

## 目标

让 `v4wd` 自己把系统默认输出切到 `v4w_sink`，退出时恢复原来的设备，
不再靠手动 `wpctl set-default`。

## 完成内容

- `v4wd --takeover`：
  - 绑定 PipeWire `default` metadata；
  - 读取原始 `default.audio.sink` / `default.configured.audio.sink`；
  - 如果没给 `--target`，自动用原默认 sink 作为目标；
  - 把两个 default key 写成 `{"name":"v4w_sink"}`；
  - 退出（SIGINT/SIGTERM）时恢复原值。
- 修正 takeover 时序：目标节点可能在中途才设置，增加从已发现节点里解析 target。
- 日志会打印 `target from default` / `took over default sink` / `restored default sink`。

## 证据 / 验收

```text
[v4wd] target from default: alsa_output.pci-0000_03_00.6.analog-stereo
[v4wd] took over default sink -> v4w_sink
[v4wd] linked sink=93 filter=108 target=55
[v4wd] frames=96256 peak=0.176613
```

退出后：

```text
default: alsa_output.pci-0000_03_00.6.analog-stereo
default.audio.sink = {"name":"alsa_output.pci-0000_03_00.6.analog-stereo"}
```

`pw-play` 不带 target 时自动走 `v4w_sink`，filter 有峰值；SIGINT 后默认 sink 恢复。

## 产物

| 产物 | 路径 |
|---|---|
| 接管实现 | `src/daemon/main.cpp` |
| 运行方式 | `./build/v4wd --takeover` |

## 限制 / 风险

- **JamesDSP 冲突**：JDSP 运行时会给应用流设置 `target.node=jamesdsp_sink`，
  即使默认 sink 是 v4w_sink，应用流也可能被 JDSP 抢走。当前测试是停掉 JDSP 做的。
- daemon 还没主动设置 `v4w_sink` 的 volume/unmute；测试时手动 `wpctl` 了。
- 还没有 D-Bus/JSON-RPC、systemd、GUI；没有 DSP。

## 下一步

- 在 daemon 里设置 v4w_sink 音量/取消静音；
- 检测 JamesDSP 并提示/排除，或用 per-app metadata 绕过；
- 接 `libv4w` 空链，进 M2。

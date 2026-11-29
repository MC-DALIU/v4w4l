# M1-03 — 控制 socket、音量与 JDSP 检测

> 状态：`done`（JDSP 仅检测/告警，未强制排除）
> 日期：2026-11-15
> 关联：`src/daemon/main.cpp` · [M1-02 默认 sink 接管](M1-02-default-takeover.md)

## 目标

让 `v4wd` 有一个可被 GUI/CLI 控制的接口，并处理几个实际运行问题：
v4w_sink 音量/静音、JamesDSP 抢占告警。

## 完成内容

- Unix socket JSON 行协议：`$XDG_RUNTIME_DIR/v4w.sock`
  - `{"cmd":"get"}` → 返回 pre/post/pan/bypass
  - `{"cmd":"set","pre":0.5,"post":1.0,"pan":-0.5,"bypass":false}`
  - `{"cmd":"quit"}` → 恢复默认 sink 并退出
- `v4wd` 启动后自动设置 `v4w_sink` volume=1.0 / unmute（内部调用 `wpctl`）。
- registry 发现 `jamesdsp_sink` 时打印 warning；
  目前**不强制排除**，因为 JDSP 通过 metadata 抢流，需要后续做 per-app 路由或明确互斥。
- 参数在 RT 回调里用 atomic + 每块线性平滑，避免滑块爆音。

## 证据 / 验收

```json
{"bypass":false,"ok":true,"pan":0.0,"post":1.0,"pre":1.0}
{"ok":true}
{"ok":true}
```

`quit` 后：

```text
[v4wd] restored default sink
default: alsa_output.pci-0000_03_00.6.analog-stereo
```

## 产物

| 产物 | 路径 |
|---|---|
| 控制 socket | `src/daemon/main.cpp` |
| 音量/JDSP 处理 | 同上 |

## 限制 / 风险

- socket 没有鉴权；仅适合本机桌面会话。
- JDSP 冲突只告警，不解决；同时开 JDSP 时应用流仍可能被抢。
- 还没有 systemd/D-Bus、配置持久化。

## 下一步

- 把 JDSP 检测做成启动互斥提示或 per-app 绕行；
- 把 socket 协议固化成文档，给 GUI/CLI 共用。

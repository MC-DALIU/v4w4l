# M3-03 — JamesDSP 互斥与 AppStream 校验

> 状态：`done`
> 日期：2026-11-16
> 关联：`src/daemon/main.cpp` · `packaging/io.github.v4w4l.V4W4L.metainfo.xml`

## 目标

解决“v4wd 和 JamesDSP 同时接管导致应用流被抢”的实际问题，
并把 AppStream 校验过掉。

## 完成内容

- `v4wd --takeover` 启动时检查 `pactl list short sinks`：
  - 发现 `jamesdsp_sink` → 拒绝启动并返回 3；
  - 提示 `stop JamesDSP first, or pass --allow-jdsp`。
- registry 里后出现 `jamesdsp_sink` 时：
  - 如果已经接管默认 sink，立即恢复并退出；
- 增加 watchdog 线程，保证 registry 回调里设置的 `quit` 能真正结束主循环。
- AppStream 补：
  - `metadata_license`、`project_license`、`developer`、`content_rating`；
  - `appstreamcli validate --no-net` 通过。

## 证据 / 验收

```text
$ ./build-cmake/v4wd --takeover
[v4wd] JamesDSP sink is present; refusing takeover.
[v4wd] stop JamesDSP or pass --allow-jdsp.
exit=3
default sink 保持 analog
```

```text
$ appstreamcli validate --no-net packaging/io.github.v4w4l.V4W4L.metainfo.xml
✔ 验证成功：细节：1
```

## 产物

| 产物 | 路径 |
|---|---|
| JDSP 互斥 | `src/daemon/main.cpp` |
| AppStream | `packaging/io.github.v4w4l.V4W4L.metainfo.xml` |

## 限制 / 风险

- `pactl` 是外部依赖；没有 pactl 时检查会跳过。
- `--allow-jdsp` 仍可能抢流，只是允许用户强行覆盖。
- 没有“自动停 JDSP/自动切换”的集成；需要用户手动处理。

## 下一步

- 让 GUI 显示这个冲突并给“停止 JDSP/强制覆盖”按钮；
- systemd service 的启动冲突提示；
- 真实平铺/校准。

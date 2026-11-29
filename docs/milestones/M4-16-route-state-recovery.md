# M4-16 — 服务重启后路由状态恢复

> 状态：`done`
> 日期：2026-11-18
> 关联：`src/daemon/main.cpp` · [M4-11](M4-11-output-lookahead-limiter.md)

## 问题

M4-11 现场切换后曾出现：PipeWire 实图里 `v4w_filter:output_*` 已由手动
`pw-link` 连到物理声卡，但 daemon 内部 `output_linked` 仍为 `false`，GUI 显示
“路由未完整连接”。服务重启后还会出现 target 端口元数据缺失，导致自动
link 不建立。

## 修复

- 每约 2 秒检查真实图；如果 link 已存在但内部标志为 false，**adopt** 现有
  link，修正报告状态。
- 如果 link 消失，设置标志为 false 并重建。
- `try_link` 在 target 端口元数据缺失时，用 `pw-link` 按名称兜底创建输出
  link，成功后设置 `output_linked=true`。
- 保留输入 link，不重复创建。

## 验收

`systemctl --user restart v4w.service` 后：

```json
{"input_linked":true,"output_linked":true,
 "target_desc":"Example headset 数字立体声 (IEC958)","quantum":256}
```

`pw-link -l` 确认 filter FL/FR 到 物理声卡 playback FL/FR 均存在。
完整 CTest 12/12 通过。

# M4-19 — 开机缺失输出连线与增量设备信息修复

> 日期：2026-11-19
> 状态：done（隔离回归、现场恢复与 2026-11-20 真机开机均已验证）

## 问题与取证

用户开机后无声、电平不动，系统选择耳机也不恢复。服务08:21:03已运行，--stream-route模式；硬件PCM左右0dB/on，并非上次硬件音量归零。实图只有v4w_sink→filter输入两路，没有filter→物理声卡输出；has_processed=false。JamesDSP同时运行，但没有证据把本次缺少输出连线归因于它。

本次先手工pw-link接回既有物理声卡目标FL/FR，用户确认“声音、电平都恢复了”。未调用户音效或硬件音量。

## 根因与修复

- on_node_info/on_port_info把不带props的状态事件当成完整快照，以空串/0覆盖缓存身份，丢失设备名、序号、声道与所属节点。改为仅更新本次携带字段。
- target_name为空时匿名节点也能匹配；开机日志曾报告filter=36 target=34（34为自己的虚拟sink）。加入空目标与self-target守卫，禁止把自己sink/filter作为输出。
- 旧恢复逻辑对output_linked=false只能adopt现存链接；首次从未连成功或端口晚出现时不能稳定重试。新周期恢复每约2秒按当前目标完整检查两路输入/输出，缺哪路补哪路，不依赖旧标志为true。
- 采用完整端点名解析pw-link列表，替代只grep左声道/相邻一行；验证左右齐全后更新标志，避免仅FR丢失漏检。
- 去除450ms detached旧目标重试；元数据未齐时等待周期重试，不在每次info回调起子进程。恢复命令端点做shell quote。
- 保留节点身份后只在identity变化时写应用目标metadata，不因普通状态事件反复重定向播放器。

## 验证

- 新route_recovery测试：真实callback的空目标、无props节点/端口事件、部分props更新、序号保留。
- 精确图解析、只缺FR、反向列出、端点子串不误匹配、shell quote。
- 用隔离假pw-link执行真实recover_route_links：空图+false标志首次恢复；健康图不重复创建；仅FR缺失恢复；拒self-target。无真实音频副作用。
- 完整13/13 CTest通过，git diff --check通过。
- 备份当前参数，restart v4w.service加载修复：input/output均true、实际FL/FR图完整，所有持久化参数差异为空；默认物理物理声卡保持不变。
- 现场模拟移除输出FR，约0.416秒自动恢复（周期内时刻，不代表固定0.4秒承诺）；未手动补线。

## 产物

src/daemon/RouteRecovery.h、main.cpp回调/恢复逻辑、tests/route_recovery_test.cpp、CMake新测试。

## 限制与说明

## 真机开机复核（2026-11-20）

机器于 08:26:50 开机，`v4w.service` 08:27:15 启动（`--stream-route`），日志
08:27:16 出现 `output linked filter=36 target=71`，`stream-route target:
Example headset`；当前 `pw-link` 实图输入、输出 FL/FR 均完整，说明修复版
在真实冷启动下正常建立链路。08:37:56 的一次服务重启同样建立了
`output linked filter=40 target=71`。仍未在“开机时链路确实缺失”的故障
时序下复现自动补线，但常规冷启动已通过真机验证。

2026-11-20 的真机开机已通过常规冷启动验证（见上）；尚未覆盖 USB 热拔插与“开机时链路缺失”的故障时序。周期恢复仍通过主事件循环的pw-link子进程完成，未整体替换为原生Link registry订阅；不在实时线程执行。JamesDSP与V4W并行时的stream争抢策略未改，用户未授权禁用其自启动。

--stream-route保留物理默认sink，但自动重定向应用；系统选择同一耳机不等于绕过V4W。电平表示内部处理，并非耳机实际出声证明。

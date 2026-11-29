# M4-21 — 目标设备消失时的回退与待接入

> 日期：2026-11-20
> 状态：done（现场恢复并确认有声）

## 现象

用户插入 3.5 耳机后无声，GUI 仍显示输出设备为 Example headset，并提示
“路由报告未完整连接”。`pactl` 只剩模拟立体声与 `v4w_sink`，物理声卡 已不在图里。

## 取证

- `pw-metadata -n default`：`default.configured.audio.sink` 仍是已拔掉的
  物理声卡，`default.audio.sink` 是残留的 `v4w_sink`。
- daemon `get`：`target` 仍为 物理声卡、`target_desc` 为空、`output_linked=false`。
- 日志：先 retarget 到物理声卡（`target_id=4294967295`，节点不存在），之后又
  被元数据拉回 物理声卡；没有任何到模拟立体声的输出连线。
- 因此播放器进入 `v4w_sink` 后，filter 输出端无连接，表现为无声且电平不动。

## 修复

- `retarget` 先校验目标名确实对应一个存在的 `Audio/Sink` 节点（且不是
  `v4w_sink`）；不存在则清空旧目标、断开旧连线，记住 `desired_target` 并
  打印等待信息，不再“假装”已切换。
- 目标节点出现时自动采纳（USB 重新插入/设备晚枚举）。
- 目标节点被移除时清空目标，并回退到当前存在的硬件 sink（优先 configured、
  其次 default、最后任意可用 sink）。
- `default.audio.sink` 为 `v4w_sink` 时同样走上述存在性回退，而不是盲信
  configured 里的过期名字。

## 验证

- 新增 `route_recovery` 用例：过期目标不采纳、记住待接入设备、晚到设备被
  采纳、目标移除后回退到现存 sink；完整 **13/13 CTest 通过**。
- 重启后端后：`target=alsa_output.pci-0000_03_00.6.analog-stereo`，
  `target_desc=Ryzen HD Audio Controller 模拟立体声`，输入/输出各左右两路
  共 4 条连线 `input_linked=true / output_linked=true`；用户确认“有声音了”。

## 限制

- 未自动改写 `default.audio.sink`（现仍为残留的 `v4w_sink`）；是否恢复
  物理设备为默认，需按 M4-17 的 stream-route 设计另行确认后再动。
- 短暂拔出/重插可能触发一次回退再切回，未做去抖延时。

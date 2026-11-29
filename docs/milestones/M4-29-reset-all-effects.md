# M4-29 — 重置全部效果

> 状态：`done`
> 日期：2026-11-22
> 关联：`src/daemon/main.cpp` · `src/gui/MainWindow.cpp` · `src/gui/EffectPages.cpp` · `src/gui/DaemonClient.cpp`

## 问题

界面里没有“一键回到默认音效”的入口。换机测试时尤其明显：`~/.config/v4w/state.json` 会按设计恢复上一次参数，用户想验证“默认状态”只能逐项手动归零。

## 实现

- 新增协议命令 `{"cmd":"reset"}`：daemon 走与 `set` 相同的事务路径（先校验整份状态、成功才 `save_state`），失败则整体回滚。
- 重置范围：pre/post/pan、EQ（18 段回到 1.0）、压缩器、Smart Volume、Bass、Clarity、Cure、Tube、卷积（关闭并卸载 IR）、Reverb、3D、VHE，以及 `preset_label` / `preset_path`。
- **保留**应用级设置：`quantum`、`output_safety_enabled`、`output_ceiling_db` 与设备路由——重置的是“音效”，不是“系统配置”。
- GUI：预设页「更多 → 重置全部效果…」，二次确认后发送 `reset`；成功后标题回到“未命名”、清除来源路径、清掉“已修改”标记。
- `DaemonClient` 把 `reset` 归入需要重新同步状态的命令，界面随即以 `get` 的结果刷新。

## 验收

```text
15/15 CTest 通过（GUI 用例 19 项通过、1 项按设计跳过）
```

- `daemon_protocol`：先设置 EQ/Bass/压缩/IR/预设名与 −6 dB 上限，再 `reset`，断言效果全回默认、IR 路径清空、预设名清空，而 Quantum=512、上限 −6 dB、安全开关关闭**原样保留**。
- `gui_ui`：`resetAllEffects(false)` 发出的命令是 `reset`，成功后 `presetPath_` 为空、标题显示“未命名”。

## 限制

- 重置不改变输出设备选择，也不会重新加载 IR（IR 路径被清空，需要重新选择）。
- 重置会覆盖 `state.json`，旧参数不保留副本；需要回退只能靠事前保存的预设文件。

# M4-39 — 调试控制台可用性：滑块、键盘输入与实时生效

> 状态：`done`；日期：2026-12-26
> 关联：`src/gui/DebugDialog.{h,cpp}`、`src/gui/ParameterControl.cpp`、`tests/gui_ui_test.cpp`

## 现象

1. 调试项的步长很小，逐格点击才能达到大范围，没有滑块；
2. 键盘输入数值还没提交就被 1 Hz 状态推送覆盖回去；
3. 疑问：这些内部参数是否是热加载的。

## 根因

- 调试项原来只是裸 `QDoubleSpinBox`，没有滑块，也没有可用的快速粗调；
- `DebugDialog::applyState()` 每次后端状态到达都无条件 `setValue()`，正在输入或拖动中的
  控件被旧状态覆盖；止步于 `keyboardTracking=false`，输入尚未 commit；
- 对话框按钮默认 `autoDefault`，回车会激活按钮（可能触发重置/关闭），而不是提交输入。

## 实现

- 所有调试项改用共享 `ParameterControl`（滑块 + 可编辑输入框 + ↺ 单项重置）：
  滑块一步可跨全量程，输入框保留精确小数（ParameterControl 的 decimals 现按 step 推导，
  以后步骤 0.0001/0.001 不再被截到 2 位）；分组/全部恢复默认保留。
- `applyState()` 跳过 `ParameterControl::editing()` 为真的控件（滑块按下或输入框有焦点），
  状态同步等编辑结束后自动追上；避免 1 Hz 推送覆盖正在输入的值。
- 调试对话框内全部 QPushButton 设为 `autoDefault=false`，回车只提交输入框数值。
- 调试参数生效路径未改：仍是 `set` → `apply_snapshot` → `parameter_epoch` 奇数事务 →
  RT 线程下一个音频块 `capture_params()` 读取并应用（48 kHz/256 约 5.3 ms），
  无需重启 daemon。`DspChain` 在参数变化时按块重建相应滤波器系数，增益平滑保持。

## 验证

- `gui_ui_test::debugConsoleUnlocksBySevenClicksAndShowsState` 扩展：
  - eq_q 滑块直接拖到两端得到 12.0 / 0.3；
  - 输入框中键入 2.75（`keyboardTracking=false` 时为未提交文本），送入旧状态后文本保持 2.75；
  - 回车提交后 `value()==2.75`，说明未被对话框按钮拦截；
  - 调试对话框重新打开/直接 `openDebugConsole()` 路径仍通过。
- 15/15 CTest 通过。

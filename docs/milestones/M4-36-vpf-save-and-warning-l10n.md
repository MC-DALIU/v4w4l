# M4-36 — VPF 保存不消「已修改」与警告本地化

> 状态：`done`
> 日期：2026-12-03
> 关联：`src/gui/MainWindow.cpp`、`src/gui/DaemonClient.{h,cpp}`、`src/daemon/main.cpp`、
> `tests/gui_ui_test.cpp`、`tests/daemon_protocol_test.cpp`

## 问题

1. 打开 `.vpf` 后点「保存」：提示「兼容音效导出成功」，但左上角仍显示「已修改」。
2. 同一张界面里，红条提示是英文 `preset IR unavailable; convolution disabled`，
   与全中文界面不一致。

## 根因

- `saveGlobalToPath()` 只在 `!compatibility`（JSON）分支里调用 `setModified(false)`、
  更新 `presetPath_` 与标签；`.vpf` 走 `save_preset` 时整段被跳过，标记永远不会清。
- 警告文本由 daemon 直接给出英文串（同时也会进日志/CLI），GUI 原样显示，没有本地化入口。

## 实现

- 保存回调不再分支跳过：两种写入都会落盘完整状态，因此都执行
  `presetPath_` 更新、按 `editRevision_` 守卫的 `setModified(false)`、
  `rememberPreset()` 与身份 patch。VPF 导出仍提示「兼容音效导出成功」；
  若 daemon 同时返回 warning，则改为「兼容音效已导出，部分项目无法写入 VPF」。
- 警告结构化：daemon 在 `warning` 旁增加 `warning_code`（`ir_missing`、
  `state_save_failed`）与 `warning_detail`。GUI 按 code 显示中文摘要，
  并把原始英文文本放进 tooltip，保留排障信息；未知 code 仍显示原文。
- `DaemonClient::onWarning` 签名改为 `(text, code)`。

## 验证

- `gui_ui_test::vpfSaveClearsModifiedState`：断言命令是 `save_preset`、
  路径正确、回执后 `modified_==false`、`presetPath_` 更新、标题变成文件基名。
  该用例在修复前会失败（旧代码不会清标记）。
- `daemon_protocol_test`：缺 IR 的预设加载后 `warning_code == ir_missing`。
- 15/15 CTest 通过。

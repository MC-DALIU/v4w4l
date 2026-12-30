# M4-49 — 高级页内调试参数、随预设保存与顶栏重置

> 状态：`done`；日期：2026-12-30
> 关联：`src/gui/DebugPanel.{h,cpp}`、`src/gui/MainWindow.{h,cpp}`、`src/gui/EffectPages.cpp`、`src/daemon/main.cpp`、`src/daemon/ControlPolicy.h`、`tests/`

## 改动

- **左侧导航新增「高级」页**：原 7 连击版本号打开的调试参数面板改为嵌入页面的 `DebugPanel`；
  保留按分组标签页、70 个 `ParameterControl`（滑块 + 精准输入 + 单项复位）、JSON 补丁框、
  分组/全部恢复默认。移除关于页版本号 7 连击入口与旧弹窗；`--debug` / 单实例转发改为跳到此页。
- **调试参数随预设保存**：
  - `effects_document()` 不再删除 `debug`，`save_json` 写出的 v2 JSON 预设包含完整 `debug` 对象；
  - `load_json` 不再擦除 `debug`，由 `apply_snapshot` 校验后应用；
  - `ControlPolicy::validate_document` 允许 v2 effects 预设携带 `debug`；
  - `reset_effects` 将 70 项 `DebugTuning` 恢复为 `DebugParams.h` 默认值（JSON 可再次保存/加载）。
  - VPF 兼容格式没有对应字段，保持原有限制；高级页文案已说明。
- **顶栏重置按钮**：在「保存」左侧新增「重置」按钮（对象名 `resetAll`）；点击后弹出
  `QMessageBox` 询问“确定要重置吗？”，取消不发送命令，确认后才调用 daemon `reset`。
  预设页「更多」菜单中的重复重置入口已移除。

## 补记（2026-12-30，rc20）

- rc19 的 Fedora CI 在 `Build and test` 失败（退出码 8）。本地将重置确认对话框测试改为重复定时器 +
  `activeModalWidget()`，避免不同 Qt 版本下单次 0ms 定时器错过模态框导致阻塞；并延长设备切换
  自动重启测试的等待超时。
- CI 工作流在 ctest 失败时会把失败摘要写入 check-run annotations，便于直接定位失败用例。
- rc20 的 Fedora 仍仅 `gui_ui` 失败（3.08s）。rc21 为 Fedora job 补装 `fontconfig dejavu-sans-fonts`
  （与 Arch/Debian 一致，避免无字体环境下的 GUI 布局断言差异），并扩展注解匹配 `FAIL!/Actual/Expected/Loc:`。
- 本地用 `env -i LANG=C LC_ALL=C QT_QPA_PLATFORM=offscreen ./build/gui_ui_test` 复现了 Fedora 的
  失败：`navigationSpacerTracksResize` 在 900×600 最小窗口下，新增「高级」后 9 个导航项 +
  原间距在 C locale 字体度量下总高度超过侧栏，导致关于行无法贴底。rc22 将导航项间距从 4 调到 2，
  该环境下 30 passed / 0 failed。

## 验证

- `control_policy_test`：effects 预设携带 debug 被接受，`effects_document` 保留 debug。
- `daemon_protocol_test`：携带 debug 的预设加载后应用到 `debug_tuning` 与 `get`；
  `save_json` 文件包含 debug；重置再加载后恢复；`reset` 把 debug 恢复为默认 6.0；
  `state.json` 仍持久化 debug。
- `gui_ui_test`：`advancedPageHostsDebugControls` 验证高级页控件数量、状态同步、滑块/键盘输入、
  不再有 7 连击弹窗、`openDebugConsole()` 跳到高级页；`resetButtonConfirmsBeforeReset` 验证
  按钮在保存左侧且点击弹出确认框；导航页数更新为 9。
- `ctest` 15/15 通过。

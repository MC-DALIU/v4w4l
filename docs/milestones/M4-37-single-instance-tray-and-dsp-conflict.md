# M4-37 — 单实例托盘、设置开关可用性与并发 DSP 防护

> 状态：`done`
> 日期：2026-12-06
> 关联：`src/gui/SingleInstance.{h,cpp}`、`src/gui/main.cpp`、`src/gui/MainWindow.{h,cpp}`、
> `src/gui/EffectPages.cpp`、`src/daemon/main.cpp`、`tests/gui_ui_test.cpp`、`tests/daemon_protocol_test.cpp`

## 问题

1. **多个托盘图标**：有时会出现两个甚至多个 V4W4L 托盘图标（例如自启动拉起一次、用户从开始菜单再打开一次，或登录时自启动跑了开发构建树）。
2. **「窗口与托盘」两个选项在设置页总是灰色不可用**（即使把托盘图标收进 KDE「显示隐藏的图标」弹窗，或正常启动后都看到它是灰的）。
3. **上一次 Release 仍显示 Pre-release**：`v1.0.0-rc6` 打在 `97eb778` 之前，CI 仍跑旧工作流。
4. **隐性并发问题**：多个 GUI 同时连接会不会有多个音频处理器一起工作、或者与 JamesDSP / EasyEffects 同时处理导致听感异常？

## 根因

1. `v4w-gui` 没有单实例机制，`main.cpp` 每次都会新建 `MainWindow` 并注册一个新的 `StatusNotifierItem`。此外，本机自启动项曾指向仓库 `build/v4w-gui --tray`，而从菜单启动的是 `/usr/bin/v4w-gui`。
2. **UI 初始化顺序 bug**：`MainWindow` 构造函数里先调用 `makeSettingsPage()`（第 131 行）再调用 `setupTray()`（第 193 行）。创建「窗口与托盘」复选框时 `tray_` 还是 `nullptr`，所以无论托盘实际是否在 KDE 里可见（包括被收进「显示隐藏的图标」弹窗），这两个控件在 rc5/rc6 里**永远是灰色的**。另外，如果自启动进程比 `plasmashell` / `StatusNotifierWatcher` 早到，单次检查 `isSystemTrayAvailable()` 也可能暂时返回 false。
3. 音频端 `v4wd` 早已通过 `$XDG_RUNTIME_DIR/v4w.sock.lock` 的 `flock` 保证了单实例（多开 GUI 只会连到同一个 daemon）。真正的音频重叠风险来自**其他 DSP（JamesDSP / EasyEffects）**：在 `--stream-route` 模式下，daemon 原先只在 `--takeover` 模式拦截 `jamesdsp_sink`，而没有在默认路由里排除其他 DSP 的虚拟 sink，也没有通知 GUI。

## 实现

- **GUI 单实例（`SingleInstance`）**：通过 `$XDG_RUNTIME_DIR/v4w-gui.sock` + `.lock` 限制每个用户会话只存在一个 `v4w-gui` 进程和一个托盘图标。再次从菜单启动不带 `--tray` 时，把已有窗口唤起到前台并退出；再次带 `--tray` 启动时仅确认存活后退出。
- **修复「窗口与托盘」选项永久置灰 & 冷登录时序**：
  - 抽取 `MainWindow::updateTrayPreferencesUi()`，在 `makeSettingsPage()` 与 `setupTray()` 完成时都同步更新两个复选框的启用状态、提示与勾选值，并双向同步 `startAtLogin` 的托盘菜单项和设置页复选框。
  - 在非 `offscreen` 环境下，若刚登录时桌面托盘宿主尚未就绪，最多以 1 秒间隔重试 15 次等待 `StatusNotifierWatcher` 注册成功，期间保留后台等待不直接退出；超时仍不可用才显示窗口并回退为普通关闭退出。
- **并发 DSP 检测与隔离（daemon + GUI）**：
  - `is_other_dsp_sink()` 识别 `jamesdsp_sink` 与 `easyeffects_sink`：`sink_available()`、`fallback_sink()`、`retarget()` 和默认路由逻辑不再把其他 DSP 的虚拟 sink 当作输出设备（避免音频串联两遍 DSP）。
  - `get` 状态返回 `other_dsp_active` 与 `other_dsp_sink`；检测到其他 DSP 运行时，GUI 顶部弹出中文横幅警告（支持「清除提示」，之后同类轮询不再反复打扰，直到对方退出后再次出现）。
- **CI 发布修复**：`packages.yml` 已在 `97eb778` 改为 `prerelease: false`，本次随 `v1.0.0-rc7` 正式生效；同时微调 Release 标题模板以区分候选版与正式版。

## 验证

- `gui_ui_test::singleInstanceHandoff`：验证次实例 `--tray` 不弹窗、普通启动能激活主实例并退出。
- `gui_ui_test::trayAndAutostartPreferences`：回归断言 `makeSettingsPage()` 之后 `tray_` 挂载时 `updateTrayPreferencesUi()` 会启用两个复选框。
- `gui_ui_test::otherDspWarningBannerLifecycle`：验证并发 DSP 警告横幅展示、用户关闭后 1 Hz 轮询不重复弹出、对方退出后自动收起并允许下次再提醒。
- `daemon_protocol_test`：验证 `jamesdsp_sink` 不会被选作目标/回退设备，`get` 正确报告与清除 `other_dsp_active`。
- KDE Wayland 实机探针验证：`isSystemTrayAvailable=1 trayAvailable=1 closeToTrayEnabled=1 startAtLoginEnabled=1`。
- 15/15 CTest 通过。

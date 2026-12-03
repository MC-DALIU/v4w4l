# M4-35 — 系统托盘图标与登录自启动

> 状态：`done`
> 日期：2026-12-03
> 关联：`src/gui/MainWindow.{h,cpp}`、`src/gui/main.cpp`、`src/gui/EffectPages.cpp`、`tests/gui_ui_test.cpp`

## 背景

控制面板只能从菜单启动，用完关掉，下次再开；音频处理其实一直在 `v4wd` 里跑，
窗口只是个控制面。用户希望在托盘常驻：关闭窗口不退出、随手能开关旁路。

## 实现

- `MainWindow::setupTray()`：`QSystemTrayIcon` + 菜单
  - 显示控制台（单击/双击图标同样切换）
  - 全局旁路（与标题栏复选框双向同步）
  - 重置全部音效…、关于 V4W4L
  - 登录时自动启动、关闭窗口时留在托盘
  - 退出
- 图标优先用主题图标 `io.github.v4w4l.V4W4L`（包里已安装 SVG），
  本地构建树找不到时回退到代码绘制的「W」标记，避免托盘空白。
- `closeEvent`：托盘可用且「留在托盘」开启时只 `hide()` 并忽略事件，
  第一次提示“控制台已收起，音乐处理没有中断”；关掉该选项后关闭窗口
  会显式 `quit()`（因为 `setQuitOnLastWindowClosed(false)` 后不会自动退出）。
- `--tray` / `--hidden`：启动后不显示窗口（供自启动使用）。
  无托盘环境忽略该参数，仍正常显示窗口。
- 登录自启动写 `~/.config/autostart/v4w-gui.desktop`，`Exec="<当前可执行文件>" --tray`；
  测试可用 `V4W_AUTOSTART_DIR` 重定向。
- 设置页新增「窗口与托盘」卡片：两个开关 + 说明「不写进预设、不改变已加载音效」。
  无托盘时两者置灰并给出提示。
- 托盘偏好存 `QSettings` 的 `ui/closeToTray`、`ui/trayHintShown`（GUI 本地，非 daemon 参数）。

## 验证

- `tests/gui_ui_test.cpp::trayAndAutostartPreferences`：offscreen 下无托盘 → 控件禁用、
  关闭不被吞；自启动文件写入/删除、`Exec` 带 `--tray`、图标名正确；偏好跨实例持久化。
- 真机（KDE Plasma Wayland）实测：`v4w-gui --tray` 启动后无窗口、进程存活，
  D-Bus 上出现 `StatusNotifierItem`，`Title=v4w4l`、`IconName=io.github.v4w4l.V4W4L`、
  `Status=Active`、ToolTip 为「V4W4L · 音频控制台」。
- 15/15 CTest 通过。

## 顺带修正

- `CMakeLists.txt` 的 `V4W_RELEASE_TAG` 从 `CACHE` 改为 `if(NOT DEFINED)` 守卫：
  旧缓存会把版本号钉死在 `rc4`，导致 `strings v4w-gui` 与包版本不一致。
- `packaging/io.github.v4w4l.V4W4L.metainfo.xml` 的 release 条目此前一直停留在 rc2
  （两次替换因日期字符串不匹配而未生效），现补到 rc5 并附 rc4/rc5 说明。

## 已知限制

- 未做单实例：从菜单再点一次会开第二个窗口（托盘里会有两个图标）。
- 托盘仅在提供 StatusNotifier 的桌面（KDE/GNOME+扩展/sway+waybar）可用。

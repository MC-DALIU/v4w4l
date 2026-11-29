# M1-04 — Qt6 GUI 骨架

> 状态：`done`（骨架，不含 V4W 效果 UI）
> 日期：2026-11-15
> 关联：`src/gui/main.cpp` · [M1-03 控制 socket](M1-03-control-socket.md)

## 目标

先让 GUI 能连上 `v4wd`、显示/修改基础参数，为后续完整 V4W 控制面板打底。

## 完成内容

- `src/gui/main.cpp`：Qt6 Widgets 单窗口
  - 前置音量、后置音量、声道平衡、旁路复选框；
  - `QLocalSocket` 连接 `$XDG_RUNTIME_DIR/v4w.sock`；
  - 断线每 2 秒自动重连；
  - 收到 daemon 状态后回填滑块（用 `QSignalBlocker` 避免回环）。
- 构建：

```bash
g++ -std=c++20 -O2 -fPIC -no-pie \
  $(pkg-config --cflags Qt6Widgets Qt6Network) src/gui/main.cpp \
  $(pkg-config --libs Qt6Widgets Qt6Network) -o build/v4w-gui
```

## 证据 / 验收

- `QT_QPA_PLATFORM=offscreen timeout 3 ./build/v4w-gui` 能正常启动/运行（timeout 退出码 124）；
- daemon 侧 `get` 返回正常；GUI 连接不崩溃。

## 产物

| 产物 | 路径 |
|---|---|
| GUI 源码 | `src/gui/main.cpp` |
| 构建产物 | `build/v4w-gui`（gitignore） |

## 限制 / 风险

- 只有基础音量/pan，没有 V4W 的 11 个效果、模式、预设、EQ。
- 没有 systemd/托盘/自动启动。
- `-no-pie` 是当前发行版 Qt6 链接的临时要求，后续 CMake 会处理。

## 下一步

- 按 V4W 布局做模式切换、效果页、EQ/压缩器对话框；
- 把预设列表、IRS、状态显示接进 GUI。

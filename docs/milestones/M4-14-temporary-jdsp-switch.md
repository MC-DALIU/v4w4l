# M4-14 — 查明登录后退出并临时切回 V4W

日期：2026-11-18；状态：done（用户选择仅今天临时切换）。

## 目标与原因

用户开机后GUI未连接。日志确认v4w.service启用且08:16:59正常启动，约运行7分钟后，08:23:51 JamesDSP sink检测触发互斥退出，08:23:53以exit0结束。Restart=on-failure没有重启正常退出进程。本机仍存在JamesDSP登录自启动项。

## 用户决定与处理

用户明确选择“今天临时使用V4W4L”，不授权禁用JamesDSP自启动。正常SIGTERM退出当前/usr/bin/jamesdsp，确认sink消失，再systemctl --user start v4w.service。没有改动自启动配置、DSP源码或用户效果参数。

## 验证

服务active；控制socket get返回ok；原保存EQ/Bass启用状态正常；默认sink为v4w_sink；目标Example headset 数字立体声 (IEC958)；quantum256。pw-link实图确认FL/FR输入和输出连线均存在。已打开GUI按原逻辑自动重连，无需重启窗口。

## 限制与下一步

JamesDSP自启动保持原样，下次登录/手动运行JamesDSP仍可能触发V4W互斥退出。没有改为Restart=always或强制allow-jdsp，避免制造争抢循环。永久选择默认音效器需用户后续明确指示。本次未重启电脑验证。

## 日志补充（2026-11-18）

- `~/.config/autostart/jdsp-gui.desktop` 存在；
- journal 显示 `JamesDSP for Linux` 在 08:17:03 随登录自启动；
- V4W service 08:16:59 启动，08:23:51 JamesDSP sink 出现后 V4W 按互斥退出。

因此 JamesDSP 自启动是真实存在的；“打开旧 UI”可能触发了 sink/设备切换，
但不是唯一原因。长期策略仍需用户二选一或做显式启动协调。

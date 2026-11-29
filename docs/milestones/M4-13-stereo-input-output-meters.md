# M4-13 — 输入/输出 L/R 双声道电平表（OBS 风格）

> 状态：done（实现与回归验收；新GUI已构建，用户视觉复核待下次）
> 日期：2026-11-17

## 目标

用户反馈原有“输入/输出”两条合并电平易误解，参考OBS设计重做为带左右声道的紧凑表盘，放置在窗口底部状态区（采用横向布局）。

## 完成

- daemon真实四路采集：RT从il/ir/ol/or分别取绝对值max，meters与get返回 input_peak_l/r、output_peak_l/r；旧聚合字段保留为对应左右max。四路独立256槽原子环，读者独立cursor，无锁/无分配/不读时钟。
- 新StereoMeter控件：输入/输出各一组L/R条形，绿色 < −18、黄色 −18…−6、红色 > −6 dBFS，白色峰值保持线（1秒保持后12dB/s回落），过载指示保持2秒，点击表盘清除。
- 底部布局重构：左侧状态列（连接/路由/目标设备/采样率/处理状态），右侧两组横向表盘；窄窗口自动减少刻度标签（−60/−36/−18/−6/0）。
- 独立MeterClient约30Hz查询、单在途、无积压、隐藏/最小化停止；首次未拿到四路字段时标记不可用显示“—”。
- 数字不再挤占表盘，采样率单独显示；普通get仍1Hz。

## 验证

- 完整12/12 CTest通过（新增stereo meter hold/click/resize测试、四路采集窗口聚合/左右隔离/多读者/并发测试）。
- 12项CTest：ui_dsp_regression、output_limiter、meter_history、meter_protocol、control_policy、daemon_protocol、gui_ui、dsp、convolver、convolver_true_stereo、vpf_export、preset_sweep 全部通过。
- 900×600/1024×768截图检查，无横向滚动、按钮不超宽；表盘底部固定高度不挤压页面。
- 服务重启后音效参数逐项与备份差异为空；路由目标为Example headset 数字立体声 (IEC958)。

## 产物

- src/core/MeterHistory.h（四路窗口聚合）
- src/daemon/main.cpp（四路meters/get字段）
- src/gui/StereoMeter.{h,cpp}、MeterClient.{h,cpp}、MeterBallistics.h、MainWindow布局
- tests/meter_history_test.cpp、gui_ui_test.cpp 更新

## 限制 / 风险

- 采样峰值不是true-peak/RMS/响度计；显示ballistics约30Hz刷新、24dB/s回落（峰值保持线另有1秒/12dB/s）。
- 新GUI已构建但尚未在本机窗口人工复核（本收工点GUI关闭），用户下次打开确认视觉效果；offscreen截图不等同真实主题/桌面复核。
- 底部表盘在极小逻辑宽度下会缩减刻度，仍保留L/R及颜色段。
- 短时CPU测量为整进程开销；未做纯显示增量隔离。

## 下一步

用户打开 build-ui-rebuild/v4w-gui 确认表盘视觉；如需继续可调尺寸/刻度/回落速度。四路电平供后续可能的分声道校准使用。

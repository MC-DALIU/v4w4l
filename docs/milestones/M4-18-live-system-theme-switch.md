# M4-18 — 系统明暗主题动态切换兼容

> 日期：2026-11-18
> 状态：done（修复及调色板回归通过；实际KDE自动切换待用户复核）

## 对齐的新增进度

已读取用户提供的 dsh-session-session-a15bf8d8-0eb2-44b1-9f4f-b39c9fa7a23d.zip。旧会话新增内容结束于2026-11-18 20:03导出。与当前工作区核对：HEAD c2c8342；此前75c197d修复路由状态adopt/recover，48b7bcd提交M4-14/M4-15记录。

- 用户已人工确认L/R表盘视觉可用。
- 服务改为 --stream-route：物理设备保持默认sink、应用流经metadata导向虚拟sink；不要回退到旧默认sink接管，也不要强制物理设备100%音量。
- 原版准确EQ数据不随分发，打包/发布仍暂缓。
- 旧会话发现ALSA保存状态中物理声卡 PCM为0，但未证明每次唤醒都由同一途径触发；其建议的alsactl store是否已由用户执行，本轮未核实。
- JamesDSP长期互斥策略未确定，本轮不更改其自启动。

## 问题与修复

用户KDE自动从浅色切换深色后，窗口背景为深色，分组/按钮/列表等仍留浅色或深色文字，导致对比度异常。

当前GUI只在main入口设置一条全局样式表，涉及字体weight及按钮padding，没有显式颜色。移除非必要的应用样式表，避免控件通过Qt样式表包装层与原生桌面主题各自处理动态调色板；所有控件交回原生style/palette。保留现有布局、导航delegate和语义调色板绘图，不硬编码整套明暗颜色、不重新构建窗口、不改变音频。

此为根据代码和截图定位的兼容性修复；未以实际KDE切换前后调试堆栈证明Qt内部缓存机制，因此不将具体内部原因视为已确证。

## 验证

- 新增livePaletteSwitchUpdatesExistingPages，使用同一个已打开窗口按浅→深→浅→深切换应用palette。
- 检查已存在的所有子控件Window/WindowText颜色、无局部样式表、下拉列表文本palette，遍历7页渲染。
- 生成build-ui-rebuild/theme-switch/live-dark.png及live-light.png并目视检查：背景、文字、卡片、列表、控件及电平表颜色一致。
- 完整12/12 CTest通过。
- 仅正常关闭旧GUI并启动build-ui-rebuild/v4w-gui；daemon PID仍为1421605，get参数逐项差异为空，默认sink仍为物理声卡物理设备；新GUI启动日志无报错。

## 产物与限制

修改src/gui/main.cpp、tests/gui_ui_test.cpp及本文。没有修改DSP、音频路由、服务启动参数、系统主题或用户配置。

自动回归使用应用调色板变化，不等同于完整KDE定时切换/第三方style插件集成测试。仍需用户在实际自动切换时观察；若复发，进一步捕捉运行时style和逐控件palette/resolve mask，而不是用定时强制调色板掩盖。

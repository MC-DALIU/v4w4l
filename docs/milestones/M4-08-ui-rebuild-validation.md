# M4-08 — 原生控制面板重构与整体验收

> 状态：`done`（本轮约定范围；用户视觉/听测仍可继续反馈）
> 日期：2026-11-16
> 关联：M4-06、M4-07、docs/UI-REBUILD.md

## 目标

将逐项调试参数面板重构为可靠的原生音频控制界面，纠正EQ预设误加载全部效果，并接入本机原版内置表。

## 完成内容

- 模块化Qt6 Widgets：main启动入口、MainWindow、EffectPages、DaemonClient、ParameterControl、EqEditor、EqPresetStore、AdaptiveCards、ChannelTest。
- 七页：均衡器/音色/动态/空间/卷积/预设/设置；固定全局保存、修改标志、旁路，以及设备/连接/路由/处理状态和最近块峰值。
- 参数控件统一滑块、精确输入、单位、单项重置；关闭效果明确可预调，卡片宽屏双列/窄屏单列，语义palette适配明暗主题。
- EQ理论频响与DSP共享系数；等比例dB、正确闭合的主题渐变、二维锚点命中、拖动不跳值、Shift精调、键盘、双击归零、撤销重做、会话内仅EQ A/B。
- EQ原版/用户预设只提交18段gain，不改开关或其他参数；JSON/禁用EQ的VPF也可仅提取曲线。
- 本机11项原版表准确读取，程序不内嵌数值；已放用户本地数据目录避免依赖启动cwd。
- 新全局音效JSON不含Quantum；预设页紧凑工具栏、搜索、详情、空状态、全局格式过滤；VPF兼容导出放更多菜单。
- 可靠串行请求id、65ms增量合并、初次get门控、ack后权威读取、晚到读取保护、失败回读、断线不重放旧修改；保存后又编辑不会误清修改标志。
- 补SmartVolume、混响宽度、Clarity等效dB、音频场景/Quantum双向回填；输出硬限幅置设置并明确其行为。
- 普通滚轮传递页面滚动，Ctrl才改参数；声道测试现场生成低电平文件，不依赖cwd，不改平衡/交换/其他效果。
- 默认窗口按可用屏幕空间限制，最低逻辑尺寸900×600；1024×768可用。

## 证据 / 验收

### 构建与测试

```sh
cmake -S . -B build-ui-rebuild -G Ninja -DBUILD_TESTING=ON
cmake --build build-ui-rebuild -j2
ctest --test-dir build-ui-rebuild --output-on-failure
```

最后结果：**9/9 CTest通过，0失败**。

包括：动态DSP、控制策略、真实handler socketpair、Qt GUI、原有DSP/卷积/true-stereo/VPF导出/fixture解析。Qt GUI覆盖：

- 初始同步写入门控；7页900×600及1024×768无横向裁切。
- EQ鼠标点击不跳值、拖动、键盘、undo/redo、A/B、raw夹限。
- EQ JSON和禁用EQ的VPF往返。
- request_id匹配、晚到读取保留新编辑、失败回读、断线丢弃编辑。
- 保存期间产生新编辑仍保留已修改标记。
- 普通滚轮不调值并滚动父页面。

额外本机原版隔离测试（不附带原版数值fixture）：

```sh
QT_QPA_PLATFORM=offscreen V4W_TEST_LOCAL_EQ=1 \
  ./build-ui-rebuild/gui_ui_test optionalOriginalEqIsolation
```

通过：读取11项，选择“摇滚乐”只发cmd/request_id/eq_gains三个键；EQ开关仍关闭，不传Bass/pre/Quantum等。

### 视觉检查

生成并检查明暗主题、7页、900×600/1024×768/1440×900共42张图：

```sh
QT_QPA_PLATFORM=offscreen V4W_UI_SCREENSHOTS="$PWD/build-ui-rebuild/screenshots" \
  ./build-ui-rebuild/gui_ui_test optionalScreenshots
```

root检查EQ、预设、动态和设置截图。所有页自动检查无横向滚动/按钮超宽。offscreen截图不代表平台装饰/全部高DPI组合已人工验证。

### 现场切换

- 正常停止原GUI与daemon（验证精确PID/exe，无kill-9），先保存本机研究目录备份。
- 启动 `build-ui-rebuild/v4wd --takeover` 和 `build-ui-rebuild/v4w-gui`。
- 比较旧state全部参数与新get：**差异为空**；GUI连接之后再次比较仍为空。
- 目标设备保持Example 2.1 Speaker，默认v4w_sink，配置/启动quantum均256，输入/输出link标志true。
- 用静音WAV触发处理：has_processed=true，process_quantum=256，无播放可听测试音，无更改音效参数。
- 现场GUI日志无报错，daemon正常载入旧状态并连图。

## 产物

- 新模块化GUI、共享EQ理论响应、完整daemon状态协议及回归测试。
- docs/UI-REBUILD.md、JSON格式/LEGAL/README/STATUS及本里程碑索引更新。
- 本机非分发准确EQ数据：`~/.local/share/v4w4l/eq-presets.local.json`，源数据/证据/备份在gitignored研究目录。
- 本轮未打包、未发布、未提交git。

## 限制 / 风险

- 显示当前Linux引擎理论响应，不等于原版实测响应/频谱/ABX等价。
- A/B仅EQ；不做全效果自动响度匹配。尚无压缩增益衰减遥测、true-peak/CPU/xrun/总延迟实时测量。
- 峰值是最近处理块，暂停可能保留；路由标志不证明扬声器发声。现场只用静音确认callback，未代替用户听测。
- EQ实际每段−60…+13dB保留；旧原始值不丢弃。动态更新未作完整平滑过渡。
- 卷积旧FIFO延迟随调用块大小变化、RT分配/IR切换无淡化/旧IR对象保留到退出仍在，不能声称整个DSP实时安全。
- VPF兼容导出不包含所有JSON字段/IR路径。
- 本机原版EQ数值未核实再分发许可，不提交源码/资源/测试快照；公开发布前审查，不能发布整个工作树/缓存。
- 低于900×600逻辑可用空间的高缩放/小屏组合不保证适配，须另测。

## 下一步

用户直接在已打开的新窗口检查视觉和调音手感；继续校准DSP、音频稳定性和卷积实时性能。公开打包/发布等待用户后续明确指示。

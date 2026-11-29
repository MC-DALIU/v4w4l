# M4-32 — 关于页

> 状态：`done`
> 日期：2026-11-29
> 关联：`src/gui/MainWindow.{h,cpp}` · `src/gui/EffectPages.cpp` · `CMakeLists.txt` · `tests/gui_ui_test.cpp`

## 需求

在左侧导航底部加一个「关于」页，集中展示版本、许可、运行环境与法律边界。

## 实现

- 导航变为 8 页：均衡器 / 音色 / 动态 / 空间 / 卷积 / 预设 / 设置 / **关于**。
- 「关于」**固定在侧边栏最底部**，并且与其它 7 项**在同一个列表里**：列表第 8 行是一个 `Qt::NoItemFlags` 的占位行，高度随视口伸缩（`updateNavigationSpacer()`，跟随视口 `Resize` 事件），把「关于」顶到最底部。这样边框、圆角、选中色完全一致——早先用「两个独立列表」的方案在 KDE Breeze 下会呈现两种外观（上面的列表有蓝色圆角焦点框，下面的没有），已废弃。
- 页面分四块：
  - **V4W4L**：版本（`1.0.0-rc2`，来自 CMake 的 `V4W_RELEASE_TAG`）、许可 `GPL-3.0-only`、项目定位、作者；
  - **运行环境**：Qt 运行时版本、发行版与内核、后端连接状态、输出设备、采样率 / 处理块 / 已保存 Quantum（这四行随后端状态实时更新）；
  - **法律与边界**：非官方项目、不含原版资源、不读取原版 EQ 数值、DSP 为行为近似未做 ABX；
  - **动作**：「复制诊断信息」（复制版本、后端、设备、限幅状态到剪贴板，便于反馈问题）、「打开文档目录」（`/usr/share/doc/v4w4l`，源码构建时禁用并给出提示）。
- 版本号通过 `target_compile_definitions(v4w_gui PRIVATE V4W_VERSION=… V4W_RELEASE_TAG=…)` 注入，源码里保留 `dev` 回退，避免脱离 CMake 单编时编译失败。
- **页面索引显式化**：`MainWindow` 增加 `enum Page { EqPage … AboutPage, PageCount }`。原先离线保护逻辑假设「最后一页是设置页」（`page<pageCount-1`），加入关于页后会把设置页一起禁用；现在改为按枚举跳过设置页与关于页（设置页含「重启后端」，关于页只读，离线时都应可用）。

## 布局细节

首版用 `card()` 的 `QFormLayout`，出现两个问题（用户实测截图反馈）：

1. **长中文被截断**：表单字段列只按单行高度排版；
2. **键值不对齐**：短行用两列 `addRow(key, value)`、长行用跨列 `addRow(label)`，两种形态的列起点不同，`后端状态` 明显比其它行向右偏。

现在「关于」页的三块内容改用独立的 `QGridLayout` 小节（`QGroupBox` + 两列网格）：

- 第 0 列是关键名（左对齐、顶对齐），第 1 列是值标签，统一设置
  `QSizePolicy(Expanding, Minimum)` 并 `setHeightForWidth(true)`；
- 实测该组合能让长句自动换行、行高随之增长，且所有值从同一列起排——这是 `QFormLayout` 在这个场景下做不到的；
- 「法律与边界」的四条说明用跨两列的网格项。

后端状态在 `report()` 与 `setReady()` 里同步，不依赖状态到达顺序。

## 验收

```text
15/15 CTest 通过（GUI 用例 20 项通过、1 项按设计跳过）
```

新增 `aboutPageShowsVersionLicenseAndDiagnostics`：

- `navigation` 列表 7 项、`aboutNavigation` 列表 1 项（文字「关于」），且关于项在垂直方向上位于导航列表下方；
- `setPage(AboutPage)` / `setPage(PresetPage)` 正确定位到对应行；
- 版本标签含 `1.0.0`，许可含 `GPL-3.0-only`；
- 离线时设置页与关于页仍可用，效果页被禁用；
- `previewState` 后后端状态、输出设备、引擎三行随之更新；
- 点击「复制诊断信息」后剪贴板包含 `V4W4L` 与目标设备名。

同时把 `backendRestartControlsAvailableOffline` 从 `setPage(pageCount-1)` 改为 `setPage(SettingsPage)`，避免以后再加页面时再次失效。

离屏截图检查了 1440×900 / 1024×768 / 900×600 的明暗两种主题，长文本均正确换行、可横向滚动。

## 后续修正：占位行悬停与焦点框

实机截图反馈两个问题，均已修：

1. **占位行悬停出现灰带**：占位行虽然没有 flags，但委托仍会为 `State_MouseOver` 画悬停背景。`NavigationDelegate::paint()` 现在直接跳过 `Qt::ItemIsEnabled` 为空的行，什么都不画。
2. **导航外框消失**：Breeze 对 `QListWidget` 的行为是——未聚焦时画一圈细圆角边框，聚焦时**用强调色色环替换**它。启动时焦点落在「保存」按钮上，列表既没有焦点也看不到色环，于是外框看起来"没有"了。

   现在改为 `NavigationList`（`QListWidget` 子类）**自绘圆角边框**，不再依赖样式的焦点行为：未聚焦用 `QPalette::Mid`（边框色，1px），聚焦用 `QPalette::Highlight`（主题强调色，1.6px），圆角 4px，并关闭自身 `frameShape` 避免双线。颜色全部来自调色板，换主题/强调色会自动跟随，没有写死任何颜色。

## 限制

- 「打开文档目录」只在系统安装后可用（源码构建没有 `/usr/share/doc/v4w4l`）。
- 页面不含在线检查更新或版本对比，避免引入网络依赖。
- 占位行随视口高度实时计算，因此窗口很矮时「关于」会紧跟在「设置」后面（没有多余空间可推）。

# M4-26 — 限幅介入量如实显示、当前音效名可靠持久化

> 状态：`done`
> 日期：2026-11-21
> 关联：`src/daemon/main.cpp` · `src/daemon/ControlPolicy.h` · `src/gui/MainWindow.cpp`

## 1. 关闭安全限幅后仍显示“介入 1.1 dB”

**原因**：`limiter_reduction_db` 直接取的是限幅器内部的 `gain()`。限幅器即使被开关旁路，仍会继续跟踪信号并计算增益，所以界面照旧显示它“本可以”压多少，和实际施加的增益无关。

**修改**：
- daemon 只在**开关打开**时上报 `chain.limiter_reduction_db()`，关闭时上报 `0`——即上报的是**实际施加**的衰减。
- GUI 端：开关关闭显示「已关闭」；开启但未介入显示「未介入」；介入时显示 `x.x dB（上限 y dBFS）`，数值取绝对值（原实现符号是负的，容易误读）。

## 2. 重开 GUI 偶发变回“未命名”

原先只把路径存进 `QSettings`，启动时若文件存在才显示名字；一旦 QSettings 没写成（或文件被移动/改名），名字就丢。现在把显示名也放进 **daemon 状态**（`preset_label`）：

- `get`/状态文件包含 `preset_label`；GUI 加载/保存成功后既写 `QSettings`，也 `set {"preset_label": "<basename>"}`。
- 启动时优先用状态里的 `preset_label` 显示，`QSettings` 只作为回退。
- 它是**应用级显示字段**：与 quantum、输出上限一样**不写入 effects 预设**（`validate_document` 拒绝、`effects_document` 剥离），上限 200 字符。

这样即使 GUI 的配置文件丢失，只要后端状态还在，名字就能恢复；反之亦然。

## 验收

```text
15/15 CTest 通过（GUI 用例 17 项通过、1 项按设计跳过）
```

新增断言：

- `control_policy`：`preset_label` 接受字符串、拒绝非字符串与超长值、effects 预设不得携带。
- `gui_ui`：开关关闭时介入量显示「已关闭」且上限控件禁用；开启未介入显示「未介入」；有介入时显示数值；`preset_label` 能改变标题。

## 限制

- `preset_label` 只用于显示，不参与任何 DSP 计算，也不代表参数一定来自那个文件。
- 名字持久化依赖后端状态文件（`~/.config/v4w/state.json`）；若该文件被删除，仍会回到“未命名”。

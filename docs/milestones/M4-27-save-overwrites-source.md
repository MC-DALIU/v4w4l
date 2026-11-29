# M4-27 — 保存语义：直接覆盖源文件 + 另存为

> 状态：`done`
> 日期：2026-11-21
> 关联：`src/gui/MainWindow.{h,cpp}` · `src/gui/EffectPages.cpp` · `src/daemon/main.cpp` · `src/daemon/ControlPolicy.h`

## 需求

1. 已加载预设文件时，点右上角“保存”应**直接覆盖源文件**，不弹对话框。
2. 增加“另存为…”按钮承担另存功能。
3. 判断“是否已加载文件”**不得依赖当前音效的显示字符串**，否则会出现名字是“未命名”却弹对话框（或反之）。
4. 首次保存/另存为的默认文件名用**当前输出设备名**。

## 实现

### 用真实来源路径，而不是标题文字

- GUI 记录 `presetPath_`；daemon 状态新增 `preset_path`（应用级字段，和 `preset_label` 一样**不写入 effects 预设**，`validate_document` 拒绝、`effects_document` 剥离）。
- 加载/保存成功后同时写 `QSettings`、`preset_label`、`preset_path`；重开 GUI 时从 `get` 的 `preset_path` 恢复 `presetPath_`。
- `saveCurrent()` 只看 `presetPath_`：非空 → 覆盖该文件；空 → 转入“另存为”。**标题文字不参与任何判断。**

### 覆盖时保留原格式

- 源文件是 `.json` → `save_json`（scope effects）。
- 源文件是 `.vpf` → `save_preset`（兼容导出），避免把 VPF 悄悄改成 JSON。

### 另存为与默认文件名

- 顶部新增“另存为…”按钮；预设页工具栏同样拆成“保存 / 另存为… / 加载全局配置…”。
- 默认文件名取当前输出设备（`target_desc`，回退 `target`），过滤 `\ / : * ? " < > |` 并截断到 80 字符；空则用 `v4w-effects`。
- “更多 → 导出 .vpf（兼容）…”保留，同样使用设备名作为默认值。

## 验收

```text
15/15 CTest 通过（GUI 用例 18 项通过、1 项按设计跳过）
```

新增 `saveUsesRealSourcePathNeverTheLabel`：

- 状态里只有 `preset_label`、没有 `preset_path` 时，`presetPath_` 必须为空（不得凭标题推断）；
- 状态含 `preset_path` 时按该路径恢复；
- `defaultPresetFileName()` 等于当前设备名。

既有 `saveCompletionPreservesLaterEdits` 继续验证保存命令的 `cmd/scope/path`。

## 顺带修复：测试污染用户配置

`gui_ui_test` 之前会往真实的 `~/.config/V4W4L/v4w-gui.conf` 写入 `ui/lastPreset` 与 `ui/presetSources`（全是 `/tmp/gui_ui_test-*`）。现在测试在 `initTestCase` 里把 `QSettings` 的 UserScope 路径重定向到临时目录，`cleanupTestCase` 恢复；已清理本机被污染的文件（保留 `~/文档/v4w` 这一项）。

## 限制

- 覆盖保存依赖记录的源路径；若文件在外部被删除，再点“保存”会重新创建它（目录不存在则保存失败并提示）。
- `preset_path` 只是“上次来源”，不校验文件是否仍属于该布局格式。

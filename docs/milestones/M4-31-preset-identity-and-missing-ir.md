# M4-31 — 切换预设时名称不更新；缺失 IR 时整份加载失败

> 状态：`done`
> 日期：2026-11-22
> 关联：`src/daemon/main.cpp` · `tests/daemon_protocol_test.cpp`

## 现象

用户先加载预设 A，再加载预设 B，左上角仍显示 A 的名字；截图同时显示红色提示 `cannot load preset IR: …/TRacks Deluxe Bass Comp 2.irs`。

## 根因（两个叠在一起）

1. **加载失败**：`load_json` 会为预设里的 `ir_path` 调用 `restore_ir()`，IR 不存在时抛异常，整份预设回滚。用户那份 `example preset.json` 的 IR 在另一台机器上，于是在 `test machine` 上永远加载失败——名字当然停在上一个。
2. **身份竞态**：即使加载成功，`preset_label`/`preset_path` 原先只由 GUI 在收到 `ok` 后补发 `set`；而 daemon 在确认 `load_json` 后会立刻补一次 `get`，这一读到的还是旧标签，把乐观更新的标题又覆盖回去。

## 修改

- daemon 在 `load_json` / `load_preset` / `save_json` / `save_preset` 的事务里直接写入 `preset_path` 与 `preset_label`（文件名去扩展名）。这样紧随其后的 `get` 一定读到新身份，GUI 无需靠补丁纠正。
- IR 缺失不再让整份预设失败：
  - `load_json`：其余效果照常应用，`conv_enabled` 置 false、卸载卷积器、保留 `ir_path` 供用户排查，并返回 `warning`（GUI 显示红色提示条）。
  - `load_state`：启动时读到的状态若引用不存在的 IR，同样只关闭卷积并继续恢复其它参数，不再整份丢弃。

## 验收

```text
15/15 CTest 通过
```

`daemon_protocol` 新增/更新断言：

- 连续加载两份预设后，`get` 返回的 `preset_label`/`preset_path` 指向**后一份**；
- 加载引用缺失 IR 的预设返回 `ok:true` + `warning`，`conv_enabled` 为 false，`pre` 等效果已生效，身份更新为该文件名；
- 重新 `load_ir` 后卷积恢复，后续 DSP 接线检查照常通过。

## 限制

- 缺失 IR 时 `ir_path` 仍保留原样，界面会显示这个不存在的路径；找到文件后重新选择 IR 即可。
- 身份只在成功加载/保存时更新；失败时保持上一个，这是预期行为。

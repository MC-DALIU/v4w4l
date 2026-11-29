# M4-25 — VPF 字段清理、错误提示样式、EQ 预设卡片

> 状态：`done`
> 日期：2026-11-21
> 关联：`src/core/VpfPreset.h` · `src/daemon/main.cpp` · `src/gui/MainWindow.cpp` · `src/gui/EffectPages.cpp` · `tests/vpf_sanitise_test.cpp`

## 1. 加载 VPF 报 `cure_level out of range`

**原因**：`.vpf` 里有些字段并非我们假设的枚举——例如 Cure 档位在真实文件里可能是 `6226570` 这样的残留值。旧解析把这些值原样交给 daemon，`set`/`load_preset` 事务在最后的整份状态校验里判为越界，于是**整次加载回滚并报错**，用户看到的就是 `cure_level out of range`。

**修改**：`VpfPreset::load_vpf` 解析后统一清理：

| 字段 | 处理 |
|---|---|
| `cure_level` / `bass_mode` / `clarity_mode` / `vhe_room` / `bass_spk` | 枚举式：不在合法档位范围就**回退默认值**（0 / Natural / 0 / 60），而不是夹到最大值 |
| `bass_gain` / `clarity_gain` / `reverb_*` / `spatial_width` | 连续量：夹到引擎接受范围（如 width 1…3） |
| `pre` / `post` | 夹到 0…4 |
| `eq_gain[18]` | 非有限或负数回退 1.0（0 dB） |

daemon 侧对 `cure_level`、`spatial_width` 再做一次夹限，双保险。

**验证**：用 9 个真实 `.vpf` 样本跑解析，全部落在合法范围（cure 均为 0，bass_spk 40…68，width 1.00…1.86）。新增 `vpf_sanitise_test`：把 fixture 的 cure/bass_mode/vhe_room/width/pre 改成垃圾值后仍能解析，并断言回退/夹限结果。

## 2. 错误提示改成红色条

- 顶部警告（如加载失败）：整条 **#b3261e 底 + 白字 + 圆角**，与 KDE 风格一致；“清除提示”按钮保留。
- 左下角“未连接控制端”：同样红底白字的小胶囊；连上后端后样式自动清除。
- 这两处是**有意固定配色**（错误语义），`gui_ui_test` 的调色板回归对它们加了明确豁免，其余控件仍必须跟随主题。

## 3. EQ 预设卡片瘦身

原来的卡片只有一行按钮，靠 `addStretch()` 撑开，空得很难看。改为单行紧凑布局：左侧一句说明“只读写本机的 18 段增益；打开 JSON / VPF 时仅提取 EQ 曲线”，右侧“打开 EQ…”/“保存 EQ…”，卡片垂直策略设为 Fixed。

## 验收

```text
15/15 CTest 通过
```
（新增 `vpf_sanitise`；`gui_ui` 调色板用例对两个固定错误样式的标签豁免。）

离屏截图确认：未连接时左下角为红色胶囊；EQ 预设卡片高度回归到单行。

## 限制

- 枚举字段的回退是“默认值”而非“保留原文件语义”；原文件里那些异常值本来也没有可解释的含义。
- 红色错误条使用固定颜色，不随明暗主题变化（与 KDE 一致）。
- VPF 里 `conv_enabled=1` 但 IR 路径是 Windows 路径的预设，加载时仍会提示找不到 IR 并保持卷积关闭，这是既有行为。

# M0-06 — EQ 18 段频点确认

> 状态：`done`（频点已确认；Q/滤波器类型待测）
> 日期：2026-11-15
> 关联：`schema/eq_bands.json` · [V4W 规格 §EQ](../V4W-SPEC.md)

## 目标

确认 V4W Equalizer 的 18 段到底是哪些频率，以及 raw 值与 dB 的关系；
这是实现 EQ 和导入 `.vpf` 的必要条件。

## 完成内容

- 通过 UI Automation 打开 V4W 的“均衡器”对话框，读取/截图 18 个滑块下方的频率标签。
- 确认 18 段中心频率（按 UI 标签）：

```
65  93  131  185  262  370  523  740
1.0k 1.5k 2.1k 3.0k 4.2k 6.0k 8.4k 11.8k 16.7k 20k
```

- 确认 raw 值是**线性增益**：`1.0 = 0dB`，`0.0` 会把该段压到 -∞；
  对话框显示范围约 `-120dB..+13dB`。
- 用 18 个单段 ×2（约 +6dB）预设做了 sweep 采集；低频段相邻滤波器重叠较大，
  单段 sweep 拟合会出现重复/偏移，最终频点以 UI 标签为准。
- 生成 `schema/eq_bands.json`。

## 证据 / 验收

- 截图：`data/captures/2026-11-15/eq_dialog.png`
- 18 条 `eq_band_00..17_sweep.wav`，单段 boost 的 STFT 峰值落在对应标签附近；
  低频/高频相邻段重叠较大，单靠 sweep 拟合会重复，最终以 UI 标签为准。

## 产物

| 产物 | 路径 |
|---|---|
| 频点 schema | `schema/eq_bands.json` |
| 18 条单段 sweep | `data/captures/2026-11-15/eq_band_*.wav` |
| EQ 对话框截图 | `data/captures/2026-11-15/eq_dialog.png` |

## 限制 / 风险

- 每段的 **Q / 滤波器类型（peaking biquad?）** 还没测；需要用单段 sweep 的 -3dB 带宽拟合。
- `raw` 最大值/显示 +13dB 对应关系还没确认（可能是 4.47 线性）。
- 一次“数组 index 8 → UI 第 2 段 -120dB”的测试是**无效的**：当时传入了带双反斜杠的
  路径，V4W 报“文件名无效”，UI 显示的是旧状态。映射仍需用正常绝对路径重测。
- EQ “实时调节”开关影响系数更新方式，尚未实现。

## 下一步

- 用 18 条单段 sweep 拟合 Q；
- 在 Linux 侧实现 18 段 peaking biquad 级联，先对齐频响。

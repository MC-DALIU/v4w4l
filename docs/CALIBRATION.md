# 校准记录（现有 46 条 Windows 录音）

> 数据：`data/captures/2026-11-15/`（48kHz，5s log sweep）
> 方法：STFT 复数谱比 `band/flat`，再对理论滤波器做最小二乘拟合。

## EQ 18 段

用单段 +6dB sweep 拟合 Q（固定标签频点，允许整体增益偏移）：

| Q | 平均 RMSE (dB) | 中位数 |
|---|---|---|
| 0.7 | 2.09 | 2.09 |
| 1.0 | 2.13 | 2.10 |
| 1.4 | 2.20 | 2.13 |
| 2.0 | 2.26 | 2.20 |
| 2.8 | 2.29 | 2.26 |
| 4.0 | 2.30 | 2.31 |

结论：现有数据更支持**较宽的 Q（≈0.7）**，而不是当前占位 1.4；
但拟合残差都在 2dB 左右，且中心频率有明显偏移，不能盲目改。
代码里暂保留 Q=1.4，等更好的测量。

## Bass（05_bass_max）

拟合 low-shelf：

```text
f0=72.4 Hz  Q=1.74  gain=9.7 dB
```

当前代码（raw=7）大约 `f0=200 Hz, Q=0.7, gain=14.8 dB`，差距明显。
可能是 V4W Bass 不是简单 low-shelf，或 sweep 频响被系统重采样影响；
需要 pink-noise/多音验证后再改。

## Clarity（06_clarity_xhifi）

拟合 high-shelf 落到边界：

```text
f0=7304 Hz  Q=0.43  gain=25 dB（上界）
```

说明 V4W Clarity 不是单纯 high-shelf，可能含谐波激励；
当前 8.2dB high-shelf 只是“有清晰度提升”，不是复刻。

## Windows 采集阻塞（2026-11-16）

V4W 主窗口被最小化到 `(-32000,-32000)`，pywinauto UIA 返回的
`buttonBox_Mode` 坐标仍在屏幕外（约 32574），loader agent 无法打开文件对话框。
已给 `v4w_loader_agent.py` 加 win32 `restore()`，但 UIA 坐标仍不刷新；
需要在 Windows 桌面上**手动打开 ViPER4Windows 控制面板并保持不最小化**，
再继续 pink-noise 采集。

## 结论

- 现有数据足以做**方向性校准**，不足以逐系数复刻；
- 在拿到更干净的测量前，不改动 DSP 常量；
- 下一步：用 Windows 做 pink-noise/多音/真实 IRS 的针对性 capture，
  或直接以现有实现交付并标注“近似”。

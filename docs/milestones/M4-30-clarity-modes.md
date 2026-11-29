# M4-30 — Clarity 三种模式真正区分

> 状态：`done`
> 日期：2026-11-22
> 关联：`src/core/DspChain.h` · `tests/effects_test.cpp`

## 问题

用户在两台机器上都听不出 ViPER Clarity 的 Natural / OZone+ / X-HiFi 差别。

原因：三种模式共用同一个高频 shelf，只把拐点在 1.2 / 1.6 / 2.2 kHz 之间移动，Q 和增益完全相同。对大多数耳机来说，这几个拐点的差异不到 1 dB，等于同一个效果换了名字。

## 修改

按模式使用不同的滤波结构（增益仍由 `clarity_gain` 控制，`dB = 20·log10(1 + gain·1.3)`）：

| 模式 | 结构 |
|---|---|
| Natural | 6 kHz 高通 shelf，Q 0.7，增益 ×0.75——只做空气感，不动中频 |
| OZone+ | 3.2 kHz 峰值 bell，Q 1.1，增益 ×0.9；另加 10 kHz shelf ×0.45 |
| X-HiFi | 8 kHz shelf，Q 0.55，增益 ×1.0；另加 12 kHz bell，Q 0.9，×0.35 |

## 实测（48 kHz，仅开 Clarity，raw 增益 1.0）

```
            Natural   OZone+   X-HiFi
 3.2 kHz      +0.4     +6.5     +0.8 dB
 8   kHz      +4.2     +1.7     +4.8 dB
12   kHz      +5.2     +2.7     +8.2 dB
```

raw 增益 2.0 时：OZone+ 在 3.2 kHz 到 +10 dB，X-HiFi 在 12 kHz 到 +12.6 dB，Natural 12 kHz 约 +8 dB。

## 验收

```text
15/15 CTest 通过
```

`effects_test` 新增断言：Natural 不去动 3.2 kHz；OZone+ 比 Natural 在 3.2 kHz 高 3 dB 以上且高于 X-HiFi 3 dB 以上；X-HiFi 比 Natural 和 OZone+ 在 12 kHz 分别高 2 dB / 3 dB 以上；Natural 的 12 kHz 提升落在 3…7 dB（温和空气感）。

## 限制

- 仍然是行为近似：原版的 OZone+ 可能包含谐波激励，这里只用均衡实现，没有加失真。
- 增益为 0 时三种模式完全相同（没有可提升的量），这是预期行为。

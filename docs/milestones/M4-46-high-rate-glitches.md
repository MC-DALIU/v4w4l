# M4-46 — 高采样率（192/384 kHz）毛刺与失真修复

> 状态：`done`；日期：2026-12-29
> 关联：`src/core/Convolver.h`、`src/core/LookaheadLimiter.h`、`src/daemon/main.cpp`、`tests/`

## 现象

用户状态为 384000 Hz、EQ + Pure Bass + 卷积（IR `TRacks Deluxe Bass Comp 2.irs`），安全限幅关闭。
192 kHz 起音频有轻微毛刺，384 kHz 严重毛刺失真；M4-45 只修复了 IR 重采样增益，问题仍在。

## 根因

1. **卷积器固定 512 帧分区**：IR 按目标采样率重采样后长度随采样率线性增长，384 kHz 时分区数
   约 8 倍；每音频秒的复数乘法和 H/hist 内存流量按约 64 倍增长（离线实测 0.35 CPU 秒/音频秒，
   单次回调尖峰接近 0.67 ms 的 quantum 预算）。同时 `process()` 内使用 `std::deque`、
   `vector::insert/erase` 并在首次调用时 `resize` scratch，违反实时线程禁止分配的要求。
   另外当回调长度不是 512 的约数时，输入/输出 FIFO 会周期性欠载补零（实测 300 帧回调出现
   88 样本丢样）。
2. **安全限幅器的 O(lookahead) 调度**：每个超过 ceiling 的样本都会把未来 `delay_ + 1` 个
   schedule 槽重写一遍；384 kHz 下 `delay_ = 1536`，连续过载离线实测 0.43 CPU 秒/音频秒，
   192 kHz 约 0.12。默认限幅开启或用户关闭但峰值超过 0 dB 时都会触发。
3. **PipeWire quantum 未随采样率缩放**：配置 quantum 256 在 384 kHz 只有 0.67 ms（48 kHz 为
   5.33 ms），回调间隔远小于调度与 DSP 工作量，容易 xrun。

## 修复

- `MonoConvolver` 改为固定存储的流式实现（块内累积 + 大小 2B 的输出环），`process()` 不再分配，
  任意回调长度输出一致；延迟为 `B-1` 个样本。
- `StereoConvolver::load_wav()` 按目标采样率选择分区大小（48k→512、96k→1024、192k→2048、
  384k→4096），保持约 10.7 ms 的卷积延迟和恒定每音频秒计算量；scratch 在加载时一次性分配，
  回调按 1024 帧分块处理任意长度。
- `LookaheadLimiter` 用单调队列维护 lookahead 窗口内的最小所需增益，并对该目标做长度为
  `ramp_`（4 ms 前瞻减去 16 样本检测余量）的滑动平均作为线性 attack，再接 100 ms 指数 release；
  保持原来的 ceiling、立体声联动、延迟、开关渐变与低于 ceiling 时 bit-exact 直通。
- `v4wd` 新增 `effective_quantum(configured, rate)`：按 `ceil(rate / 48000)` 放大请求的
  quantum（256→48000:256、96k:512、192k:1024、384k:2048），上限 2048（PipeWire 默认
  `clock.max-quantum`），并同时用于 `node.latency` 与 `node.force-quantum`。

## 验证（离线，无需真实声卡）

- 用户同款链路（EQ + Pure Bass + 真实 44.1 kHz IR）离线渲染 384 kHz：CPU 从 0.353 降到
  0.097 CPU 秒/音频秒；1 kHz THD 0.0000%，峰值与 48 kHz 一致。
- 卷积器块长 128/256/300/384/512/1000/1024 输出一致，300 帧回调不再出现丢样；48/192/384 kHz
  的 `latency_frames()/rate` 均约 10.66 ms。
- 限幅器 384 kHz 连续过载：CPU 从 0.427 降到 0.027 CPU 秒/音频秒；192/384 kHz 过载峰值
  0.878 ≤ ceiling 0.8913，THD 0.0000%（硬削波约 23.5%）。
- `ctest` 15/15 通过；新增 `conv_test` 的流式/块长/延迟回归、`limiter_test` 的高采样率
  上限/THD/CPU 记录、`daemon_protocol_test` 的 `effective_quantum` 回归。

## 限制

- 未做真实声卡 ABX；需用户安装新包后在 192/384 kHz 实机复核。
- 高采样率下卷积器固定约 10.7 ms 分区延迟（与 48 kHz 原行为一致），并非零延迟。

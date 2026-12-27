# M4-41 — 固化内部调音默认值（2026-12-27 用户调校集）

> 状态：`done`；日期：2026-12-27
> 关联：`src/core/DebugParams.h`、`src/core/EqResponse.h`、`src/gui/EqEditor.{h,cpp}`、
> `src/gui/MainWindow.cpp`、`tests/control_policy_test.cpp` 等

## 背景

用户通过调试控制台反复试听后，给出一套新的 70 项内部参数 JSON，要求把它固化进代码，
成为新的默认调音（不再依赖 `state.json` 里的自定义值）。

## 实现

- 把 `DebugParams.h` 中 `V4W_DEBUG_PARAM_LIST` 的默认值（第 7 列）全部替换为用户提供
  的 70 项值。相对旧默认实际变化 17 项：`eq_q 6.0`；低音 `bass_f0_base 170`、
  `bass_f0_exp 1.3`、`bass_shelf_gain_db 0.2`、`bass_pure_gain_mul 2.7`、
  `bass_q_natural 1.45`、`bass_pure_freq_mul 0.4`、`bass_pure_lp_hz 170`、
  `bass_pure_hf_hz 750`、`bass_pure_hf_gain_db -12`、`bass_pure_harmonics 0.34`、
  `bass_pure_drive 0.5`；清晰度 `clarity_gain_scale 1.95`、`clarity_xh_q 1.8`、
  `clarity_xh_gain_mul 1.4`；Tube `tube_bias 0.25`、`tube_trim 0.53`。
  `bass_f0_base` 的 JSON 值是滑块的浮点误差 170.000015，固化为干净的 170.0。
- `eq::kDefaultQ` 由 4.0 改为 6.0，与 `DebugTuning::eq_q` 保持一致；`EqEditor` 新增
  `setResponseQ()`，绘制响应时使用当前 `eq_q`，`MainWindow::applyState` 从 `debug.eq_q`
  同步——否则 EQ 曲线预览会继续按旧 Q4 画，和实际听感不符。
- 测试调整：旧的“Q4/9.7 dB bass/中性 Tube”回归断言改为显式设置参考调试值（继续验证
  算法本身），或在 `control_policy_test` 中新增“固化默认值与 2026-12-27 调校集一致”的
  断言；daemon 默认 `eq_q` 断言改为 6.0。
- 版本升到 `1.0.0-rc11`，同步 metainfo、PKGBUILD、.SRCINFO、README 文件名和 flatpak 清单。

## 验证

- 15/15 CTest 通过（包括 `ui_dsp_regression` 的 EQ 响应与 DSP 一致性、`effects` 的
  Clarity/Bass/Tube、`limiter` 的限幅与参考校准、`daemon_protocol` 的 debug 协议）。
- 已安装环境：升级到 rc11 后若 `state.json` 仍带旧的 `debug` 对象，它仍会覆盖新默认；
  在调试控制台点「全部恢复默认」即可写入新的默认值（或清掉 `state.json` 里的 `debug`）。

# M4-38 — 调试控制台（内部 DSP 参数）

> 状态：`done`
> 日期：2026-12-25
> 关联：`src/core/DebugParams.h`、`src/core/DspChain.h`、`src/core/LookaheadLimiter.h`、
> `src/daemon/main.cpp`、`src/daemon/ControlPolicy.h`、`src/gui/DebugDialog.{h,cpp}`、
> `src/gui/MainWindow.{h,cpp}`、`src/gui/SingleInstance.{h,cpp}`、`src/gui/main.cpp`

## 背景

用户希望能查看并调整效果算法里面的“更深层”参数（滤波器内部频点/Q/倍率、混响与 VHE 的内部结构、
限幅器释放与插值余量等），便于实验与排障，而不是只调界面上那些对外参数。
入口要求：启动时加 `--debug`，或在「关于」页点击版本号 7 次。

## 实现

- **共享参数表** `src/core/DebugParams.h`：用 X-macro 定义 70 个 `DebugTuning` 字段
  （分组 / 键名 / 中文标签 / min / max / step / 默认值 / 说明 / 成员指针）。
  GUI 控件、daemon 校验、JSON 序列化全部由同一张表驱动，默认值即原有调校值。
- **DSP 参数化**：`Params` 新增 `DebugTuning debug`；`Reverb`、`Spatial`、`VHE`、`Bass`、
  `Clarity` 三种模式、`Comp` 软拐点、`SmartVolume` 平滑系数、`Cure+` 三档系数、
  `Tube` 的偏置/驱动/修整/DC 阻断/低通、`EQ` 的 Q 值、`LookaheadLimiter` 的释放时间
  与插值安全余量（`configure()`，避免每样本重算 exp）都改为读取该结构。
- **协议/daemon**：`get` 返回 `debug` 对象；`set` 接受 `{"debug": {...}}` 局部合并。
  `ControlPolicy::validate_patch` 校验键名、有限数与区间；`state.json` 持久化 `debug`；
  `effects_document`、`load_json` 会删除/忽略 `debug`（预设不能携带调试参数）；
  `reset` 保留 `debug`。写者仍在 `parameter_epoch` 奇偶事务内，RT 线程在
  `capture_params()` 的同一 epoch 守卫下复制，不增加锁。
- **GUI** `DebugDialog`：按分组标签页生成 QDoubleSpinBox（对象名 `debug_<key>`），
  修改即 `patch("debug", 当前完整对象)`；每组/全部可恢复默认；另有 JSON 标签页可
  直接编辑并 `set` 局部补丁，状态栏显示后端接受/拒绝原因。daemon 状态到达时同步刷新
  控件（编辑中的值在 1 Hz 全量状态里被 `debug` 值覆盖，遵循现有全局参数行为）。
- **入口**：
  - `v4w-gui --debug`：启动即打开调试控制台；单实例转发时也在已有实例中打开
    （`SingleInstance` 新增 `debug` 命令与 `onDebugRequested`）。
  - 「关于」页版本号标签安装事件过滤器：2 秒内连续左键 7 次调用 `openDebugConsole()`。
- 调试参数属于**应用级状态**（同 quantum、输出安全限幅）：写入 `state.json`，
  不进入 `.json` 音效预设或 `.vpf`，音效重置不清除。

## 验证

- `tests/control_policy_test.cpp`：合法 debug 补丁接受；未知键/越界/非数值/非对象拒绝；
  音效预设携带 debug 被拒；state 文档携带 debug 接受；`effects_document` 移除 debug。
- `tests/daemon_protocol_test.cpp`：`get` 默认 `eq_q=4.0`；`set` 后 `get`/内部字段/RT
  `capture_params` 均反映新值；非法补丁不改变状态；携带 debug 的预设加载不改变当前
  debug 值；`reset` 保留；`state.json` 写入并包含 debug。
- `tests/gui_ui_test.cpp::debugConsoleUnlocksBySevenClicksAndShowsState`：6 次点击不开，
  第 7 次打开对话框；控件数量等于参数表长度；`previewState` 更新控件；`openDebugConsole()`
  可直接打开（`--debug` 路径）。
- `singleInstanceHandoff` 覆盖带 debug 标志的二次启动转发。
- 15/15 CTest 通过，所有既有 DSP 默认值回归测试不变。

## 限制

- 采样率 / 缓冲区长度切换（混响 comb 长度、VHE 延迟、限幅器前瞻）仍是构造期常量，
  不在本调试面板范围内；需要重启后端并改代码。
- 调试面板修改的是本机全局内部参数，不同用户/预设之间共享同一组值。

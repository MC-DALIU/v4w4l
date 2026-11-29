# M2-02 — C++ `.vpf` 导入

> 状态：`done`（只导入 M2 已实现的字段）
> 日期：2026-11-15
> 关联：`src/core/VpfPreset.h` · [M0-01 `.vpf` 容器](M0-01-vpf-container.md)

## 目标

让 `v4wd` 自己能读 V4W 的 `.vpf`，而不是只依赖 Python 工具；
第一版至少导入 pre/post、EQ 开关和 18 段 EQ 增益。

## 完成内容

- `src/core/VpfPreset.h`：
  - 校验 `ViPER4WindowsX` 头；
  - 按 payload 大小识别 music(740)/movie(744)/freestyle(796)；
  - 读取 pre/post、EQ enable、18 段线性增益、comp enable；
  - 未知字段保持默认。
- daemon 控制 socket 新增：

```json
{"cmd":"load_preset","path":"/path/to/preset.vpf"}
```

- `get` 现在返回 `eq_enabled`、`eq_gains`、`comp_enabled`、`sv_enabled`。
- 测试：`tests/vpf_test.cpp` 能打印解析结果。

## 证据 / 验收

加载生成的 `03_eq_low.vpf`：

```json
{"eq":true,"mode":"freestyle","ok":true}
{"comp_enabled":false,"eq_enabled":true,
 "eq_gains":[2,2,2,2,2,2,1,1,1,1,1,1,1,1,1,1,1,1],
 "ok":true,"post":1.0,"pre":1.0}
```

与生成文件一致；`quit` 后默认 sink 恢复。

## 产物

| 产物 | 路径 |
|---|---|
| `.vpf` 读取 | `src/core/VpfPreset.h` |
| 测试 | `tests/vpf_test.cpp` |
| socket 命令 | `src/daemon/main.cpp` |

## 限制 / 风险

- 只导入了 M2 已有字段；Bass/Clarity/Convolver/Reverb/3D/VHE 还没接。
- comp enable 读了，但 raw 参数没有映射到 daemon 的压缩器；当前不启用。
- IR 路径、模式切换、Cure/Tube、Smart Volume 参数未导入。
- GUI 还没有“打开预设”按钮。

## 下一步

- 导入 comp/SV/Bass/Clarity 字段；
- GUI 加预设选择；
- 处理 `.vpf` 与当前模式的匹配（Music/Movie/Freestyle）。

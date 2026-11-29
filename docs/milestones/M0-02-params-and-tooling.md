# M0-02 — 参数 schema、默认值与 IL 工具

> 状态：`done`
> 日期：2026-11-15
> 关联：[V4W 规格 §3](../V4W-SPEC.md) · `schema/vpf_schema.json` · `schema/defaults.json`

## 目标

把 V4W 的参数模型变成可执行的 schema，并把“新建/重置”时的默认值固定下来，
供 C++ `libv4w`、GUI 和预设导入共用。

## 完成内容

- 从 .NET 元数据生成 `schema/vpf_schema.json`：
  - base system：20 字段，368B；含 9×`float[9]` 扬声器角度；
  - music：39 字段，740B；
  - movie：40 字段，744B；
  - freestyle：53 字段，796B。
- 从 `Parameters.LoadDefaultParameter` IL 提取 `schema/defaults.json`：
  - 数组按 schema 长度补零；
  - 空 IR 路径为 `""`；
  - EQ 默认全 0dB。
- 写 `tools/ildump.py`：解析 .NET token（方法/字段/类型/用户字符串），
  输出带名称的 IL，方便后续继续逆向。
- 写 `tools/gen_vpf_schema.py`、`tools/gen_defaults.py`，可重复生成 schema/defaults。
- 提取部分 UI 转换公式（归一化滑块位置 p）：

| 参数 | raw 公式 | 备注 |
|---|---|---|
| preVolume | `p` | 线性增益，显示 `20log10(p)` |
| postVolume | `6p` | 线性增益 |
| bassGain | `7p` | 显示 `20log10(raw+1)` |
| clarity | `2p` | 显示 `20log10(raw+1)` |
| 3D stereo/image | `1+2p` | 1..3 |
| Smart Volume CS | `0.5+4.5p` | 0.5..5 |
| SV max gain | `1+9p` | 1..10 |
| SV target | `0.2+0.8p` | 0.2..1.0 |
| Bass speaker size | `40+(1-p)×85` | 整数 40..125 |

## 证据 / 验收

```bash
research/pyvenv/bin/python tools/gen_vpf_schema.py
research/pyvenv/bin/python tools/gen_defaults.py
```

输出：

```
wrote schema/vpf_schema.json (132 fields)
wrote schema/defaults.json
base 20 fields
music 39 fields
movie 40 fields
freestyle 53 fields
```

默认值示例（Music）：`preVolume=1.0, convolver=off, IR="", IRGain=1.0,
bassSpkSize=60, EQ=全 0dB, compressor=off, postVolume=1.0`。

## 产物

| 产物 | 路径 | 说明 |
|---|---|---|
| 字段 schema | `schema/vpf_schema.json` | 偏移/类型/大小 |
| 默认值 | `schema/defaults.json` | 四种结构 |
| IL 工具 | `tools/ildump.py` | token 解析 + IL 输出 |
| schema 生成 | `tools/gen_vpf_schema.py` | 可重复 |
| 默认值生成 | `tools/gen_defaults.py` | 可重复 |

## 限制 / 风险

- **EQ 18 段频点/Q/滤波器类型仍未确认**；DLL 扫描到一组 15 个半音阶频率
  （65.4..8372Hz），但不能确认就是 V4W EQ，需要用 Windows 扫频验证。
- 压缩器各滑块的 raw↔物理量映射还没完整提取。
- base 的 9×9 角度矩阵语义（每个数组代表哪些扬声器）还没完全确认。

## 下一步

- M0-05：反汇编/黑盒确认效果链顺序。
- M0-06：EQ 频点与完整 UI 映射。

# M4-07 — 完整状态、请求确认与预设作用域

> 状态：`done`（daemon 与隔离协议验收）
> 日期：2026-11-16
> 关联：src/daemon/main.cpp、src/daemon/ControlPolicy.h、tests/control_policy_test.cpp、tests/daemon_protocol_test.cpp

## 目标

修复“界面值、控制状态和音频使用参数不一致”的根因，保存失败不虚报成功，EQ-only操作不能误改全局效果。

## 完成内容

- get与snapshot统一字段，补全压缩器Attack/Release/Makeup、SV、阻尼/宽度、Cure等级、卷积gain/path。
- 所有控制命令多客户端串行，增量set先校验，事务奇偶epoch保护实时块快照；失败回滚，不发布部分修改。
- 请求id回显，accepted/control_revision/applied_revision区分控制接受与实时快照采用；未处理音频时has_processed=false。
- 固定大小原子统计提供最近块输入/输出峰值及处理块大小，移除实时fprintf。
- 保存用临时文件+fsync+rename，mutations回显persisted；自动保存失败仍保留已接受参数，但明确warning。
- 新全局音效JSON v2排除Quantum；旧v1缺字段/短EQ数组前缀/Quantum保留兼容；全局load_json拒EQ-only和state格式。
- 卷积参数正确填入实时Params，资源按unity加载、线性gain独立更新；JSON保存IR本机路径，加载失败恢复原状态/指针。
- 控制socket完整发送、64KiB帧限制、0600及退出线程join。

## 证据 / 验收

root在独立构建目录执行真实handler的socketpair集成，不连接现场PipeWire或生产socket：

- 完整get/set字段往返、request_id匹配通过。
- 错类型/短EQ数组/未知字段拒绝且无部分状态修改。
- EQ-only增益更新不改变其他参数。
- v2音效保存不包含Quantum；v1合并保留其他值并兼容Quantum。
- 错格式、保存目录缺失、IR缺失、带已加载IR的JSON资源失败回滚测试通过。
- 真正load_ir→capture_params→DspChain处理脉冲，0.1输入、0.25gain输出0.025；不是仅看get bool。
- 奇epoch读取拒绝替换已确认Params。
- 非法XDG_CONFIG_HOME时accepted:true、persisted:false并有warning。
- 坏启动状态启用卷积但无路径时回滚整个state。
- 策略测试验证raw非负有限/float上限，而不凭空截断合法原始高gain；引擎有效增益夹限不变。

最新隔离策略/协议2/2通过；核心+策略+协议3/3通过。GUI集成由后续里程碑记录。

## 产物

完整daemon协议、轻量校验策略、策略与真实handler回归、JSON格式文档。

## 限制 / 风险

- applied_revision不是扬声器出声证明，也不是Quantum已重启生效；active_quantum和配置quantum分别报告。
- sample_rate是固定48k引擎值，不是物理设备协商遥测。
- peak是最近块采样峰，暂停处理后会保留，不是true-peak或持续响度测量；路由bool也不是端到端测量。
- VPF导出仍只Freestyle兼容，IR路径、pan等不完整，不作全字段无损承诺，JSON为主格式。
- 卷积旧对象为保证实时指针寿命保留到退出，多次重载会增长内存；原有RT分配、块大小延迟、切换淡化另行处理。
- 自动state载入缺IR回滚全state并明确报错，不偷偷夹值或生成替代IR。

## 下一步

集成GUI请求队列、失败回滚、精确数值回填以及原版/用户EQ局部预设；整体构建/测试通过后保留现场参数切换新程序。

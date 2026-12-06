# 仿真公开接口 nameKey 化重构计划

创建时间：2026-12-06 20:20:37 +0800

分支：`feature/simulation-namekey-api`。该分支依赖尚未提交的 `feature/sensitivity-tornado` 工作，先完成同一垂直迁移，不在 master 上直接修改。

## 问题证据

QDS 运行副本会重新分配 EntityId。敏感度分析把源画布选中的 ID 直接传给运行 Plan，导致选择 Teacup Temperature 实际分析 Characteristic Time。现有 Controller 还负责按 Plan ID 收集 Literal、Range、变量元数据和 Causes，再把副本诊断 ID 映射回源 Document；这些公开 ID 通道使同类错绑持续存在。

设计与实现也不一致：Run 的公开数值查询已经使用 nameKey，但 Plan、Runner 输入和 Run 元数据仍公开 EntityId；文档称 ExpandedModel 为 Plan 私有执行表示，实际却通过公开头文件和 `Plan::model()` 暴露内部 ID。

## 目标模型

1. **公开语义引用统一为 nameKey**
   - `ModelIssue` 使用 `elementNameKey`，与函数/宏诊断的 `symbolName` 分离；全局诊断使用空 key。
   - 敏感度目标、结果身份、Literal 基准值和 Simulation Range 使用 nameKey。
   - Runner 的 `SimulationLiteralValues` 使用 nameKey；运行前一次定位内部变量，运行热路径继续使用 StateSlot。
   - Run 的变量元数据、Causes、历史序列和 Literal 快照使用 nameKey；不再保存公开 EntityId 身份或公开 ID 元数据通道。
2. **内部 ID 不再公开**
   - Plan 不公开 ExpandedModel、EntityId 输出顺序或 EntityId 引用查询；必要的编译验证接口使用 nameKey。
   - ExpandedModel/ExpandedVariable 的定义和 ID 接口移入 Core 内部头文件。Plan 以私有所有权持有，App 不可访问。
   - Compiler/Binder/Runner 内部可继续使用 EntityId 和 StateSlot；名称映射只发生在编译或 Run 建立边界，不引入第二套语义。
3. **删除旧通道**
   - 删除 `sourceCompilationIssues()` 的副本 ID 回映射。
   - 删除 App 对 Plan 内部 ID 的遍历及 `SimulationCauses` 的平行 App 实现；因果元数据由 Core 按名称提供。
   - 不保留 EntityId/nameKey 两套公开重载，不为旧接口增加兼容层。
4. **既有职责保持不变**
   - Document/Scene 编辑仍使用同一 Document 内的 EntityId；Cloud、Comment、Connector 不因此获得伪 nameKey。
   - 仍使用现有 QDS 内存副本编译，不实施 Document 深拷贝。
   - 不改变 AST 绑定、数值算法、敏感度指标、Euler/RK4、取消/reset、持久化格式或 UI 交互。

## 迁移步骤

1. 先更新 `call-resolution.md`、`simulation.md`、`formula-analysis.md`、`external-data.md` 和 `sensitivity.md` 的公开边界。
2. 迁移 ModelIssue 及 Analysis/Compiler/Runner/UI 的诊断生成、排序、显示和双击定位，删除副本 ID 映射。
3. 将 ExpandedModel 收入 Core 内部头文件，Plan 改为私有拥有；公开查询全部使用 nameKey。
4. 迁移 Literal、Range、RunVariableInfo、RunMetadata、Causes 和 Sensitivity 输入/输出，移除 App 的内部 ID 依赖。
5. 保留并修正 Teacup MDL→画布选择→Worker→表格的端到端回归，核对 Room Temperature 与 Characteristic Time 的实际参考值；移除临时诊断输出。
6. 更新全部 Core/IO/App/profile 调用方，覆盖空名称、缺失目标、重复目标、改名、重编译、历史 Run 独立性、运行错误定位、取消和销毁。
7. 前台 Release 运行既有核心仿真 profile 与敏感度 profile，检查名称边界没有进入执行热路径；再执行 Release 后 Debug 全量回归。

## 验收边界

- 公开 `simulation/Simulation.h`、`sensitivity/Sensitivity.h` 和 ModelIssue 不再提供 EntityId 模型引用；ExpandedModel 不从公开 Core 头文件泄漏。
- 搜索不到 App 对 Plan EntityId、ExpandedModel 或内部 StateSlot 的依赖，也不存在源/副本 ID 映射兼容层。
- Teacup 端到端结果与既有 Core 黄金参考一致；WFINV、随机共同种子、多目标共享 Run 和五种指标不回退。
- 普通 Run 的字面量修改仍复用 Plan，历史 Run 的序列、名称、Causes 和诊断保持不变；缺失 nameKey 明确失败或按既有空结果语义处理。
- 全部测试和 profile 通过并记录实际结果。未经用户明确批准不提交、合并或推送。

## 实施记录

- 通过 Teacup 端到端测试复现了源/副本 EntityId 错绑：选择 Teacup Temperature 时实际目标为 Characteristic Time。没有保留 ID 映射补丁，而是完成公开 nameKey 边界迁移。
- ExpandedModel、Binding、执行计划结构已移入 `src/core/src/` 内部头文件；SimulationPlan 私有持有 PlanData。App 不再访问 ExpandedModel、Plan ID 或内部 StateSlot。
- ModelIssue 改用 elementNameKey；内部执行错误由 SimulationIssue 在发布前一次转换。删除 `sourceCompilationIssues()` 和 App 的 SimulationCauses 平行实现。
- Runner Literal、Sensitivity Range/目标/结果、Run 变量与 Causes 元数据均改为 nameKey。公开 Run 查询直接使用 nameKey→StateSlot，不做 nameKey→EntityId 往返。
- Teacup 端到端测试已核对正确目标和 MAD 参考：Room Temperature=4.78845/4.78845，Characteristic Time=3.01923/2.85639；Core 的 WFINV、Teacup、解析动态和共同随机种子测试均通过。
- 名称边界审查发现指标循环逐样本重复调用 `run.series(nameKey)`，已改为每个方向一次取回序列。同负载两轮结果和原始耗时见 `docs/profile/sensitivity.md`；checksum 不变，Run 数不随目标数增长。
- Release 构建实际应用和全部测试目标，CTest 34/34 通过；全部 profile 目标也完成编译。Debug 同样 34/34 通过。
- SeriesTable 的原生模态菜单测试曾反复停在 `exec()`；最终生产菜单统一改为非模态 `popup()`，Qt 在关闭时释放菜单，真实 Windows 测试通过事件循环触发实际 Delete 并完整检查结果。Release/Debug 全量均通过。
- 基础 Euler/RK4 两轮没有一致回退，checksum 全部不变；详细结果见 profile 文档。
- 尚未提交、合并或推送，等待用户审核。

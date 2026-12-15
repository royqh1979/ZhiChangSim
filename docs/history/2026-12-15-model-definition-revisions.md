# Model Literal Values 与双 Revision 重构计划

创建时间：2026-12-15 17:32:45 +08:00

状态：阶段 1 已合并到 master（`8544e22` / `51b259d`）；阶段 2 Apply Model Parameters from Run 的实现、测试、profile 与 Release/Debug 全量回归已完成，等待用户审核。本文同时记录当前实现证据和待实施目标，不将目标语义误称为当前行为。

## 1. 问题证据与重构必要性

当前 `DocumentController` 同时持有 `simulationRevision` 和 `compilationRevision`：

- 所有 Scalar Literal 数值变化都被分类为 `ScalarLiteral`，推进 simulationRevision，但不推进 compilationRevision。
- 结构性变化同时推进二者。
- `SimulationController` 用 Run 保存的 simulationRevision 判断 Current/Outdated，同时用同一 revision 的变化触发 Live。
- Plan 缓存单独使用 compilationRevision。

因此 Model Parameter 数值变化会同时产生两个不应混淆的结果：Plan 正确复用，但旧 Run 被错误标记为 Outdated。`TestSimulationController::modelParameterPlanReuse()` 当前显式断言 `simulationRevision + 2` 和旧 Run Outdated，证明这是现有协议而非推测。

进一步设计审查确认：Literal 只是公式形态，不天然是外部输入。Model Parameter 是用户显式声明的可调输入；非参数 Literal 是模型固定定义。二者数值变化不能继续共用同一修订语义，Model Parameter 角色本身也是模型定义的一部分。

## 2. 目标模型

### 2.1 两类修订的唯一职责

DocumentController 保留两个具有不同失效边界的计数器，并使用明确名称：

#### `definitionRevision`（Model/Document）/ `modelDefinitionRevision`（其它对象）

保护历史 Run 与当前模型定义的对应关系。以下变化推进：

- 公式结构、名称、单位、元素类型、维度、Flow 端点；
- Lookup/Data/Macro/Assertion 定义；
- SimulationSettings；
- 非参数 Literal 数值；
- Model Parameter 角色；
- Document reset。

以下变化不推进：

- Model Parameter 数值；
- Parameter range；
- Interactive/Monte Carlo 配置；
- Interactive 当前值；
- 布局、Route、字体、View 选择等展示状态。

#### `planRevision`（Model/Document）/ `modelPlanRevision`（其它对象）

保护缓存 SimulationPlan 的内容有效性。以下变化推进：

- 公式结构、类型、维度、依赖关系；
- 进入 Plan 的名称、单位和其它元数据；
- SimulationSettings；
- Macro/Lookup/Data/Assertion 定义；
- Document reset。

以下变化不推进：

- Model Parameter 数值；
- 非参数 Literal 数值；
- Model Parameter 角色；
- Parameter range；
- Interactive 当前值和展示状态。

关键区分场景：

```text
修改非参数 Literal 数值
→ modelDefinitionRevision +1：模型固定定义改变，旧 Run Outdated
→ planRevision 不变：Literal 值槽仍兼容，缓存 Plan 可复用
```

Assertion Checking 等运行期编译选项继续作为独立缓存条件，切换不得使旧 Run 过期。未来外部文件内容身份由外部依赖指纹/显式重新加载表达，不用内存 revision 冒充跨会话身份。

### 2.2 统一命名与删除旧接口

- Model/Document 自身使用 `definitionRevision` 与 `planRevision`，不重复 model 前缀。
- DocumentController：`simulationRevision()` → `definitionRevision()`；`compilationRevision()` → `planRevision()`。
- SimulationPlan/PlanData 引用模型 Plan 修订时保存 `modelPlanRevision`；不再保存 compilationRevision。
- SimulationRun、SimulationRunData、SimulationRunRequest 引用模型定义修订时保存 `modelDefinitionRevision`，不使用含义宽泛的 modelRevision。
- 执行值表统一为 `SimulationLiteralValues`，包含三类 Literal 目标的完整执行值，不暗示全部是用户输入。
- Run 保存完整 Literal Values 用于结果解释和追溯；Model Parameters 是其中用户声明的可调输入，非参数 Literal 是模型固定定义。
- 不保留旧名称兼容别名，开发阶段完成 Core、App、I/O、测试和 profile 的垂直迁移。

### 2.3 通知与 Live

`ChangeNotification` 只增加两个具有独立职责的事件事实：

#### `modelDefinitionChanged`

实际推进 `modelDefinitionRevision` 时为 true。RunCatalog 只在该事实出现时更新 Current/Outdated，避免布局、Range 或普通参数输入通知造成重复扫描。Document reset 继续使用既有 documentReset。

#### `evaluationRequired`

当前模型结果需要重新求值时为 true：

- 任意三类 Literal 的实际数值变化均为 true，不区分是否为 Model Parameter；使用 `scalarLiteralTargetValue(ElementSnapshot)` 比较 before/after 数值，`1` → `1.0`、`-0` → `0` 为 false。
- 任意 planRevision 推进为 true，包括公式/结构/设置变化，使编译失败后的 Live 也能恢复。
- Model Parameter 角色单独变化为 false；虽然定义修订推进，但数值结果未变化，不启动冗余 Live Worker。
- Parameter range、无实际数值变化、布局变化和 Interactive 当前值编辑均为 false。
- 同一原子 ChangeSet 同时包含多类变化时只发出一次通知，Live 只发起一次 latest-wins 请求。

Live 只消费 `evaluationRequired`，删除 `m_liveInputRevision`，不保存上一 revision 或第三个输入 revision。它根据当前 planRevision 决定复用或重编 Plan，并从当前 Document 建立完整 Literal Values 快照。

角色与数值在同一原子编辑中变化时：

- 角色变化始终推进 modelDefinitionRevision；
- 实际数值变化始终产生 evaluationRequired；
- 两端均为 Model Parameter 且角色不变时，纯数值变化才不推进 modelDefinitionRevision；
- 任一端为非参数且数值变化时，按模型固定定义变化处理。

### 2.4 Run 与 Apply Model Parameters

- Run 是不同 Model Parameters 输入下仍然有效的历史实验；仅参数值不同不得标为 Outdated。
- Current 表示来源 Run 的模型定义与当前 Document 一致，不表示 Model Parameters 数值相同。现有差异 tooltip 继续负责展示数值差异。
- Model Parameter 角色变化使旧 Run Outdated，因此也禁止用旧 Run Apply，避免参数集合变化后的误用。
- 非参数 Literal 数值变化同样使旧 Run Outdated；Plan 是否复用不影响该状态。
- 外部文件载入仍为 External/Unknown，不凭内存 revision 伪造跨会话一致性。
- Apply Model Parameters from Run 只对 Loaded 且 Current 的单个 Run 可用；Outdated/Unknown 一律禁止，不做逐项兼容性推断。
- Apply 只写当前 Model Parameters 与来源记录匹配的 nameKey/inputKind 值，不应用非参数 Literal，不改变参数角色，不承诺复现来源 Run。
- Apply 后 modelDefinitionRevision 不变，来源和其它 Run 仍为 Current；evaluationRequired 驱动正常 Live 更新。
- 本功能不处理 External Shock Timeline、Interactive 当前值、Resume 或完整 Case 恢复。

## 3. 实施阶段与依赖

### 阶段 1：双 Revision 与通知语义

独立分支 `refactor/model-definition-revisions`，只实施上述 Document/Plan/Run/Live 语义迁移，不增加 Apply 按钮。

1. 更新当前设计和本计划，审核后建分支。
2. 用系统化测试先表达新不变量：参数变化不使 Run Outdated、非参数 Literal/角色/定义变化仍 Outdated、Live 输入/undo/redo/latest-wins 不变。
3. 用内部 `ModelChangeEffects{definitionChanged, planChanged, evaluationRequired}` 取代含混的 ScalarLiteral/Structural 分类：逐记录按 before/after 角色和实际 Literal 数值计算，再集中聚合双 revision、modelDefinitionChanged 与 evaluationRequired，避免 push/undo 路径重复推导。
4. 垂直迁移 DocumentController、Plan、SimulationRunRequest、SimulationController、RunFile、测试和 profile，删除旧命名和 Live 输入计数器。
5. 完成专项测试、固定 profile、Release 后 Debug 全量回归和自审，停止等待审核。

### 阶段 2：Apply Model Parameters from Run

只有阶段 1 经用户审核、提交并合并后，才从合并状态建立 `feature/apply-run-model-parameters`。

1. SimulationController 负责从 Current Loaded Run 建立 nameKey→inputKind 索引并匹配当前 Model Parameters，避免逐参数扫描 Run；DocumentController 接收验证后的 EntityId/value 列表，预先校验全部目标并用一个批量 ChangeSet 执行一次原子命令和一次通知，不以逐项 undo 宏产生 N 次 Live 请求。
2. SimulationResultsWidget 的 Run 列表提供 Apply Model Parameters from Run 右键动作，以右键行作为目标，按 Loaded、Current 和编辑/Worker 状态启用；RunManagerDialog 不增加平行入口，也不新增 Source Run Combo。
3. 全部值相同则不创建 undo 命令；应用后报告实际修改数量，不自动 Run。
4. 完整覆盖三类 Model Parameters、无匹配、角色/范围不变、原子 undo/redo、Run 不变和 Live 通知。
5. 完成 profile、Release 后 Debug 全量回归和自审，再次停止等待审核。

## 4. 测试边界

阶段 1 至少覆盖：

- Literal Variable、Stock 初值、Constant Flow 的 Model Parameter 值变化及 undo/redo：双 revision 不变，evaluationRequired 正确；等价数值文本变化不重算。
- 非参数 Literal 值变化：modelDefinitionRevision 推进、planRevision 不变、旧 Run Outdated、Plan 复用且 Live 正常重算。
- Model Parameter 角色变化：modelDefinitionRevision 推进、planRevision 不变、旧 Run Outdated；仅角色变化不触发 Live。角色和数值同次变化按组合规则覆盖。
- Parameter range 修改：双 revision 不变且不触发 Live。
- 公式、名称、单位、类型、维度、Flow 端点、Lookup/Data/Macro/Assertion、SimulationSettings 和 reset 的双 revision 行为。
- 同一模型不同 Model Parameters 输入的多个 Run 均保持 Current；定义变化后旧 Run Outdated；undo/redo 不伪装跨版本一致。
- Plan 复用、定义变化重编译、Assertion Checking 开关独立失效。
- Live 普通修改、连续 latest-wins、undo/redo、非求值通知不重算、定义变化重算、取消后继续和 reset/销毁。
- Interactive 当前值与日志不修改 Document，也不产生通知。
- 现有无操作、设置/视图/布局/测试场景保留，按新语义调整错误夹具而非删除合法场景。

阶段 2 另覆盖 RunManager 的单选/多选、Loaded/Discovered、Current/Outdated/Unknown、锁定、三类参数、空差异、原子 undo/redo、来源 Run 不变、不自动运行及 Live 正常刷新。

## 5. Profile 与性能验收

阶段 1 使用现有 Release 前台 profile：

- `profile-simulation`：固定模型和步数复核普通积分/模型计算，不因通知分类变化产生回退。
- `profile-live-simulation`：记录编译次数、请求/结果数、热点计数和 checksum，证明 Model Parameter 变化仍复用 Plan，且角色-only 等无求值变化没有重复请求。
- `profile-editor` 的 Model Parameters 场景：记录值更新、Range/角色编辑和修订/通知计数；旧记录中的“所有 Literal 值推进 simulationRevision”只作为历史结果，不改写成新结论。

阶段 2 扩展 `profile-run-catalog`：固定参数规模和 Current Run，分别测量实际应用与全值相同 no-op，输出匹配数、写入数、undo 命令数、modelDefinitionRevision 增量和耗时，审查逐项重复 Document 查找、重复编译和多余通知。

所有 profile 前台运行；前台超时或异常轮次如实保留，不使用后台计时。两阶段均先 Release 后 Debug 构建 all-test-targets 并执行完整 CTest。

## 6. 非目标与停止规则

- 不实现完整模型兼容性分析、跨会话签名、单位推断或语义哈希。
- 不把 Apply 扩大为非参数 Literal Values，不自动恢复来源 Run。
- 不实现 Replay/Resume、External Shock Timeline、What-if Case、Scenario 编辑器或自动比较。
- 不修复与本重构无关的外部数据失效或其它既有问题。
- 不保留旧命名兼容层；开发阶段直接完成垂直迁移。
- 每阶段完成后停止，未经用户明确批准不提交、合并、推送或进入下一阶段。

## 7. 实施过程记录

- 阶段 1 分支：`refactor/model-definition-revisions`。
- 生产修改前已前台完成 `profile-simulation 1000`；普通 Euler/RK4、Model Parameter 完整/复用路径和 checksum 已保存。
- `profile-live-simulation 30 2000` 首次因既有夹具未声明 Model Parameter 而以错误码 4 退出，未产生有效基线。核对 createModel→setModelParameterValue 路径后，只补充显式角色声明；重跑通过并记录 started/published/rebuild、编译次数与 checksum。
- 基线与修改后复核记录位于 `docs/profile/model-definition-revisions.md`，不以耗时单独判断重构成功。

- 阶段 1 已完成 DocumentController、SimulationPlan、SimulationRun/RunFile、SimulationController 的垂直迁移：Model 使用 definitionRevision/planRevision，其它对象使用 modelDefinitionRevision/modelPlanRevision；执行值表统一为 SimulationLiteralValues，Run 查询改为 literalValue。
- 新增 `definitionAndRoleRevisionRules` 与 `definitionChangesControlLiveRefresh`，并保留 Plan 复用、latest-wins、undo/redo、角色-only 不触发 Live、非参数 Literal 使 Run 过期但复用 Plan 的正式断言；Release 专项均通过。
- 修改后同场景普通仿真与 Live profile 的 checksum 和调用计数全部一致；`profile-editor 100` 全场景通过，1000 次参数更新为 1000 次求值通知、0 次定义通知，双 revision 增量为 0。两轮存在整体环境速度差异，原始结果已保留，不归因为重构收益。

- 阶段 1 最终 Release 与 Debug 均构建 all-test-targets 并通过完整 CTest 58/58。旧 revision/InputValues 命名已从生产与测试源码清零；保留双 revision，分别负责 Run 定义一致性和 Plan 缓存。
- 自审补充了历史 profile 文档的新语义链接，未改写旧测量数据。当前停止等待用户审核，不进入 Apply Model Parameters from Run 的实现，不提交、合并或推送。

- 用户已审核阶段 1；功能提交 `8544e22`，合并提交 `51b259d`。合并后工作区干净，本地重构分支已使用 `git branch -d` 删除，未推送。阶段 2 从该合并状态继续。

- 阶段 2 已实现 Current Loaded Run 的 Model Parameters 应用：SimulationController 以 nameKey/inputKind 索引匹配当前参数；DocumentController 预校验、排除同值并只提交一个 ChangeSet，意外失败恢复快照。Apply 不改变非参数 Literal、角色、定义 revision 或来源 Run。
- 入口最终位于 Run results 的 Run 列表右键菜单，以右键行作为来源；RunManager 和 Source Run Combo 方案均未保留。菜单处理 Outdated/Unknown、未载入、Live/Interactive 和 busy 状态，结果状态行报告实际修改数或 no-op。
- 回归修复了两个夹具问题：Flow 显式命名为 flow；busy 使用同一短模型的 Monte Carlo 批次，而不是百万步来源 Run。成功、三门类和门禁测试均通过，中文 TS 为 844 finished、0 unfinished。
- `profile-run-catalog 200 1000` 新增 100 参数实际/no-op 场景并完整通过，原始分配、通知、命令、revision、编译和 checksum 已记录于 run-catalog.md。

- 阶段 2 最终 Release 与 Debug 均通过完整 CTest 58/58；期间一次既有 connectorAnnotationTools 菜单断言在完整 Release 中失败，但单独复测和随后的完整 Release 重跑均通过，未修改无关代码。新增 Live 场景 `applyRunParametersRefreshLive` 随后在 Release/Debug 分别通过，验证 Apply 后实际曲线恢复且 Plan 编译次数不变。
- 自审确认无 RunManager 平行入口、无诊断输出或测试产物残留。当前停止等待审核，不提交、合并、推送或继续其它功能。
- 后续讨论发现阶段 1 的 Lookup 覆盖存在遗漏：setLookup() 产生的定义变化未进入 modelChangeEffects()，因而实际不会推进双 revision。当前 Plan 内嵌并直接绑定 LookupDefinition，正确修复应同时使旧 Run Outdated、重编 Plan 并刷新 Live；独立/内联、undo/redo 和实际绑定更新均需纳入回归。该缺陷只记录为后续独立修复，不在 Apply 已完成实现上追加补丁。Run 级不可变 Lookup 值快照及免重编实验属于另一种所有权设计，详见 docs/design/lookup.md §4.1，当前不实施。
- 后续设计明确以 definitionRevision 同时作为 Run Current、Apply 和 Compare Parameters 的一致性门禁。Apply Model Parameters from Run 继续仅限 Current；现有 Runs Compare 将单独迁移为 Compare Parameters，只并列 Current Run 的三类 Model Parameters，不列非参数 Literal、不计算差值。Outdated 和 External/Unknown 只列名称与不可比较原因，提示使用“模型定义已变化”而非窄化为“结构变化”。该比较改造尚未实施。完整 Runs 差异分析是另一项后续功能：允许跨 definitionRevision 比较 Constant/Initial 等值，但要求同 planRevision，不做公式或结构 Diff；Lookup 差异比较依赖 Run 级 Lookup 值通道，当前 Run 尚需补存 modelPlanRevision，跨会话数字相等不冒充同 Plan。

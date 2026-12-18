# Simulation Assertions 总体设计

状态：被动断言 Core/UI 与 Flow 双向箭头联动已实现并完成测试与 profile，Flow 批次等待用户审核；Input Grid Check 暂停，必要性另行讨论。本文统一 Boundary Check、Conditional Assertion 和输入网格检查；实现按批准批次独立审核，不自动连续实施。

## 1. 定位与范围

Simulation Assertions 用于发现“公式合法、数值计算成功，但模型行为不符合声明”的问题。它属于运行期模型行为验证，不替代结构检查、单位检查、积分稳定性诊断或现实数据校准。

总功能分为：

```text
Simulation Assertions
├─ Boundary Check：元素值必须位于声明区间
├─ Conditional Assertion：precondition 成立时，一个或多个断言后件必须成立
└─ Input Grid Check：用 Constant 与 Stock 初值的确定性笛卡尔网格主动运行上述断言
```

Boundary Check 是无条件断言的专用编辑方式，不建立与 Conditional Assertion 平行的执行引擎。Input Grid Check 复用普通 Runner 和参数实验的矩阵/Case 隔离能力，不建立另一套仿真算法。

首版不实现 Vensim `:TEST INPUT:`、RC STEP/DECAY 等时变输入覆盖、grace period、`:CROSSING:`、`:AT LEAST ONCE:` 或 RC CHECK 函数族。输入检查只覆盖 Constant 和 Stock 初值的确定性组合；其它主动输入形式暂不扩展。

## 2. 运行开关与默认值

- Simulation 菜单和主 Simulation 工具栏共享一个 checkable **Assertion Checking** 动作，使用醒目的琥珀色 Bug + 对勾组合图标（`assertion-checking.svg`），默认关闭。它表示当前文档的运行时分析模式，不是模型配置项。Tooltip 为 `When enabled, stop simulation on assertion violations`。
- 开关由当前窗口的 SimulationController 保存，不进入 Document、QDS 或应用 QSettings；打开文档和 reset 后均为关闭。全局关闭时跳过全部运行期断言，保留所有定义和边界配置；开启时执行各自已启用的 Boundary Check 和 Conditional Assertion。
- 普通 Worker 运行中以及活动 Live/Interactive 会话中禁用切换，避免同一会话混用不同验证语义；用户停止后可切换。新 Run 使用启动时的状态。
- 默认 Boundary：
  - 新 Stock：启用，`minimum = 0`，`maximum = +∞`。
  - 新 Flow：启用，`minimum = 0`，`maximum = +∞`。
  - 非 Constant Variable：禁用，编辑时提供 `0…+∞` 作为初始建议，只有用户确认后才成为定义。
  - Constant：不提供 Boundary Check。
- 导入或打开没有 Boundary 字段的旧模型时，Stock/Flow 使用上述默认定义；运行开关默认关闭，因此已有模型的普通 Run 数值行为不变。
- 新 Conditional Assertion 默认启用。单项关闭只跳过该项，不删除其表达式或 Boundary 数值。

Boundary Check 和 Conditional Assertion 定义的变化推进 definitionRevision/planRevision，旧 Run Outdated，下一次执行实际重编 Plan；undo/redo 使用同一规则。工具栏 Assertion Checking 开关不修改 Document 或修订号，旧 Run 不变，但它与 modelPlanRevision 共同组成 SimulationPlanCacheKey，因此 ON/OFF 使用不同的 SimulationPlan 编译变体；当前只缓存一个变体，不建立独立 AssertionPlan。Run 不增加 assertions-enabled 元数据；成功结果的数值不因纯检查改变，失败结果已有 issues 足以表达断言违例。

## 3. Boundary Check

### 3.1 数据与校验

每个非 Constant 的 Stock、Flow、Variable 可拥有：

```text
BoundaryCheck
├─ enabled
├─ minimum：数值或 -∞
└─ maximum：数值或 +∞
```

- 实际值等于边界时通过；任一数组元素越界即违例。
- 配置不得包含 NaN；`minimum < maximum`。无穷只允许作为相应方向的无界值。
- Stock 必须满足 `maximum >= 0`；Flow 必须满足 `maximum > 0`。全负 Stock/Flow 不作为本功能的建模方式。
- `minimum` 可以为负，用来允许负存量或反向流；Variable 不附加 Stock/Flow 的 maximum 符号限制。
- Constant 特指数值 Literal Variable，不需要检查恒定结果。普通 Variable 的公式从非 Literal 变为数值 Literal 时移除 Boundary；反向变化时按非 Constant Variable 的默认规则重新建立。Stock 的数值初值不使其成为 Constant，Flow 的数值公式也仍是需要检查实际流量方向的 Flow。
- Boundary 与 Scalar Literal Variable 的 Simulation range 是不同语义：后者只决定 Slider 调参范围。两者因适用对象互斥而不会同时启用，也不得共用字段。

### 3.2 公式编辑器

ModelElementEditorDialog 的公式编辑区按 **Formula、Boundary Check、Simulation range** 排列：

- Boundary Check 页包含 Enabled、可选 Minimum 和可选 Maximum。
- Stock/Flow/非 Constant Variable 可编辑；Constant、Data、Lookup 不可编辑。
- Simulation range 继续只服务无维度 Scalar Literal Variable。
- 类型或公式变化导致一页失效时，不保留隐藏的第二份可写配置；undo/redo 完整恢复被移除的定义。
- Lock/运行中页面只读。所有控件提供静态 tooltip。

## 4. Conditional Assertion

### 4.1 定义与模型入口

Conditional Assertion 是 Document 级定义，不属于画布 ModelElement：

```text
ConditionalAssertion
├─ displayName / nameKey
├─ enabled
├─ precondition：Formula，可为空；空表示恒真
└─ consequences：一个或多个 Formula
```

- 语义为 `precondition → consequence_1 AND ... AND consequence_n`。
- precondition 为假时不求值 consequences；为空时每个检查点都求值 consequences。
- 多个 consequences 分别保存和报告，不把用户表达式拼成一个大 AND 字符串。
- 用户界面统一称 **Consequents / 断言后件**，表示前置条件为真时必须全部成立的表达式；不得再显示为“结果”“后果”或“结果条件”。内部 Core 字段、QDS `<consequence>` 和 AI 协议 `consequences` 保持不变，不做持久化或协议迁移。
- 名称在 Conditional Assertion 集合内唯一；它不是模型公式中的可调用名称或变量，不进入普通公式依赖图、Causes/Uses 或 Connector 一致性检查。
- Model 面板在 Macros 后增加 **Assertions** 分类。与 Macro 一样，该类定义不入 View，不创建画布占位元素，也不需要 Layer/Route。
- Assertions 分类空白和分组右键提供 New Assertion；条目提供 Edit/Delete。双击只打开断言编辑器，不执行 Add to Current View。
- 编辑器包含 Name、Enabled、Precondition 和可增删的 Consequents/断言后件列表；OK 原子提交，Cancel 不修改 Document，支持 undo/redo。名称、启用、前置条件、列表、编辑框及增删按钮均有已翻译的静态提示。
- 普通元素改名通过共享 FormulaReferenceRename 同步更新断言公式。删除被引用元素后，活动断言在 Check Model/编译时明确报错，不猜测替代变量。

### 4.2 逻辑值与数组

- 复用当前公式规则：数值 0 为 false，非 0 为 true；比较和逻辑运算继续产生 0/1。
- precondition/consequence 不得返回 NA 或非有限数。此类求值问题属于 assertion evaluation error，Run 失败，但不能伪装成普通“条件为假”或“断言违例”。
- Boundary 原生支持标量和数组。
- Conditional Assertion 首版要求 precondition 和 consequences 都返回标量；数组条件、逐元素蕴含和跨维广播留待独立设计，不能把数组首元素当作整个断言结果。

### 4.3 纯检查限制

断言表达式只能读取当前模型值并执行无副作用计算，不得改变被检查的仿真：

- 禁止 RANDOM、INITIAL/PREVIOUS、DELAY/SMOOTH、SAMPLE IF TRUE、INTEG、QUEUE、FIND ZERO 以及其它随机或有状态函数。
- 禁止通过宏间接调用上述函数；纯公式宏可以按现有静态展开机制使用。
- 断言不向模型写值，不参与拓扑排序，不增加模型输出，也不消耗随机流。
- 非法函数在启用断言的编译期报告；全局关闭时不因断言内容阻止普通 Run。Check Model 仍显示定义问题，禁用单项的问题以非阻断诊断呈现。

## 5. 检查时点与中止语义

### 5.1 检查点

检查依附共享 `SimulationExecution` 的当前点求值，不依附 SAVEPER：

1. 初始化和初始时刻全部 Stock/Variable/Flow 求值完成后，检查初始点。
2. 每个完整实际 DT 提交、推进到下一时刻且该点全部变量求值完成后，检查一次。
3. 最后一个短 DT 和零时长 Run 同样适用。
4. SAVEPER 大于 DT 时，未保存到历史的中间积分点仍检查。
5. Euler 每个完整步一次；RK4 不检查 k1–k4 中间阶段，只在完整步提交后的当前点检查。

检查位于当前点公式完成之后、速率计算和历史采样之前。此时 Stock、Variable、Flow 是同一时刻的一致值，不需要为断言再运行一次模型公式。

### 5.2 违例

- 全局开启且活动断言为 0 时，只有空计划分支，不执行公式或逐元素遍历。
- 任一活动断言违例都会使当前 Run 以 Failed 结束，不提供仅警告模式。
- 在第一个违例时点继续检查该时点的其余活动断言，一次报告所有同点违例；不得继续推进下一 DT。
- 违例点不写入正常历史采样。Run 保留此前已验证的采样前缀，`endTime` 是实际违例时间；诊断保存实际越界值/边界或失败的条件表达式，因此未采样也能定位问题。
- 初始点违例时结果没有样本；这是合法失败结果，不伪造初始曲线。
- assertion evaluation error 与 assertion violation 使用不同错误码，二者都属于 Failed，但前者表示检查定义本身无法求值。
- 已有历史 Run、同名 Run 和其它成功 Case 不因新失败被删除或改写。

### 5.3 各执行入口

- 普通 Run：结束当前 Worker 并显示失败诊断。
- Monte Carlo/参数实验/Input Grid：当前 Case 失败，记录输入和诊断，按既有 Case 隔离规则继续其它 Case；不是中止整个批次。
- Live：只中止当前在途重算，保留最后有效结果和 Live 会话，允许用户继续调整输入触发新重算；失败结果不替换有效曲线。
- Interactive：当前 Forward 失败，不自动保存 Snapshot。用户可以 Backward 到先前的已验证分支或停止会话；恢复重放必须经过同一断言路径，被截断分支的违例不得混入新分支结果。
- Checkpoint 只复用当前点检查，不增加断言跨步状态。纯检查限制保证重放不额外消耗随机数或推进状态函数。

## 6. 诊断与结果呈现

复用现有 Model validation/Model Check Dock 作为最新失败断言的展示入口，不新建常驻 Assertions Dock：

```text
Inventory: Assertion failed at time 12.5 (step 50): value -2 is below minimum 0
Service stock floor: Assertion failed at time 12.5 (step 50): Inventory >= 40
```

- 核心消息正文统一为 `Assertion failed at time ... (step ...): <原因>`，不重复所有者的显示名称；MainWindow 继续用 `symbolName` 或元素显示名添加 `<名称>: ` 前缀，RunFile 与 AI 保留结构化名称字段。
- Conditional Assertion 的原因直接显示用户保存的失败表达式，不显示 `consequence 1` 等内部序号，也不重复断言名称。Boundary Check 的原因显示当前值、below/above 及对应上下限。
- 中文共享同一结构，例如 `Service stock floor: 断言在时间 12.5（步 50）失败：Inventory >= 40`；边界原因翻译当前值、低于/高于和上下限，公式原文不改写。
- 断言编辑器提示、编译诊断和上述运行期诊断全部接入 Qt 翻译；内部错误码、结构化字段和公式文本不翻译。

- 断言失败时自动显示并 raise 面板；成功运行不弹出面板。
- Boundary 条目双击定位当前模型元素；Conditional Assertion 条目双击打开对应断言编辑器。历史模型已删除目标时只显示历史名称，不创建替代对象。
- 面板条目明确带 Run、time 和 step，不与无时间上下文的静态 ModelIssue 文本混淆。
- Model/Units Check 可以替换面板当前内容；新 Run 只在面板仍展示上一代运行断言时清理该旧内容，不无故清除用户刚执行的静态检查结果。
- Run 继续不可变地保存自身 issues，供 Run results Diagnostics 和 `.qdsrun` 往返使用。面板只是投影，不是诊断的唯一存储。
- 同点多个违例有确定顺序：先按 Plan 输出顺序报告 Boundary，再按 Document 中的 Conditional Assertion 顺序及 consequence 下标报告。

## 7. 编译与高效执行

### 7.1 唯一执行计划

全局启用时，SimulationPlan 增加不可变 AssertionPlan：

```text
AssertionPlan
├─ boundaries：StateSlot + enabled/min/max + 源身份
└─ conditionals：绑定 precondition AST + 有序 consequence AST + 源身份
```

- Boundary 在编译期绑定 StateSlot 和 ArrayLayout；运行期只读取已经求值的 Value 并直接比较，不解析文本、不查名称、不创建公式 AST。
- Conditional Assertion 在编译期完成宏展开、名称绑定和纯检查校验，复用 BoundReferenceNode/StateSlot；运行期不按名称搜索 Document。
- 断言公式不生成 ExpandedVariable、StateSlot 输出或模型求值任务。它们只在全部模型输出已就绪后读取现有 Arena。
- AssertionPlan 与 SimulationPlan 同寿命；Run 不持有 Plan/Document 指针。Worker 仍只读取共享 const Request。
- 全局关闭时不生成运行期检查任务。开启但无活动断言时只保留空容器，并在当前点走一次空计划分支。

### 7.2 求值规则

- 每个检查点先直接检查全部活动 Boundary，再检查 Conditional Assertion。
- 每条 Conditional Assertion 只求值一次 precondition；为假立即跳过其全部 consequences。
- precondition 为真后逐个求值 consequences，记录本点全部失败项。
- 公式求值复用当前 Execution 的 EvaluationContext/ExecutionStack，不创建第二套运行环境；断言之间不得共享可变缓存。
- Execution 的历史输出策略区分普通记录与 Input Grid 的 check-only。check-only 在初始化时不建立变量历史，在当前点跳过整个采样分支；它只作为 Input Grid 执行器的内部选项，不扩张普通 Runner 的公开单步/多步或通用会话接口。
- Boundary 标量路径不做堆分配；数组只遍历已有 values，不复制 ArrayValue。
- 断言失败不需要反向扫描历史，也不为警告聚合维护计数容器。

## 8. Input Grid Check

### 8.1 输入范围

Input Grid Check 是显式启动的确定性场景检查，使用 Cartesian 网格。每个轴可来自：

- 无维度 Scalar Literal Constant：覆盖本次 Case 的 Literal 输入。
- 无维度 Stock 的初始值：用数值覆盖本次 Case 的 Stock initialEquation。

Stock 初值即使原公式是复杂表达式，也允许被显式场景值覆盖；未选中的 Stock 仍按原 initialEquation 求值。覆盖只跳过该 Stock 的初值公式，不覆盖其它 Stock、Constant 或初始化依赖。

普通 Variable/Flow 在当前模型中没有独立于公式的初始状态，不能作为“初始值”轴。显式 INTEG 的内部状态、数组 Constant/Stock、Data、Lookup 和时变输入也不在首版网格中。

### 8.2 矩阵与执行

- 复用参数实验的 Range/List、值去重、端点、溢出和取消规则；首版只做 Cartesian，不增加 Independent/MC/LHS 选择。
- 每个 Case 保存完整 `SimulationInputValues`，Stock 初值由 Plan 中的 `ScalarLiteralTargetKind` 区分目标；未作为轴的输入保持当前模型值。
- 两类输入共用统一值表和类型元数据，不能把 Stock 初值当作 Literal Variable 公式处理。
- Runner 在初始化前应用 Stock 初值覆盖；同一 Plan 可被全部 Case 共享。覆盖表是每次 Run 的不可变输入，不写回 Document。
- 默认所有输入固定，因此只有一个 Case。首轴最慢、末轴最快；执行前显示总 Case 数。
- 全部 Case 使用同一 run seed，Case 间不共享 Arena、状态函数、历史或断言诊断。
- Input Grid 使用 **check-only 执行**：从 Run 建立时关闭全部历史采样，不分配或写入 times、标量 histories、array histories，也不记录初始点、SAVEPER 点或最终点。SAVEPER 不参与检查执行；每个实际 DT 的当前点求值和断言次数保持不变。
- check-only 只关闭输出历史，不改变积分、随机流、状态函数、Literal/Stock 初值输入或断言结果。Case 完成后只保留状态、输入、endTime 和 issues，不存在先保存完整曲线再释放的阶段。
- 全局 Assertions 开关必须开启才能执行 Input Grid Check；显式网格检查不绕过用户的全局关闭。
- 一个 Case 因断言或普通数值错误失败后继续下一 Case；用户取消才中止整个批次。

### 8.3 界面和结果

使用独立的模态 Input Grid Check 对话框，提供 Parameters/Results 两页：

- Parameters：可选输入轴、Range/List、网格预览和 Case 数。
- Results：每个 Case 一行，显示各输入值、Passed/Failed、首个违例时间、断言名称和摘要；选中行查看该点全部诊断。
- 完成后自动切换 Results。关闭有结果对话框时按现有分析对话框规则确认并释放结果。
- Case 不进入 namedRuns、lastRun、RunCatalog 或 `.qdsrun` 伴生目录，不为大批网格自动写盘。
- 首版只提供表格和诊断，不增加 Case 曲线、优化目标或最大/最小值搜索。
- QDS 保存断言定义，不保存网格运行结果；网格轴选择是否持久化留待参数扫描 UI 统一决定，本功能不另建一套持久化协议。

## 9. Flow 双向箭头联动

Flow 不新增与 Connector 类似的手工方向类型，Boundary minimum 是唯一方向语义来源：

- `minimum >= 0`：现有正向单箭头，只在 `to` 端绘制实心三角箭头。
- `minimum < 0`，包括 `-∞`：`from` 端增加由两条线段组成的开放箭头 `<`，不闭合、不填充；`to` 端仍为实心三角箭头 `▶`，即 `<────▶`。两条 Flow 管线的中心线相对主路径偏移 ±3；源端两臂与主路径成 30°，管线先按 `3 / tan(30°)` 找到与对应臂的理论交点，再向管线侧多裁 2 个场景单位，使两条管线分别止于两臂附近并保留小间隙，避免严格相交时线帽和抗锯齿穿模。源端不得复用目标实心箭头的 16 单位裁剪，目标端规则不变。
- maximum 已限定为 `> 0`，不存在全负区间和反向单箭头状态。

该外观由 Boundary 数值决定，与全局 Assertions 开关和本项 Boundary enabled 无关；关闭检查不能改变模型图。固定反向流通过 Flow 端点方向表达，不使用全负 Boundary。

`FlowEndpoints::from/to` 始终表示公式定义的正向来源和目标：正值从 `from` 流向 `to`，负值表示反向净流量。双向外观只增加反向能力，不把两个端点变为对称角色；两端标记不随当前流量正负交换，也不表示实际瞬时源汇。

箭头联动是独立实施批次，不与首个断言核心同时修改画布路径代码。

## 10. 持久化与互操作

- QDS 始终写出全部 Conditional Assertion；适用元素始终写出完整 Boundary enabled/min/max，包括默认值和正负无穷，旧文件缺失才使用默认值。工具栏运行开关不持久化。
- Boundary 和 Conditional Assertion 均支持 undo/redo、复制/导入校验和文档 reset；断言结果不进入 QDS。
- `.qdsrun` 继续保存失败诊断和已有输入元数据，不增加运行开关字段。Input Grid 的 Stock 初值覆盖只有在未来允许 Case Run 独立导出时才需要随该 Run 保存，本首版不生成命名 Run。
- MDL/XMILE 首版不导出 Simulation Assertions，也不把 Slider Simulation range 错当作 Boundary 导入。相关外部格式的 `:THE CONDITION:`/`:IMPLIES:` 兼容属于后续独立 I/O 功能，不与原生执行功能捆绑。

## 11. 测试与性能验收

### 11.1 Core 正确性

至少覆盖：

- 默认定义、Constant 排除、上下限包含、正负无穷、Stock/Flow maximum 规则及非法配置。
- 初始点、每个完整 DT、SAVEPER>DT、最后短步、零时长；Euler/RK4 检查次数均为 `初始点 + 实际完整步数`，不检查 RK 中间阶段。
- 第一个违例时点中止、同点全部诊断、违例点不采样、失败前缀和 endTime。
- 全局/单项关闭、空计划、旧 Run 不变和 Plan 复用边界。
- Conditional 的空 precondition、false 短路、多 consequences、非零 truth、NA/Inf 求值错误、随机/状态函数直接及经宏拒绝。
- 标量/数组 Boundary；数组 Conditional 首版明确拒绝。
- 普通 Run、Live、Interactive 恢复、Monte Carlo/实验 Case 隔离、取消和 Worker 销毁。
- 输入网格的矩阵顺序、Constant/Stock 初值覆盖、复杂初值公式跳过、未选输入不变、同 Plan、固定种子、Case 失败继续和 namedRuns 隔离。
- check-only 与普通记录模式在相同输入下具有相同实际步数、检查次数、违例时间、诊断和最终状态；check-only 的 times/histories 始终为空，并验证 SAVEPER 不影响检查。

### 11.2 UI 与持久化

- Simulation 菜单/工具栏 Assertion Checking 状态按钮、醒目图标、默认关闭、Worker/Live/Interactive 中禁用、reset 恢复关闭；切换不推进 Document 修订。
- Boundary 页与 Simulation range 的互斥可用性、类型切换清理和恢复。
- Model 面板 Assertions 分类、新建/编辑/删除、无双击入 View、公式改名同步和诊断定位。
- 失败时 Model Check 面板显示/raise，同点多条目和静态检查内容不被无关成功 Run 清除。
- QDS 全字段往返、旧文件默认值、`.qdsrun` 诊断往返；MDL/XMILE 不错误写入 Slider range。
- Flow 单/双向箭头由 minimum 驱动，单项开关和运行开关不改变外观；双向时验证 `from` 端开放 `<` 的两条描边线段、两条管线分别与两臂近接且不穿模，以及 `to` 端实心 `▶`，并验证正向端点语义不随数值符号交换。

### 11.3 Profile

建立独立 `profile-assertions`，固定模型、步数、数组规模和 checksum，至少分阶段记录：

- 全局关闭的普通 Run 基线。
- 开启但无活动断言。
- 仅 Boundary：标量/数组、全部通过。
- Conditional：precondition 全 false、全 true 且 consequences 通过、首次违例中止。
- Euler/RK4 同场景，验证实际检查调用次数而非只测墙钟时间。
- Input Grid 的矩阵生成、check-only Case Run 和结果表构建分别计时；与普通记录模式对照历史分配/写入耗时，但不把 inclusive 时间重复相加。

Profile 必须同时输出 Plan 编译次数、precondition/consequence 实际求值次数、Boundary 元素比较次数、Run/Case 数和 checksum，证明没有逐步解析、重复名称查找、ArrayValue 复制或额外模型公式求值。check-only 另输出实际步数、断言检查次数和历史采样次数，历史采样次数必须为 0；其正确性对照使用最终状态和诊断，不伪造曲线 checksum。只有发现明确热点才另立优化任务；不得为通过性能门槛改变检查时点或减少断言。

所有实现批次均前台运行 Release profile，再执行 Release 后 Debug 的 `all-test-targets` 与完整 CTest。

## 12. 实施批次与非目标

每批完成后停止等待审核：

1. **被动断言 Core**：Document 定义、QDS、AssertionPlan、Boundary/Conditional 标量执行、中止和 Run 诊断；同步测试与 profile。本批遇到活动数组 Boundary 时以 `unsupported-assertion-array` 明确拒绝，数组 Boundary 执行留待后续独立 Core 批次，不静默跳过。提供 `examples/assertion-checking.qds` 作为可直接打开和运行的真实示例，包含默认非负 Stock/Flow Boundary、一个空 precondition 的 Conditional Assertion 和一个带 precondition 的 Conditional Assertion；默认模型参数下全部通过，用户调整参数后可产生违例。正式 I/O 测试验证该示例可读取且定义完整，普通 Core 测试验证开启断言后的通过与违例场景，不使用一次性临时模型文件代替入库示例。
2. **被动断言 UI**：Simulation 状态按钮、Boundary 页、Model 面板 Assertions 分类、编辑器和 Model Check 展示。
3. **Input Grid Check**：Stock 初值 Run 输入、Cartesian 编排、模态表格结果和 Case 隔离；当前暂停，先重新讨论必要性。
4. **Flow 箭头联动**：由 Boundary minimum 驱动单/双向外观，不增加手工类型；已实现并完成测试与 profile，等待用户审核。

明确非目标：优化求解、分布计算、时变测试输入、动态跨越/至少一次检查、数组 Conditional Assertion、自动从现实数据生成断言，以及 MDL/XMILE Reality Check 兼容。主动反事实试验由独立的 [What-if / Scenario Analysis](scenario-analysis.md) 采用 Baseline Inputs、External Shock Timeline、结构化 Set/Hold/Release 和响应曲线实现，不在 Input Grid 中扩展时变事件。Stock 初值和 Literal Flow 的日常 Model Parameter Slider 也属于后续独立功能，其语义见 [Model Parameters](simulation-inputs.md)。后续需求必须另行评审，不在实施中顺带加入。

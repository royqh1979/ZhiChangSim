# 交互式仿真设计

状态：共享执行核心、有界 Checkpoint、配置和当前画布/工具栏 UI 均已实现；逐元素 Interactive 权限已删除，见 [编辑资格重构完成记录](../history/2026-12-14-interactive-editing-eligibility-done.md)。等价性测试与 profile 见 [仿真共享执行状态与日志恢复重构计划](../history/2026-12-13-simulation-execution-state.md)及 [交互式仿真画布 Profile](../profile/interactive-simulation-ui.md)。

## 1. 定位与既有功能边界

交互式仿真用于理解模型机理：用户逐段推进时间、回退到以前的状态、修改允许交互的 Stock/Variable/Flow 当前值，并观察模型随后如何演化。最终结果可与普通 Run 比较，用于分析手动修改前后的系统行为差异。

它与现有 **Live simulation（实时仿真）** 不同：

- Live 根据 Literal 输入自动重算完整 Run；交互式仿真由用户显式控制每个时间步。
- 交互式仿真启动后只初始化，不自动前进；Forward/Backward 均执行用户指定的步数。
- 本功能不使用 Worker/QThread，动作在 UI 线程同步执行。普通 Run、Sensitivity、Monte Carlo 与 Live 不得和交互会话并发。
- UI 不实现积分、回退或状态函数算法；Core 管理唯一权威执行状态。

## 2. 当前值编辑资格与输入

目标规则是所有无维度 Stock、Variable、Flow 在活动交互会话中都可编辑当前值，不需要逐元素预先授权。`SimulationPlan` 的输出类型是唯一静态资格依据，不再存在 ModelElement `interactive` 属性、QDS 字段、公式编辑器复选框或 Controller/Scene 的平行名称集合。数组、Data、Lookup 和其它对象不可编辑，不以数组首元素冒充标量。

Model Parameter 只决定普通画布/Live Slider 和参数分析资格，与当前值编辑无关。运行时的 **Manual Input（手动输入）** 只修改当前会话状态，不写 Document、公式或 QDS。这里的“本轮”固定指当前时刻 `t` 到 `t+DT` 的一个实际积分步，不是 `saveInterval`：

- **设值立即确定本轮当前值**：Stock 有 `S(t)=输入值`；Variable/Flow 在当前时刻也保持输入值。输入同时是下一次 Forward 从 `t` 推进到 `t+DT` 时的本轮输入状态，而不是仅修改显示文本。
- Stock 的输入直接替换当前 Stock 状态，之后从该值继续积分，不重跑 initialEquation。Forward 必须根据新的 Stock 重新计算当前时刻的下游 Flow、净速率和 K1，不能复用设值前的旧速率。
- Variable/Flow 在本轮当前点求值时跳过自身公式，以手动值作为固定输入；Forward 按正常依赖顺序重算其下游和 Stock 净速率。到达 `t+DT` 后清除本轮保持，Variable/Flow 恢复按普通公式求值，不是持续 Override，也不需要 Clear override。
- 同一实际步中，同一元素只保留一条 SetValue 记录；再次设值直接更新已有记录的 `newValue`，`previousValue` 保持该步首次设值前的值。更新后 `newValue == previousValue` 时删除该记录；首次设值没有实际变化时不新增记录。同一步不同元素的修改顺序不参与执行语义；一次 Forward 时，当前步所有手动元素共同作为固定输入。即使它们之间存在依赖，也不在本轮用公式相互覆盖。
- 标量 Literal Variable 同样只在本轮替换；下一时刻恢复本次 Run 的初始 Literal 值，不回写 Document，也不修改普通 Run 的 Literal 值表。
- 设值动作本身不强制立即重算其它下游，只更新该元素当前值以及已经存在的当前时刻采样点，不新增时间样本。下一次 Forward 重算本轮下游后，同步更新该当前时刻已存在采样点中的相关值，再执行积分。
- 到 stopTime 后不能 Forward，因此设值只改变当前状态与当前结果，不构造额外积分步。
- 手动输入只属于当前交互会话，不写入 Document、公式或 QDS。
- 数组、非 Stock/Variable/Flow、非有限值和不匹配类型拒绝编辑，不改变执行状态。合法标量不需要其它权限标记。

普通公式始终是唯一模型定义，手动输入只是本轮会话状态，不形成第二套模型或持续 Override 机制。日志重放必须在相同实际步应用相同输入，并复用上述“本轮保持→重算下游→积分→下一步释放”路径。Model Parameter Slider 属于普通画布/Live 的运行前参数编辑，与本章当前值输入分离；后续扩展见 [Model Parameters](simulation-inputs.md)。Lookup 是查表定义而不是交互数值状态：会话内 Lookup 选择和派生 Data 固定，不提供 LookupShock 或备选表切换。需要绕过查表公式时，对引用 Lookup 的普通数值变量使用本章统一的 Set/Hold/Unhold；其它未被干预的公式仍按原定义计算，详见 [Lookup 参数与交互选择设计](lookup-parameters.md)。

例如 Euler、`DT=0.25`、`growth=stock`，设值前 `stock=growth=1`。手动设 `stock=10` 后，当前 Stock 立即为 10，但 Flow 暂不重算；Forward 时本轮 `growth` 必须根据 Stock 重算为 10，再积分得到下一时刻 `stock=12.5`，不得使用设值前的旧 `growth=1`。

## 3. 时间与步进规则

交互控制区提供 Backward、Forward、Forward to End、步数 SpinBox 和当前时间：

- 步数为正整数，默认 1；每一步使用当前 SimulationSettings 的 `dt`，不是 `saveInterval`。
- Forward 连续执行 N 个实际积分步；若当前步有手动输入，先执行第 2 节规定的本轮当前点重算，再推进第一个 DT。无手动输入的普通 Run 不增加额外当前点重算。Forward to End 执行剩余全部实际积分步，最后不足一个 dt 的区间沿用现有短步长规则，恰好停在 stopTime。长任务可取消，不因按钮不同改变积分语义。
- 到 stopTime 后禁止 Forward 但不结束会话，仍可 Backward、改值和形成新分支；到 initialTime 后禁止 Backward。
- Backward 以 N 个实际积分步之前的状态为目标，从初始状态完整重放日志，或从最近 Checkpoint 重放日志后缀；输出采样间隔只决定历史输出点，不决定恢复语义或 Checkpoint 密度。
- 启动时执行一次初始化并显示 initialTime 状态，不自动执行 Forward。
- 失败步骤不推进时间，保留最后一个有效执行状态供修改或回退；当前权威日志仍对应最后一个成功分支。

## 4. Backward 的权威语义：日志重放与有界缓存

**Backward 是重建仿真状态，不是浏览历史曲线。**

交互会话持有不可变 Plan、当前私有执行状态、输出历史、有序编辑日志和有界 Checkpoint 缓存。**编辑日志是当前分支的唯一权威恢复依据；Checkpoint 只是加速缓存。**删除全部 Checkpoint 后，仍必须能够从初始状态完整重放到任意目标步。

### 4.1 完整日志重放

会话维护以下权威输入：

```text
InteractiveEditLog
├─ initialLiteralValues
├─ randomSeed                  实际使用的种子，而非未解析的 optional 输入
├─ currentStepIndex
└─ entries：stepIndex + nameKey + previousValue + newValue
```

- stepIndex 使用实际积分步序号；日志只保留当前步每个元素的净修改，不设置独立 sequence 字段。同一步不同元素的存储顺序不参与执行语义，也不记录 Forward/Backward 动作。
- 完整重放从 initialTime 重新初始化，按普通单步推进到目标步，并在对应步通过同一 `setCurrentValue()` 通道按顺序应用日志。输出采样同步重建，不是只把最后一次输入套到当前状态。
- 未显式指定种子时会话仍须保存实际生成的种子，保证重放使用相同随机流。
- Backward 先在临时执行对象中完成整个恢复过程，成功后才替换当前分支；取消或失败不得破坏原分支。
- Backward 后立即截断目标之后的编辑日志、输出历史和 Checkpoint。没有独立 Redo 时间线，重新 Forward 依靠公式和日志状态计算，不回放旧曲线。
- 重放成本随目标步数增长，不能把日志恢复伪装成零成本状态加载。持久化时若模型结构修订不匹配，必须标记 Outdated，不静默重放到新结构；算法版本变化也不保证得到相同结果。

### 4.2 Checkpoint 缓存

Checkpoint 是最终功能必须实现的第二阶段能力，不是可以无限推迟的可选项。缓存取在**一个实际 DT 已提交、该步当前点尚未求值**的边界，而不是已经计算当前点和 K1 之后。恢复后仍调用唯一 `evaluateCurrentPoint()`，因此不保存阶段速率，也不会因恢复时重复当前点求值而多消耗随机数或重复提交采样状态。

#### 4.2.1 必须保存的内容

- **恢复游标**：实际 `stepIndex`、已经应用的日志前缀长度 `appliedEntryCount`、当前时间以及输出采样游标 `nextSave/firstPoint`。日志位置按条目数量而不是只按 stepIndex 记录，同一步不同元素的净修改不会重复应用或遗漏。
- **已有输出事实**：截至上一条已求值当前点的 `times`、标量/数组 histories、诊断和完成状态。缓存步的当前点尚未求值，恢复时由普通求值路径补入，不能提前复制一份未来样本。
- **当前值区的续算部分**：Stock 当前值、求解器上一时刻观察值以及其它在下一当前点求值前仍会被读取的动态槽。数组保留逻辑 dimensions/shape/values。ValueArena 的 next/stage 工作区不进入缓存。
- **全部跨步状态函数数据**：Delay 的 levels/inputs/times/currentTimes/outputs/orders/pointers/initialized/outputValid，CachedValue，IntegratedState（含 NPV discountFactors），ArrayShift 输出，Queue/DelayBatch，Conveyor，Depreciation/IRR，以及 Simultaneous/FindZero 的上一时刻解和续算历史。
- **运行期 Plan 副本中的可变部分**：动态 shape/shapeLocked、当前 timeArgument 等。其 AST/Lookup 指针只指向同一不可变 Plan，恢复时重新校验和绑定，不复制 AST。
- **随机流状态**：每个已创建 stream 的完整 `std::mt19937` 引擎状态，捕获位置必须在下一当前点求值之前。

当前实现的 ValueArena 没有独立“常量区”。这里的常量区指 Plan/AST、初始 Literal 表等不变输入；若按 slot 排除当前值区中的不变量，必须先证明该槽在捕获边界之后不会再被读取或修改，不能仅因公式看起来是常数就省略。

#### 4.2.2 明确不保存的内容

- SimulationPlan、ExpandedModel、CompiledFormula/AST、基础 Plan、SimulationSettings、输出元数据、初始 Literal 表和实际随机种子；它们由会话只持有或引用一份。
- ValueArena 的 next/RK stage 区，K1–K4、Stock NetRate、Delay/Conveyor/Integrated Rates，以及其它只在一个实际步内使用的积分临时量。
- EvaluationContext 的指针、reader/writer 回调、cancelled、ExecutionStack、scope、stateBase 和阶段性布尔标志；恢复后在新的 Execution 上统一重绑。
- FindZeroWork 的 Jacobian、候选点等工作矩阵，Simultaneous 的 previousPass 等纯迭代 scratch；下一求解调用会重建。上一时刻解和历史不是 scratch，必须保存。
- `hasIntegratedValues`、timeTolerance、remaining/timeStep 等可由 Plan 和 stepIndex 确定的派生量。

#### 4.2.3 捕获与恢复时序

1. 普通 Runner 不捕获。交互初始化或实际 DT 提交后，可建立一个临时的“待当前点求值”快照；只有随后当前点求值成功，才把它放入缓存。失败或取消时丢弃待提交快照，不暴露失败分支。
2. 恢复先通过 `initialize(cancelled, false)` 建立常量区、存储和所有回调，再覆盖动态状态并重新绑定 Execution 内部指针。不得直接复制含捕获 `this` 的 EvaluationContext 或整个 SimulationExecution。
3. 从缓存步到目标步复用完整日志重放的同一循环：按 `appliedEntryCount` 取日志后缀，在当前点求值前应用该步输入并调用 `evaluateCurrentPoint()`，再按原算法积分。缓存命中与无缓存路径只有初始状态来源不同。
4. Backward 目标步仍先按无目标输入的普通公式求值，再应用目标步日志条目，保持“设值不立即重算下游”的既有语义；继续 Forward 时才以手动输入重算本轮下游和 K1。
5. 缓存不兼容、游标越界或日志前缀不匹配时忽略该缓存并退回完整重放，不把派生缓存问题变成用户可见运行失败。

#### 4.2.4 有界策略与分支

- Checkpoint 间隔是模型级交互分析配置，默认 1024 个实际积分步；0 表示禁用，有效范围为 0–10,000,000。最多保留 4 个 Checkpoint、总计 64 MiB 逻辑负载预算仍为私有实现参数。捕获和淘汰不以墙钟时间改变路径；默认值和预算需经第二阶段 profile 审查。
- 逻辑负载按动态值、输出历史和状态容器估算，不计会话共享的常量区。插入前淘汰最旧项直到同时满足数量和字节预算；单个快照已超过预算时不捕获。允许缓存为空。
- Backward 成功形成新分支后删除目标之后的缓存；目标处的求值前快照只包含目标步之前的日志前缀，仍可安全用于该步后续新输入。
- 会话 initialize/reset、关闭或结构性模型变化时释放全部缓存。Checkpoint 只在当前交互会话内使用，不进入普通 Run、QDS、Snapshot 或公开接口。

恢复等价性仍为：原始交互路径 = 无缓存完整日志重放 = 最近 Checkpoint + 日志后缀重放。专项计数需区分捕获、命中、淘汰和完整重放回退；公开会话接口不增加 Checkpoint 查询或运行中控制，只在构造会话时接收不可变交互配置。

## 5. Core 会话接口与现有 Runner 的关系

新增 Core 交互会话对象，使用私有实现保存可变状态，避免把 Runner 内部状态类型泄漏到 UI：

```text
InteractiveSimulationSession
├─ initialize(plan, literalValues, randomSeed)
├─ advance(stepCount)
├─ rewind(stepCount)
├─ setCurrentValue(nameKey, value)
├─ currentValue(nameKey)
├─ currentTime()
├─ currentResult()              当前输出历史、当前值和编辑日志的不可变投影
└─ reset()
```

- `SimulationRunner::run()` 的初始化、求值、积分、短步长、随机流和诊断逻辑提取为 **Core 私有 `SimulationExecution`**。普通 Runner 与交互会话各持有独立 Execution，调用同一初始化和单实际步推进实现，不复制积分算法。
- `SimulationExecution` 不进入公开头文件；普通 Runner 不增加公开单步、多步、Backward 或 Checkpoint 接口，也不新增独立通用 `SimulationSession` 公共类型。
- 会话使用自己的可变执行状态，绝不修改共享 Plan；普通 Run 不捕获 Checkpoint，不可变结果协议不变。会话构造时接收 `InteractiveSimulationSettings`，其中 checkpointIntervalSteps 默认 1024、0 表示禁用；会话建立后不提供运行中修改入口。
- `currentResult()` 只提供当前分支历史、当前值和编辑日志的只读值投影，后续推进不得改写已发布投影；活动结果不进入 RunCatalog。
- 结构/公式/端点/数组布局变化必须重建会话；纯手动输入不触发重新编译。
- Live 的 Literal latest-wins 重算不能直接充当本会话实现，因为交互 Backward 需要按实际随机种子和有序输入重建完整续算状态。

## 6. 界面与结果呈现

复用现有非模态 **Run results** 与画布 Graph，不另做 modal 对话框或子菜单。新增独立 **Interactive Simulation 工具栏**，对象名 `interactiveSimulationToolBar`，使用独立 `interactive-simulation.svg` 图标，默认隐藏并固定从主 Simulation 工具栏之后的新一行开始，避免与主工具栏分占宽度。主 Simulation 菜单和主 Simulation 工具栏在 Take snapshot 后、Sensitivity to all... 前提供同一个 checkable **Interactive simulation** 动作；启动会话后显示专用工具栏，退出/reset/关闭文档后隐藏。Run results 不自动弹出，也不重复放置步进控制。

现有 **Simulation settings** 对话框增加独立的 **Interactive Simulation** 页，位于 Integration Method 后、Random 前。首版只包含 `Checkpoint interval (steps)` 整数输入，默认 1024，范围 0–10,000,000，0 显示为 Disabled。这里使用实际积分步而不是 SAVEPER 采样点；数量和内存预算不暴露为用户设置。

配置归 Document 的独立 `InteractiveSimulationSettings`，不并入数值积分 `SimulationSettings`，不进入 Plan 或普通 Run。QDS 始终显式写入 `<interactive-simulation checkpoint-interval="...">`，包括默认值 1024；读取没有该元素的旧文件时采用 1024。MDL/XMILE 没有对应标准字段，导入使用默认值，导出丢弃。设置修改进入现有文档 undo/redo 和设置对话框 undo 宏，但不推进 modelDefinitionRevision/planRevision，不使既有 Plan/Run 过期。活动会话仍禁止 Document 修改，因此新值只影响之后创建的会话。

后续统一为设置对话框的每个配置项补充 tooltip 说明；该项工作本轮不实施。

- 启动只初始化，不自动 Forward；Live 与 Interactive 互斥，普通 Run、Sensitivity 和 Monte Carlo 不得并发。
- 活动会话禁止所有 Document 修改，包括 Literal Slider、公式和仿真设置；手动输入只写会话状态，退出后恢复普通编辑。不再有逐元素 Interactive 权限编辑入口。
- Interactive Simulation 工具栏按 Backward、Forward、步数 SpinBox、Forward to End、`current / total`、Take snapshot 的顺序紧凑排列。Forward to End 使用独立 `forward-end.svg`，不复用 Run 图标。无效边界动作禁用，长任务可取消。Take snapshot 仅在当前时间等于 stopTime 时可用。步数默认 1，总积分步数按起止时间和 DT 计算并包含最后短步，初始显示 `0 / total`，每次 Forward/Backward 后同步刷新；工具栏不重复显示当前时间或时间单位。工具栏只在会话活动时可见，不能通过 View → Toolbars 在无会话时单独打开。必须在创建、窗口布局恢复以及每次启动时确保它位于主工具栏之后的新行，不能只依赖创建时的一次 addToolBarBreak。
- 进入会话后，当前 View 的全部无维度 Stock/Variable/Flow 都直接在画布元素上持续显示当前值，不要求选中或预先授权；初始化、Forward、Backward 和手动设值后同步刷新。数值使用与名称相同的字号，不缩小；显示数值不得扩大或改变原元素轮廓，非 Literal 的附加值可绘制在轮廓外侧，Literal 保持既有双行轮廓。当前值由 Item 文本绘制，不为每个元素创建长期 QWidget/Proxy。数组不以首元素伪装标量当前值。
- 活动会话中的全部标量统一使用普通实体文字颜色，不使用 Model Parameter 专用色，也不显示 Interactive 专用颜色或圆点。选中元素时，位于选中轮廓外的名称和当前值使用 `SelectionColor`，包括 Flow 的名称/数值和普通 Variable 的外部当前值；Stock 名称及其它轮廓内文字保持实体色。悬停和正在编辑继续使用既有视觉状态；非会话 Live 的 Model Parameter 颜色语义保持不变，Literal 当前值不缩小字号。
- 仅在某个合法标量已单独选中时，单击其当前值才打开就地 Textbox；未选中元素先只执行选择，多选或点击其它区域不进入编辑。单击编辑必须同时低于 `QApplication::startDragDistance()` 和 `QApplication::startDragTime()`；达到任一阈值后释放只处理选择/拖动。名称和当前值都不保留独立的双击编辑分支；连续点击只按普通单击和当前选中状态处理，不重建已有编辑器或追加额外日志。只有满足上述条件且鼠标悬停当前值时才使用 `Qt::PointingHandCursor`，表示单击可编辑；实际进入 Textbox 后才使用 `Qt::IBeamCursor`。未选中、多选、数组和不可编辑状态使用普通拖动/选择光标。Textbox 使用 C locale、ScientificNotation 的 `QDoubleValidator` 过滤明显非数值输入，允许合法编辑中间状态，不自行逐键拦截。Enter 仍校验完整数值和有限性并提交一次 `setCurrentValue()`，Escape 或编辑焦点丢失取消并恢复原值；非有限值、非 Stock/Variable/Flow 和数组拒绝，不在每次按键时写编辑日志。
- Scalar Literal 的辅助 Slider 输入是后续可选增强，当前实现使用 Textbox。后续 Slider 只能用于已经存在显式 Simulation Range 的 Literal，不为 Stock、Flow 或普通 Variable 伪造 min/max；拖动期间只维护待提交显示，不推进会话，释放或键盘编辑完成时通过同一 `setCurrentValue()` 提交一次，一次操作只产生一条有序手动输入。
- Results Tab 的 Current value 与画布 Textbox 使用同一会话输入通道，不保存平行当前值。全部合法标量都可编辑，数组和非 Stock/Variable/Flow 不提供编辑入口。
- 关闭 Run results 只隐藏界面，不停止会话；停止动作才固化最终结果，reset/关闭文档释放全部状态。
- Results 与 Edit history 页在构造时即加入 QTabWidget，由容器接管 parent；使用 `QTabWidget::setTabVisible()` 随 Interactive 会话显隐，不再 add/remove 页面。非活动状态下页签与页面内容都不可见，页面不得脱离容器直接显示在 Run results 左上角；停止和重新打开对话框仍遵守同一状态。

结果页签：

- **Graph**：复用现有单变量多 Run 折线图，显示当前 Interactive 分支和其它已加载 Run。
- **Data**：复用只读 SeriesTable，显示 Time 与当前变量数据，支持多选和复制到 Excel，不编辑结果。
- **Results**：仅交互会话活动时显示，列出全部无维度 Stock/Variable/Flow 的 Initial value、Current/Final value、Change、Unit；全部合法标量的 Current value 都可编辑。数组不以首元素伪装标量。
- **Edit history**：仅交互会话活动时显示，按 Step、Time、Variable、Previous value、New value、Unit 展示手动输入；Backward 时同步截断，不显示 Forward/Backward 动作本身。

活动 Interactive 数据源遵循与 Live 类似的图例规则：

- 固定位于图例最上方，活动会话中不可取消勾选；数据系列最后绘制，覆盖其它曲线。
- 使用独立于 Live 和普通 Run 的颜色/线型，不进入 RunCatalog，不写文件。
- 活动会话结束后移除活动行。

到达 stopTime 后可显式 Take snapshot，将当前分支固化为普通 **SnapshotN**：

- 到达 final time 不等于推演结束；不会自动创建 Snapshot，仍可 Backward 并继续新分支。停止会话也不自动创建结果，但需执行下述未保存提示。
- 创建 Snapshot 时保存当前步序号、净修改日志和全部标量当前值；停止前将当前会话与最近一次 Snapshot 的这些状态直接比较，不只比较日志条数。日志、步序号或当前值任何不同都视为未保存，避免把中间轨迹不同但终点相同的分支误认为已保存；修改后又回到同一 Snapshot 的日志和值仍视为已保存。停止会话时，如果已到 stopTime 且当前分支尚未创建 Snapshot，提示“停止前是否创建 Snapshot？”：Yes 创建后停止，No 明确放弃结果后停止，Cancel 继续会话。当前分支已 Snapshot 则不提示，Snapshot 创建失败时不得停止会话。
- Snapshot 作为最新普通 Run 进入 RunCatalog，可参与 Graph、Data、Causes Strip 和 Compare Parameters，保存输出历史、初始 Literal、随机种子、模型修订和 InteractiveEditLog，普通 Run 的附加日志为空。
- Snapshot 是不可变分析结果，不保存可恢复的内部检查点，**不能用于恢复仿真过程或保证重新计算得到同一分析**；编辑日志只用于分析和查看，不通过 Snapshot 重放。Snapshot 不内嵌外部原始 Data、文件内容、ODBC 结果集或完整派生 DataSeries，只保存既有输出历史和轻量元数据；Data 变量的输出样本不等于外部数据源归档。

## 7. 生命周期与错误处理

- 文档 reset、结构性修改、Controller 销毁和退出会话都会释放当前 Execution、Checkpoint 缓存及手动输入日志。
- 已发布的历史视图保持不可变；Execution 和 Checkpoint 内部状态只能在 Core 调用栈内访问，不把裸指针交给 Widget 或长命 Lambda。
- 数组或其它不合格对象的编辑、非法数值、越界步进、会话冲突和未初始化调用均返回明确诊断且不改变状态。
- 普通 Run、Live、Sensitivity、Monte Carlo 的既有行为与持久化协议不变。

## 8. 验收测试

- 初始化不自动推进；N 步 Forward/Backward、Forward to End、起止边界和最后短步长正确。一次 Forward N、连续 Forward 1 和不规则分组均与直接 Run 逐输出点一致；这只是交互等价性验证，不增加普通增量运行功能。
- Stock 输入立即成为本轮当前值；Forward 根据新 Stock 重算当前 Flow、净速率和 K1，再从输入值积分。Variable/Flow 本轮保持输入并正确影响重算后的下游，下一实际 DT 自动恢复普通公式；Literal 下一时刻恢复本次 Run 初始值。设值不立即重算下游，Forward 后当前采样点与重算状态一致，不需要 Clear override。
- 同一步同一元素的重复设值只更新已有 `newValue`，保留首次 `previousValue`；净零修改删除记录，同一步不同元素仍各有记录。Edit history 和 `.qdsrun` 只包含合并后的非零净修改，不包含独立 sequence。Snapshot 后更新旧记录必须重新标记为未保存，改回 Snapshot 当前值则恢复已保存状态。
- 每个恢复算例从初始状态完整重放日志，逐点比较时间、标量、数组、当前值、步序号和诊断；未到 stopTime 时原路径与重放路径继续到终点并再次比较，验证 Delay、CachedValue、随机流和其它隐藏续算状态。
- Backward 后截断日志并形成新分支；新分支再次从初始状态完整重放，结果必须与当前分支一致。Checkpoint 阶段另验证无缓存完整重放与最近 Checkpoint 加日志后缀重放完全一致。
- Run results 的 Graph、只读 Data、Results 和 Edit history 与当前分支一致；两个专用 Tab 仅活动时显示，关闭对话框不停止会话。Interactive Simulation 工具栏默认隐藏并随会话显隐，主菜单/主工具栏开关状态同步，步进控制和当前时间只存在于专用工具栏。Interactive 不自动弹出结果对话框，用户手动打开即可；普通 Run 和每个成功 Live 结果在当前 View 无 Graph 画布对象时都自动打开，用户上次关闭不抑制后续自动打开，位置避开活动 Slider且已有可见对话框不移动。
- 活动 Interactive 图例置顶且最后绘制，停止后移除；到 stopTime 才能 Take snapshot，SnapshotN 可参与普通 Run 比较但不能恢复仿真过程。
- 画布输入与 Results Tab 输入同步；所有无维度 Stock/Variable/Flow 持续显示当前值并可直接编辑，不再依赖权限属性或专用颜色/圆点，数组不伪造标量。Textbox 只在确认时提交，Escape/失焦取消；当前不伪造 Slider 范围，辅助 Slider 的验收随后续实现补充。活动会话禁止全部 Document 修改；Take snapshot 只在 stopTime 可用，停止时当前分支未 Snapshot 必须提示，取消或保存失败不得结束会话。
- 数组、非法值、空会话和会话冲突不改变状态；reset 与不同销毁顺序安全。原先未授权的普通公式元素也必须能进入同一输入和日志路径。
- 当前 QDS 不包含逐元素 interactive 字段；Checkpoint 间隔默认、0 禁用、范围校验、QDS 缺失/往返和 undo/redo 正确，修改不推进仿真/编译修订；编辑日志在结果中可查，选择保存时包含初始 Literal、实际随机种子、当前步序号和同步有序输入，重放后与原路径一致，模型修订不匹配时不静默恢复。
- 普通 Run 修改前后运行同场景 profile；交互 profile 直接测完整日志重放及必要分配/复制热点，不设置 Back 1 步数梯度。Checkpoint 阶段另测缓存捕获、后缀重放、内存及与纯日志路径的一致性。

## 9. 本期非目标

数组交互编辑、内部状态直接序列化、Redo 时间线、自动连续播放、后台 Worker、并行分支编辑、优化器、Python 集成和出版级交互控件。恢复统一采用编辑日志重放。

## 10. MDL GAME 兼容

依据 [Vensim Gaming 文档](https://www.vensim.com/documentation/ref_gaming.html)，普通仿真中 `GAME(expression)` 保持 expression 的数值语义。所有合法标量都可直接进行交互式 what-if，因此 GAME 不再映射为另一套元素权限。

- MDL 导入识别整个右侧方程的外层 `GAME(expression)`，移除包装并保留 expression，不新增运行时 GAME 函数或第二套求值路径。普通 Run、Live 与 Monte Carlo 因此直接使用内部公式。
- 无维度 Variable、由 INTEG 关系转换出的 Flow、以及 `GAME(INTEG(net, initial))` 形式的 Stock 都沿用普通 INTEG、Flow 端点、Literal Range 和名称转换流程；导入后不设置任何 Interactive 属性，也不保存“建议输入”平行状态。
- `GAME(A+B)*C`、函数参数内的 `GAME(...)`、嵌套 GAME、数组元素/Apply-to-All GAME、Data/Lookup 和宏内部 GAME 仍明确报 `invalid-game-placement` 或 `unsupported-game-array`，不得静默丢弃 GAME 结构。
- QDS 只保存移除包装后的普通公式，不包含逐元素 interactive 属性。Interactive Snapshot 继续保存手动输入日志。
- 当前项目只有 MDL 导入通道，本功能不新增 MDL 导出器；XMILE 不增加私有 GAME 表达。
- 参考 `3rdparty/test-models/tests/game/test_game.mdl` 与 `output.tab` 验证普通 Run：`Gamed Variable=12`，Stock 每 DT 增加 12，`Gamed Equation=Stock+3`。
- 验收覆盖 Variable、Flow、Stock、大小写/空白、普通 Run 数值、全部合法标量的当前值输入、QDS/MDL 往返、数组/嵌入/宏诊断、undo 和文档 reset；`profile-mdl` 保留 GAME 语料导入对照。

## 11. 后续设计讨论：直接 What-if、交互编辑历史与外部冲击

状态：11.1–11.2 为后续场景设计讨论，未形成实施授权；直接 What-if 和编辑资格已由第 2、7、10 节及 [编辑资格重构完成记录](../history/2026-12-14-interactive-editing-eligibility-done.md) 单独定义。Interactive 恢复/Replay 当前暂停，见 [交互式恢复与回放讨论](interactive-replay.md)。

### 11.1 直接交互与预先编写场景的取舍

交互式仿真的优势是用户无需预先知道完整试验计划，可以“前进→观察→修改→回退→尝试另一分支”，日志自然记录实际操作。这比要求用户先编写时间、目标和数值场景更适合机理探索和临时 what-if。

预先定义的命名场景仍适合固定回归、团队共享、自动执行和长期维护。日志可能受元素改名、结构或 DT 变化影响，因此直接交互与命名场景不是互相替代的两个执行引擎。

### 11.2 历史与 External Shock Timeline 的边界

```text
Interactive 当前值操作
        ↓
Interactive Edit History（当前分支编辑事实）
        ├─ 当前会话 Backward/分支恢复
        └─ 显式转换
              ↓
       External Shock Timeline（完整外部冲击定义）
              ├─ 保存为命名 Scenario / What-if Case
              └─ 可选的表格化事件编辑
```

- Interactive Edit History 在 Backward 时截断目标之后记录；External Shock Timeline 在导航时保留完整未来事件。两者不得共用名称或互相猜测。
- Snapshot 继续只是普通 Run，不负责恢复仿真过程；可恢复会话/场景需要显式记录、初始输入、实际随机种子和模型兼容信息。
- Replay 需要明确模型修订、时间网格和输入兼容规则，不把不兼容旧日志静默套用到新模型。
- 场景编辑器如果以后实现，应是 External Shock Timeline 的可读/可编辑投影，不建立另一套外部冲击执行算法或 RC 公式语言。转换时丢弃分支相关 Previous value，并校验动作能力差异。

完整 Case、组合入口和执行规则见 [What-if / Scenario Analysis](scenario-analysis.md)。

## 12. HOLD：持续保持当前值（已实现）

HOLD 用于在连续 Forward 中固定某个合法标量的当前值，回答“该量若在一段时间内保持这个值，系统其它部分如何变化”。它是活动会话中的有序干预，不是模型属性，也不改变普通 Run、Live、Monte Carlo、Model Parameter 或 Document。

### 12.1 用户语义

- 所有无维度 Stock、Variable、Flow 都可 Hold；数组、Data、Lookup 和其它对象不提供入口。Hold 不需要 Model Parameter，也不恢复已删除的逐元素 Interactive 权限。
- Hold 记录操作发生时的当前值。之后每个实际积分步都以该值作为本轮输入，直到 Unhold；多步 Forward 和 Forward to End 不改变该规则。
- Hold Stock 时，每个当前点的 Stock 都保持其 Hold 值，下游按该值重算；Stock 的积分输出不会在下一点累积成不同当前值。Hold Variable/Flow 时，每个当前点跳过其普通公式并使用保持值。推进后的新当前点也必须使用同一 Hold 输入求值，不能只在积分阶段保持、随后显示未保持的公式结果。
- Hold 期间仍可直接输入新值：SetValue 立即更新当前值，并把后续 Hold 使用的值同步改为新输入，保持状态不中断。无需先 Unhold，也不把 Hold 当作禁止编辑的锁。
- Unhold 只解除后续保持，不把当前显示值立即改写为公式结果。下一次 Forward 先按当前分支恢复 Variable/Flow 公式并重算下游，再积分；Stock 从最后的保持值继续积分，不重跑 initialEquation。即使 Unhold 后没有其它手动输入，也必须执行这次当前点准备，不能沿用旧速率。
- 同一步同一元素只有一条净状态记录，同时包含 `previousValue/newValue` 和 `previousHeld/newHeld`。Hold、Unhold 是用户动作，不是独立日志类型；每次设值或切换保持状态都只更新这条记录的 new 字段，前后数值和保持状态都相同时删除整条记录。重复 Hold/Unhold 因而自然是无操作。到 stopTime 后仍可 Hold/Unhold，但不能因此增加积分步。
- 只有 Hold 中的元素显示Hold 标记；该标记表示会话状态，与已删除的 Interactive 权限标记不同。取消、reset 或结束会话会释放全部 Hold。

### 12.2 日志与恢复模型

`InteractiveEditEntry` 扩展为同一净状态结构：`stepIndex + nameKey + previousValue/newValue + previousHeld/newHeld`。Hold 时 `newHeld=true`，Unhold 时为 false；Hold 期间的 SetValue 同时更新 `newValue` 和派生 Hold 值表，使后续步骤使用最新输入。同一实际步、同一元素始终只有一条记录，不设置事件类型或 `sequence` 字段，也不创建第二条事件通道。

```text
Interactive Edit History（当前分支每元素一条净状态）
├─ previousValue / newValue
├─ previousHeld / newHeld
└─ 净零时删除整条记录
        ↓
当前 Hold 值表（编辑历史前缀的派生状态）
        ↓
每步 SimulationStepInputs / 日志重放 / Checkpoint
```

- Interactive Edit History 是当前分支的唯一编辑历史。当前 Hold 值表仅由当前历史前缀派生；不得在 Canvas、Controller、Results 或 Session 中各自保存可写的独立保持状态。
- 常规 Forward 使用当前 Hold 表，不逐步从头扫描全部历史。Replay 从日志前缀重新推导 Hold 表，只扫描尚未恢复的日志后缀；首版不把 Hold 表复制进 Checkpoint，因此缓存格式不增加第二份保持状态。
- Backward 到 Hold 之前会解除该 Hold；Backward 后形成新分支时截断后续 Set/Hold/Unhold。无 Checkpoint 完整重放与最近 Checkpoint 加后缀重放必须得到相同当前值、Hold 集合、输出和后续路径。
- 当前值查询、画布Hold 标记和 Results 的编辑状态都来自同一会话投影。Snapshot 继续只是普通 Run；其 `interactive-log` 保存前后数值和 Hold 状态，使分析历史完整，但仍不能用于恢复仿真过程。

### 12.3 界面

- 修改入口统一定位到当前值：仅在元素单独选中状态下，单击其当前值才打开临时编辑器；其它元素的首次点击只负责选择，多选不提供编辑器。名称与当前值共用同一选择后单击规则，并同时检查 `startDragDistance()` 与 `startDragTime()`，达到任一阈值后不打开编辑器；不保留独立的双击编辑分支；已有编辑器只处理后续普通输入，不重建或追加额外事件。临时编辑器包含 Textbox 和图钉切换按钮，不增加右键菜单或常驻画布按钮。Enter 只提交数值且不改变 Hold 状态，Escape/失焦沿用现有取消规则。
- 图钉使用两个明确的视觉状态：**Hold 为按入的图钉，Unhold 为拔出的图钉**。它们表达当前状态；按钮 tooltip 分别为 `Hold current value` / `Unhold current value`。不使用锁或暂停图标，不额外使用带斜杠图标。
- 单选后悬停可编辑名称/当前值以及图钉按钮时使用 `Qt::PointingHandCursor`，提示单击操作；只有实际 Textbox 编辑区使用 `Qt::IBeamCursor`。未选中、多选、不可编辑状态和普通元素区域继续使用普通选择/拖动光标，拖动仍使用既有 OpenHand/ClosedHand 规则。
- 图钉切换时若文本已修改，先校验并提交，再在同一步执行 Hold/Unhold；非法输入不产生任何事件。Hold 期间仍可继续编辑，提交新值不改变 Hold 状态。
- Results 的 Hold 列使用相同的两种图钉状态和统一切换接口，便于集中管理；画布和 Results 都调用 `holdCurrentValue()`、`unholdCurrentValue()`、`isCurrentValueHeld()`，不保存第二份状态。
- 元素仅在 Hold 时由 Item 绘制按入图钉，Unhold 后不保留拔出标记；图钉不改变元素轮廓或当前值字号。画布不为每个元素建立长期 QWidget。
- Edit history 增加 Action 列，由前后数值和 Held 状态推导 Set/Hold/Unhold，同时变化时显示组合动作；Hold 行显示所保持的值，Unhold 行保留解除前的值。Backward 和分支截断同步更新表格。界面不新增模型级设置或 QDS 配置。

### 12.4 非目标

数组 Hold、区间/计划表 Hold、按绝对时间持久化场景、自动循环播放、普通模型公式覆盖和跨会话恢复均不属于本功能。Scenario 持久化仍由后续独立设计处理。

### 12.5 验收与 profile

- 分别验证 Stock、Variable、Flow 在单步/多步/Forward to End 中保持其 Hold 值，下游结果正确；Unhold 后下一 Forward 恢复公式，Stock 从保持值继续积分。
- 同一步 Set/Hold/Unhold 的顺序、重复操作无日志、Hold 期间改值后续仍保持最新输入、stopTime 边界、非法名称/数组/非有限值、取消和 reset 均有回归。
- Backward 到 Hold 前后、分支覆盖、无缓存完整重放和 Checkpoint 后缀重放一致；随机模型的原路径与重放路径仍一致。
- 未选中元素首次点击只选择、单选后单击数值才打开编辑器、无独立双击入口、已有编辑器不被重复创建且不会产生额外日志、多选不打开编辑器；画布与 Results 同步、Hold 标记、Action 历史和 Snapshot 前后数值/Hold 状态往返正确；普通 Run/Live/Monte Carlo 不受影响。
- 扩展现有交互 profile，对相同长日志比较无 Hold 与 Hold 路径，记录实际求值、日志处理、完整/缓存重放次数和内存；不得逐步扫描全部历史或引入异常复制。完成后执行 Release 后 Debug 全量回归。

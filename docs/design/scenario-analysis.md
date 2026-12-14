# Scenario Analysis 总体设计

状态：后续功能总体设计，已确认产品方向，未排期实施。本文记录结构化场景分析的目标、语义和边界，不授权随 Simulation Assertions 或 Input Grid 顺带实现。

## 1. 定位

Scenario Analysis 用于回答：**假设某个外部事件或极端场景发生，系统随后是否仍按预期响应。**

它类似软件工程中的 Scenario Testing/Stress Testing，不是统计假设检验，也不直接证明模型在原有合法运行域内有错。场景失败只表示模型不满足该场景下的期望；场景是否值得支持由用户判断。

与现有能力分工：

- **Simulation Assertions**：检查一次运行中的行为声明。
- **Input Grid**：遍历合法初始输入组合，check-only、无历史采样，判断各组合是否通过。
- **Scenario Analysis**：显式构造一个随时间展开的场景，记录响应曲线，并检查场景中的断言。

首版通过结构化定义和编辑器实现，不兼容或复刻 Vensim RC STEP/DECAY/CHECK、`:TEST INPUT:`、grace/crossing 等公式语言。

后续输入来源需要优先复用 Interactive 的真实操作日志：用户先直接探索，再把有价值的干预序列保存为场景；结构化编辑器只是同一 Intervention Log 的可读/可编辑投影，而不是要求用户从零编写计划。具体讨论见 [交互式仿真设计](interactive-simulation.md) 第 11 节。当前 ScenarioDefinition 和执行语义仍是候选设计，未获实施授权。

## 2. ScenarioDefinition

Scenario 是 Document 级分析定义，与 Conditional Assertion 一样不进入画布：

```text
ScenarioDefinition
├─ displayName / nameKey
├─ comment
├─ initialInputs：显式初始输入覆盖
├─ events：按时间排序的场景事件
└─ checks：本场景要执行的断言引用
```

- Model 面板在 Assertions 后增加 **Scenarios** 分类，提供 New/Edit/Delete，不创建 View 元素。
- 场景名称在 Scenarios 集合内唯一，不进入普通公式命名空间。
- 场景定义支持 undo/redo 和 QDS 持久化；运行结果不写入 QDS。
- 场景引用 Boundary/Conditional Assertion 时保存明确身份和种类；断言改名同步更新，删除后在编辑器/Check Model 中报告缺失引用，不静默改为“全部断言”。
- 默认选择当前全部活动断言，用户可以只保留与场景相关的检查。

## 3. 初始输入与干预目标

### 3.1 初始输入

场景可以在 Run 前覆盖 Initial Inputs：

- 无维度数值 Literal Variable。
- 无维度 Stock 的数值 Literal initialEquation。
- 无维度数值 Literal Flow。

语义遵循 [Model Parameters](simulation-inputs.md) 的运行前固定值规则：值在初始化前确定，不修改活动 Worker 的不可变输入，也不是 Interactive 当前值编辑。派生 Stock 初值继续按公式计算，场景不通过初始输入表绕过初始化依赖。

### 3.2 时间事件目标

首版时间事件只接受无维度 Stock、Variable、Flow，并在编辑器中明确区分：

- **Input Override**：Variable/Flow 暂时跳过自身公式，使用场景值。它表示外部输入或行为覆盖。
- **Stock Shock**：直接替换 Stock 当前状态，之后从该值继续积分。它是显式内部状态冲击，不伪装成外部输入。

数组不以首元素冒充标量。Data、Lookup、Macro、Connector 和仿真配置保留名不能作为事件目标；数值 Literal Variable 仍可按其 Variable 元素类型接受场景覆盖。

允许覆盖 Variable/Flow 不表示这些状态在原模型中必然可达；场景结果必须始终按反事实场景解释。编辑器应显示目标原公式和覆盖区间，避免用户忘记模型已被临时干预。

## 4. Set / Hold / Release

首版只提供三种结构化动作，事件值均为有限数值，不含用户公式：

### Set

- 对 Variable/Flow：仅在事件所在的当前实际 DT 使用指定值，到下一当前点自动恢复公式。
- 对 Stock：在事件时刻直接设置当前存量；后续积分正常继续，不持续冻结 Stock。

### Hold

- 对 Variable/Flow：从事件时刻开始持续覆盖自身公式，直到对应 Release 或场景结束。
- 已存在 Hold 时再次 Hold 表示从该时刻更新覆盖值，不建立嵌套覆盖或需要多次 Release 的栈。
- 活动 Hold 期间不允许对同一目标使用 Set；需要永久改变覆盖值时再次 Hold，需要恢复公式时使用 Release。
- 对 Stock 不提供 Hold，避免隐式抵消全部流入/流出并形成另一种积分语义。

### Release

- 释放指定 Variable/Flow 当前已有的 Hold，从该时刻起恢复原公式。
- 没有活动 Hold 的 Release 属于定义错误，不作为空操作隐藏。
- 公式恢复只影响当前及后续求值，不回放或重置状态函数、Stock、随机流和已经保存的历史。

## 5. 事件时间与执行顺序

### 5.1 时间网格

- 事件时刻必须位于实际时间网格：`initialTime + k * TIME STEP`，并允许最终短步的 finalTime。
- 首版不在事件处自动拆分 DT、不插值，也不把事件悄悄推迟到下一步；非法时刻在编辑/编译时拒绝。
- 同一目标同一时刻最多一个事件；不同目标可以共享时刻。
- 事件按 time、目标 StateSlot 稳定排序，运行期只推进有序游标，不在每个 DT 扫描全部事件。

### 5.2 当前点协议

无事件时完全复用普通当前点求值。有事件时：

1. 先应用该时刻全部 Set/Hold/Release 和 Stock Shock。
2. 按普通拓扑顺序重算当前点；被覆盖 Variable/Flow 跳过自身公式，下游读取场景值。
3. Stock Shock 后必须重算依赖它的 Variable/Flow、净速率和 K1，不能复用冲击前速率。
4. 当前点达到一致状态后执行场景选择的 Assertions。
5. 按普通 SAVEPER 记录当前点历史，再推进积分。

initialTime 的初始输入先参与初始化；该时刻事件随后应用并重算当前点，再执行初始断言和采样。finalTime 的事件仍改变最终当前点，但不构造额外 DT。

场景事件只在对应实际步生效，SAVEPER 是否采样不影响事件、状态推进或断言。

## 6. 场景检查

- 场景复用 Simulation Assertions 的 Boundary/Conditional 定义、纯检查限制、检查点和违例中止语义，不建立第二套条件表达式语言。
- 全局 Assertions 总开关仍需开启；场景只选择本次运行需要执行的已定义断言。
- 首版不提供 RC CHECK、grace period、`:CROSSING:`、`:AT LEAST ONCE:` 或动态期望公式。
- 为减少修改公共断言公式的需要，场景中的检查绑定可提供可选 `Check from` / `Check until` 绝对时间窗口；窗口只控制该场景中何时检查，不修改原断言，也不实现相对于事件的动态时间表达式。
- precondition 为假仍表示未激活；场景报告应区分 Passed、Failed 和 Not exercised，避免“从未触发”被显示为验证通过。
- 违例按现有规则中止当前 Scenario Run；已保存的响应前缀和违例诊断保留，便于观察失败前行为。不提供仅警告模式。

## 7. 执行与结果所有权

```text
ScenarioRunRequest
├─ shared_ptr<const SimulationPlan>
├─ immutable ScenarioPlan
├─ initial input values
├─ assertion settings / selected checks
├─ actual random seed
└─ model/scenario revision
```

- ScenarioPlan 在编译期把事件目标和初始输入绑定到 StateSlot；事件只有时间和数值，不在运行期查名、解析或编译公式。
- 复用 Core 私有 SimulationExecution 的初始化、当前点求值、单实际 DT 推进、断言和普通历史采样，不复制 Euler/RK4。
- Scenario Runner 是独立的一次性执行入口，不暴露普通 Runner 的公共单步/多步接口，也不复用 Interactive 的 Backward/Checkpoint 会话职责。
- Scenario Run 可以在既有 Worker/QThread 中执行，支持进度、协作取消、generation 和销毁保护；活动 Request 不读取 Document。
- 同次 Scenario Run 使用固定随机种子，事件本身不消耗随机数；被覆盖公式中的随机调用在覆盖期间是否跳过由“跳过自身公式”语义自然决定，并必须可重复。
- 结果默认属于 Scenario Analysis 对话框，不进入 namedRuns、lastRun 或 RunCatalog。用户需要长期保留时显式提升为命名 Run，并同时保存场景身份、初始输入和事件定义。

## 8. 界面与结果

使用独立模态 Scenario Analysis 对话框，不新增常驻 Dock：

```text
Scenario editor
├─ Scenario 选择/新建/删除
├─ Initial Inputs 表
├─ Events 表：Time、Target、Action、Value
└─ Checks：断言勾选及可选时间窗口

Scenario results
├─ Graph：所选变量的场景响应
├─ Data：只读时间序列表
└─ Checks：Passed / Failed / Not exercised 与违例详情
```

- Events 使用控件选择目标和动作，不要求用户编写赋值或 RC 函数。
- Variable/Flow 覆盖区间在事件表中以可理解文本显示，例如 `Hold 10…20`、`Set at 10`；Stock Shock 使用独立视觉标识。
- Graph/Data 保留历史，因为场景分析需要观察响应；这与 Input Grid 的无采样 check-only 模式刻意不同。
- 运行成功后显示 Graph；断言失败时显示 Checks 并保留此前响应前缀。用户可以切换页面，不自动生成命名 Run。
- 首版不自动执行基准 Run，不生成场景网格，也不把场景曲线静默叠加进所有画布 Chart。

## 9. 持久化与互操作

- QDS 完整保存 ScenarioDefinition、初始输入、事件、检查引用和时间窗口；支持 undo/redo 与名称更新。
- MDL/XMILE 首版不导出 Scenarios。Vensim Reality Check/RC 函数兼容若未来需要，必须作为独立 I/O 和语义项目评审。
- 场景运行结果默认不持久化；显式提升命名 Run 时才遵循 `.qdsrun` 规则，并保存足够的场景快照以解释历史曲线。
- 修改场景不修改普通模型公式；普通模型结构/名称变化按引用关系更新或报告场景失效。

## 10. 测试与 profile 预留

实施时至少覆盖：

- Set 单步恢复、Hold/Release 区间、Stock Shock 后续积分、非法 Stock Hold 和无效 Release。
- 初始/最终时刻事件、同刻多目标、同目标冲突、非网格时间、最后短步和 SAVEPER>DT。
- 事件后下游与 K1 重算、状态函数不重置、随机流复现和 Euler/RK4。
- 检查时间窗口、Not exercised、违例中止与响应前缀。
- QDS/undo/redo、断言和元素改名/删除、Scenario 对话框和结果图表。
- Worker 取消、文档替换、销毁顺序、命名 Run 隔离和显式提升。

独立 profile 输出事件游标推进次数、每步覆盖数、断言次数、采样点数、Run 时间和 checksum，证明无逐步事件全表扫描、名称查询或公式解析。场景与普通 Run 同输入无事件时必须逐点一致。

## 11. 非目标与实施边界

首版不做：场景公式语言、Ramp/Decay 内置动作、相对事件的复杂时间表达式、动态跨越/至少一次检查、场景×输入网格、优化、自动基准比较、数组事件及 Vensim RC 兼容。

实际实施至少分为 Core 场景定义/执行和 UI/结果两个独立审核批次；每批完成测试、profile、Release 后 Debug 全量回归后停止等待审核。

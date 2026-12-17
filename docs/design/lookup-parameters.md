# Lookup 参数与交互选择顶层设计

状态：顶层语义已评审；阶段 1（独立 Lookup 命名备选表、QDS、普通 Run 和 revision）已提交为 `8bb3469`。阶段 2 的 [Lookup 参数与备选表 UI 设计](lookup-parameter-ui.md) 已评审，其第 1 步 Lookup Model Parameter/Current choice、备选表管理编辑器和 Model Parameters 页，以及第 2 步单元素 ComboBox、混合 Parameter Panel、Live 选择和第 3 步 Run 选择持久化、tooltip、Apply/Compare 均已实施，Release、Debug 全量均为 60/60；分类实验和 LookupShock 尚未实现。外部数据与派生 Data 的前置语义见 [分析级外部数据与 Run 级派生 Data 生命周期设计](analysis-data-lifecycle.md)。

## 1. 功能定位与范围

Lookup 参数化的首个目标不是任意编辑表点，而是：

> 一个独立逻辑 Lookup 拥有多组命名备选表，用户或分析器通过稳定选择身份决定某次执行使用哪一组表。

例如 Demand Curve 下的 Low/Base/High。公式始终保持：

```text
"Demand Curve"(TIME)
```

变化的是本次选择，不是调用方公式、Lookup 元素身份或 Plan 调用结构。

本文区分两个应用方式：

- **Scenario Selection**：普通 Run、Live 重算和实验 Case 的初始选择，影响整个新 Run，包括其派生 Data。
- **Interactive LookupShock**：活动 Interactive 会话中在指定实际步之间发生的选择事件，重算并直接覆盖 Session 当前派生 Data，影响事件后的运行时求值和 GET DATA 查询，但不重写更早的仿真历史。

首版范围只包括独立 Lookup 元素。内联 Lookup 的多备选表、连续表间插值/混合、任意运行时 X/Y 点编辑和动态 Data 均不在本设计中自动扩张。

## 2. 命名备选表与选择身份

### 2.1 值对象

一个独立 Lookup 包含：

```text
Lookup
├─ alternatives：有序命名备选表集合
│   └─ choiceKey + displayName + LookupDefinition
├─ defaultChoiceKey
└─ modelParameter：是否声明为数值参数之外的 Lookup 选择参数
```

约束：

- 至少存在一组备选表，defaultChoiceKey 必须指向现有项。
- 每组 LookupDefinition 独立满足现有 X/Y 等长、至少两点、有限值、X 严格递增和 Discrete 末段约束。
- 不同备选表可以有不同 X 网格、Y 值和 LookupKind，不要求对齐。
- choiceKey 是持久、稳定且不随列表排序变化的身份；displayName 用于界面和报告，不能用数组下标或 double 代替选择。
- choiceKey 是非空、去除首尾空白后仍与原值相同且在同一个 Lookup 内唯一的不透明字符串；不作为公式标识符规范化。displayName 必须非空，允许重复，因为显示名不是身份。
- 编辑 displayName、排序或 X/Y 内容时保留 choiceKey；新增项由调用方提供尚未使用的稳定 choiceKey。
- 删除当前默认项时，用户必须在同一原子编辑中选择新的默认项；不能静默按列表首项替换。最后一组备选表不能删除。

### 2.2 单一表示与旧单表迁移

- 独立 Lookup 在模型内只保存 LookupAlternatives；当前默认表是从 alternatives/defaultChoiceKey 派生的只读查询，不另存第二份 LookupDefinition。
- Variable/Flow 的内联 Lookup 继续只保存单一 LookupDefinition，不获得备选表、默认选择或选择身份。
- Document 对两类元素提供统一的当前 LookupDefinition 只读入口，供既有公式分析、编辑器、普通执行和导入导出使用；调用方只能在调用栈内即时使用返回指针。
- 旧 QDS、MDL/XMILE 导入和旧 ElementSnapshot 中的独立单表在 Document 边界迁移为一组备选表：choiceKey=`default`、displayName=`Default`、defaultChoiceKey=`default`。迁移后 capture、undo/redo 和再次保存只使用新表示。
- 既有单表编辑入口只替换当前默认项的 LookupDefinition，保留其 choiceKey、displayName、其它备选表和默认选择；完整备选表编辑必须通过同一个原子 Document 编辑完成。

### 2.3 Document、Plan 与 Request

- Document 是备选表、默认选择和参数角色的唯一可写权威。
- Plan 继续只保存 LookupLayout、调用结构和固定下标，不保存备选表集合或当前选择。
- 每次执行固定选择身份及解析后的不可变 SimulationLookupValues；运行期不按显示名查 Document。
- Run 级 DataInitializer 使用同一初始选择生成派生 Data，普通公式与派生 Data 不在 Run 初始化时混用不同选择。
- Interactive 后续 LookupShock 产生新的当前运行时 LookupValues，并以同一外部分析数据重新计算、直接覆盖 Session 当前派生 Data；不保留旧派生 Data 副本。

## 3. Revision、Run 与持久化

### 3.1 编辑分类

| 变化 | definitionRevision | planRevision | 旧 Run |
| --- | --- | --- | --- |
| 备选表 X/Y 或 LookupKind 内容变化 | 推进 | 不变 | Outdated |
| 备选表增删、choiceKey/displayName 定义变化 | 推进 | 不变 | Outdated |
| Model Parameter 角色变化 | 推进 | 不变 | Outdated |
| 非参数 Lookup 默认选择变化 | 推进 | 不变 | Outdated |
| Model Parameter 的普通选择值变化 | 不变 | 不变 | 不因选择值本身过期 |
| Lookup 元素增删、名称/调用关系变化 | 推进 | 推进 | Outdated |
| 内联 Lookup 添加/移除 | 推进 | 推进 | Outdated |

相同编辑快照不推进 revision。普通编辑和 undo/redo 使用同一 before/after 分类；组合修改包含结构字段时按结构编辑处理。

### 3.2 QDS、MDL/XMILE 与 Run

- QDS 在同一个 Lookup 元素内完整保存备选表、稳定 choiceKey、显示名、默认选择和参数角色，不拆成多个平行 Lookup 元素。新格式使用 `<alternatives default="...">`，其中每个 `<alternative key="..." name="...">` 包含一个既有 `<lookup>` 定义；内联 Lookup 的 XML 不变。
- QDS 读取独立 Lookup 时，alternatives 与旧单表 lookup 只能存在一种；旧单表按 2.2 节迁移。重复 key、空显示名、未知默认 key、空集合和非法表定义均使读取失败，不按列表首项修复。
- MDL 只有导入，导入的独立 Lookup 按 2.2 节成为单备选表。XMILE 导入同样建立单备选表；XMILE 导出仅在每个独立 Lookup 都只有一组备选表时可无损继续，存在多组备选表时明确报错并停止导出，不静默只导出默认表，也不在本期增加厂商扩展。
- `.qdsrun` 对 Lookup Model Parameter 至少保存选择身份，供当前严格 revision 边界下的 Apply/Compare 使用。
- Run 执行期间固定实际表内容，但本功能不自动扩张为完整 Lookup 内容归档或完整 Runs 差异分析。
- Apply Model Parameters from Run 恢复匹配的 Lookup 选择及数值参数，不恢复非参数默认选择。
- Compare Parameters 对 Current Run 显示备选表显示名/选择身份，不计算选择的数值差值或均值。

## 4. 普通 Run 与 Live

### 4.1 普通 Run

每次 Run 使用当前初始选择：

1. 解析选择并固定实际表值。
2. 建立该 Run 的当前派生 Data。
3. 执行普通初始化和积分。

外部原始 Data 已在本次分析开始时读取；Lookup 选择不重读文件。

### 4.2 Live

Live 从开启到关闭是一次分析，外部文件只读取一次。Lookup Model Parameter 通过 ComboBox 等选择控件改变时：

- 建立一个新 Run，而不是修改活动 Worker 的 Request。
- 从 initialTime 完整重算，保持 Live 会话随机种子和 latest-wins 规则。
- 重新生成该 Run 的派生 Data，继续共享分析级外部原始数据。
- 旧 Worker/旧 Snapshot 的结果不被修改，Snapshot 固定其选择身份，但不内嵌外部原始数据或完整派生 Data，也不承诺跨会话重新计算可复现。

非参数 Lookup 默认选择的模型编辑属于定义变化，按 revision/Live 既有规则处理，不冒充参数值变化。

## 5. Interactive LookupShock

### 5.1 资格与事件语义

- Model Parameter 角色控制普通画布/Live 和分析参数资格，不控制 Interactive 当前值编辑；同样，LookupShock 不以 Model Parameter 为额外前提。
- 任何具有命名备选表的独立 Lookup 都可在 Interactive 中作为预定义选择冲击；没有备选表能力的普通单表 Lookup 不提供该动作。
- LookupShock 是 stepIndex + lookup nameKey + previous/new choiceKey 的类型化事件，不能编码进现有 double SetValue 日志。
- 事件按实际步边界记录；下一次 Forward 的整个实际步及所有 RK 阶段使用新选择，不在一个积分步中途切换。当前点重算和输出更新沿用普通交互输入事务。事件生效时重新计算并直接覆盖当前派生 Data，已经产生的更早状态和输出历史不重写。
- 同一步同一 Lookup 的重复选择按净变化合并；回到 previousChoiceKey 时删除净零事件。同一步不同 Lookup 的选择共同作为该步输入，存储顺序不参与执行语义。

### 5.2 Backward、Checkpoint 与分支

- 初始 Lookup 选择和实际随机种子属于会话初始输入；LookupShock 日志属于当前分支权威恢复依据。
- 执行 Checkpoint 保存当前选择状态及足以按该点输入重新计算派生 Data 的信息，不保存旧派生 Data 副本；这里的 Checkpoint 不是 Run Snapshot。
- Backward 从目标点之前最近的 Checkpoint 恢复，没有可用点时从初始状态开始。先按该点选择重算派生 Data，再重放目标点之前的事件前缀；重放遇到 LookupShock 就重新计算并直接覆盖当前派生 Data。
- 目标之后的事件、输出和缓存按现有分支规则截断；重放不读取外部文件。
- 第 20 步从 Base 切换到 High 后，GET DATA 查询当前派生 Data，因此查询时间 5 或 25 都读取 High 下的结果；已经产生的历史输出不变。若需要过去查询继续返回 Base，则属于另一种历史查询数据机制，不在本功能中支持。

## 6. Sensitivity 与 Monte Carlo

### 6.1 通用 Case 规则

- 只有声明为 Model Parameter 的 Lookup 才进入 Sensitivity/Monte Carlo 参数列表。
- Case 值是稳定选择身份，不是数值索引；每个 Case 固定自己的 LookupValues 和派生 Data。
- 一次分析只读取一次外部文件，所有 Case 共享 AnalysisContext 外部原始数据。
- 设计随机数、选择抽样和 Run 随机种子继续分离；相同设计与种子必须复现选择序列和结果。

### 6.2 Sensitivity

Lookup 参数的一维扰动是分类情景对照：

- 固定其他输入，逐一评估非基准备选表。
- 继续使用现有目标时间序列和比较指标，但结果按备选表命名。
- 不把分类选择强行映射为 lower/upper，不计算最小值、最大值或选择间距。
- UI 可以复用敏感性结果摘要，但必须提供分类情形标签和明确的基准选择。

### 6.3 Monte Carlo

每个 Lookup 参数可配置：

- Fixed：固定一个备选表，默认使用当前选择。
- Weighted Choices：为两个或更多备选表配置非负权重，总权重必须大于零，抽样前归一化。

约束：

- 不连续插值两张表，不计算选择均值、方差或数值分位数。
- Cases CSV 输出稳定 choiceKey 和显示名；参数摘要使用类别计数/比例，目标变量的数值统计协议不变。
- 默认总样本数和进度协议沿用现有 Monte Carlo，不因加入分类参数改变。

## 7. UI 统一原则

- Lookup 编辑器管理备选表、默认选择和 Model Parameter 角色；备选表编辑通过同一 DocumentController/undo 通道。
- Model Parameters 页和画布输入控件对数值参数显示 Slider，对 Lookup 参数显示 ComboBox，二者共享一个逻辑参数集合。
- 参数 Lookup 在画布上使用现有输入强调色，并在未选中时持续显示当前备选表显示名。
- 画布 Parameter Panel 已按独立 UI 实施设计复用既有 SliderGroup/QDS 成员表示，统一承载数值 Slider 与 Lookup ComboBox；内部类型改名仍不属于本功能。
- Interactive LookupShock 复用选择控件，但事件进入会话日志，不写 Document 默认选择。

## 8. 非目标与停止规则

本设计不自动实现：

- 内联 Lookup 多备选表；
- 两张表的连续 morph、权重混合或 X 网格自动对齐；
- 任意 X/Y 点的运行时编辑；
- 按时间分段保存派生 Data 历史、让 GET DATA 过去查询固定返回旧选择的动态数据机制；
- 外部文件逐 Case 抽样或自动文件监听；
- 完整 Lookup 内容 Runs 差异分析；
- Data/Lookup 参数角色向 Stock 初值等既有规则的其它扩张。

任何实现若发现需要修改“分析级外部数据”“LookupShock 重算并覆盖当前派生 Data”“GET DATA 查询当前数据”或“Checkpoint + 日志恢复而不保存旧副本”的边界，必须停止并先复审对应设计，不能凭当前缓存或 Runner 结构继续推导。

## 9. 分阶段实施与验收

建议按单一功能门禁拆分：

1. 独立 Lookup 命名备选表、QDS、普通 Run 和 revision 规则。
2. Lookup Model Parameter、Live、Apply/Compare 和基础选择控件。
3. Interactive LookupShock、日志、Checkpoint、分支与回放。
4. Sensitivity 分类对照和 Monte Carlo 加权分类选择。

各阶段按适用范围累计验证，后续阶段不得削弱前置断言：

- 多组不同 X 网格/LookupKind 的定义校验、默认选择、增删改和 undo/redo。
- Plan 编译数、双 revision、Run Outdated 和旧 Request/Worker/Snapshot 隔离。
- 普通公式与 Run 初始派生 Data 使用相同选择；外部文件每分析只读一次。
- Live 完整重算和随机种子、Interactive 事件前后/回退/回放、MC 选择序列复现及 Sensitivity 分类标签。
- QDS 往返、MDL/XMILE 信息丢失诊断、Apply/Compare 和 Cases CSV。
- Profile 记录选择解析、DataInitializer 次数和 self-time、每分析文件读取、Live 多次重算及多 Case 分配；不得通过共享错误基准派生 Data 获得性能收益。

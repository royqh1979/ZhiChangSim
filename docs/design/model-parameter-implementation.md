# Model Parameters 实现设计

状态：实现设计，依据已评审的 [Model Parameters 顶层设计](simulation-inputs.md) 编写。实现在一个功能分支完成 Core→I/O→App→测试/profile 的单一垂直迁移，不保留旧角色或平行输入通道。

## 1. Core 表示与不变量

- `ScalarLiteralTargetKind` 枚举 `LiteralVariable / StockInitialValue / ConstantFlow`，只描述数值来源，不表示参数角色。
- `ModelElement` 保存 `modelParameter=false` 和可选 `parameterRange`。Document 查询统一提供目标类型、Literal 值和参数角色。
- 不变量由 Document 全部写入口保证：
  - `modelParameter=true` 必须对应无维度有限数值 Literal，并具有合法 Parameter range。
  - `modelParameter=false` 不保存 Parameter range。
  - 参数目标的公式/维度/类型修改若会破坏 Literal 条件，写入口拒绝且不修改对象。
- `setModelParameter(true)` 只为合法 Literal 启用，并生成缺省 range；`setModelParameter(false)` 同时清除 range。单独设置 range 只对参数有效。
- ElementSnapshot 完整携带两个字段；复制、apply/restore 和 undo/redo 使用同一校验。显式非法 Snapshot 失败，不自动修复。
- 原生新建默认 false。MDL/XMILE 导入共享一个快照默认转换函数：Literal Variable 设 true 并补 range，Stock/Flow 保持 false 且无 range。

## 2. 修订与不可变运行输入

- 使用完整 `SimulationLiteralValues`，包含三类 Literal 执行值，含非参数固定定义。
- Plan 保存 `EntityId → ScalarLiteralTargetKind`，不保存 modelParameter。Model Parameter 角色变化推进 `definitionRevision` 并使旧 Run 过期，但不推进 `planRevision`，仅角色变化不触发 Live；Parameter range 不推进任何 revision。
- Model Parameter 数值变化不推进任何 revision，只发出 `evaluationRequired` 并复用 Plan。非参数 Literal 数值变化推进 `definitionRevision`，但 `planRevision` 不变，旧 Run 过期而 Plan 继续复用。
- 普通 Run/Live 的请求从当前 Document 收集完整 Literal 值表。同步 Runner 缺省值也从 Plan 的三类 Literal 公式建立。
- 编译时三类目标均保留 StateSlot：
  - Literal Variable 和 Constant Flow 不生成公式任务。
  - Literal Stock 初值不生成 initialEquation 任务，但仍建立 Stock↔Flow 绑定和积分输出。
- output producer、Binder、依赖裁剪和 Scheduler 全部使用同一目标表，不能只跳过最终求值。
- Execution 初始化前一次填值；Stock 初值之后不再重置，Variable/Flow 固定槽全 Run 保持。
- 既有 Interactive 只作回归：完整 Literal Values 随初始快照进入会话，Stock 初值不得进入逐步恢复通道；全部合法标量共用当前值输入资格，参数角色不影响该资格。

## 3. Sensitivity 与 Monte Carlo 边界

- Document/Controller 在参数编辑和启动边界验证显式参数均为当前 Model Parameter；Worker 不读取 Document。
- Core 执行器只接受 Plan 中存在的三类 Literal 目标和完整值表，不持有另一份角色缓存。
- ExperimentMatrix 每个 Case 复制完整 Literal Values，只修改显式参数；Sensitivity 同样从完整基准值建立上下 Run。
- 取消角色或失去 Literal 资格后，既有 Range/Distribution 保留但 Controller 启动校验失败，不静默删行或跳过。
- Compare Parameters 比较 Current Run 的三类 Model Parameters；Run tooltip 和 `.qdsrun` 继续使用完整 Literal Values 及目标类型，二者范围不得混淆。

## 4. I/O

- QDS 当前格式在模型元素写 `parameter=true/false`，仅参数写 range；画布 Slider 面板成员统一为 parameter IDs。不提供旧 QDS 或旧 literal 成员专用读取分支。
- QDS 显式非法组合读取失败。参数公式仍只保存 source，不保存第二份数值。
- MDL 保留 Literal Variable 已有合法 range；Stock/Flow range 警告行为不变。三类 Literal 都经过共享导入默认转换。
- XMILE 只读写标准公式，不写参数/range 扩展；导入按同一默认转换。
- `.qdsrun` 变量元数据以 Literal 目标类型取代布尔 literal，Literal 值表包含三类值；读取兼容只负责 Run 文件自身版本，不与 QDS 迁移混用。

## 5. App 结构

- 新增 Simulation Settings 的 Model Parameters 页，批量读写同一 Document 属性。
- ModelElementEditorDialog 只在 Name/Type 下方公共属性区提供 Model parameter；原 Simulation range 页更名 Parameter range，只编辑范围。交互式仿真不再有逐元素权限复选框。
- 现有 ScalarLiteralSlider 系统性泛化为 ModelParameterSlider，一个实现服务元素和面板，不建立三个类型子类。
- 元素 Slider 对 Lock + 单选 + Model Parameter 生效；Flow 锚定名称标签。画布参数值/颜色只作用于 Model Parameter。
- 画布 Slider 面板成员改为 parameter IDs，新建/Settings 只列 Model Parameters；失效成员显示不可用并禁用。元素与全部面板共享 Document 值和 range。
- Controller 统一值写回按目标类型选择主公式或 initialEquation，所有 Slider 共用一个 undo 宏路径。

## 6. 测试与迁移策略

先更新/新增测试表达新语义，再实现：

- Document 三类资格、原生默认非参数、Literal 约束、角色/range 生命周期和失败原子性。
- 三类 Run 结果、Plan 复用、缺省/缺失/非有限值和既有 Interactive 回归。
- QDS 当前格式、MDL/XMILE 默认转换和非法 QDS。
- 两个参数配置入口、无逐元素 Interactive checkbox、元素 Stock/Flow Slider、多个画布 Slider 面板同步及失效成员。
- Sensitivity/Monte Carlo 混合参数、取消角色后的启动失败、历史结果不变。
- Run/Snapshot/.qdsrun/tooltip 的完整 Literal Values。

现有测试夹具中，原生 Literal Variable 若需要 Slider/实验资格，必须显式声明 Model Parameter；不得靠保留旧自动识别来让旧断言通过。

## 7. Profile 与完成门禁

基线已在生产修改前记录：`profile-simulation 1000` 的 Literal full/reused 为 89.9771/2.5109 ms，编译次数 1000/1，checksum 9000；`profile-slider-groups 10 20 100` 的目标刷新 1000、其它刷新 0，compilation revision 不变。

实现后扩展固定 profile：

- 三类参数各连续改值并 Run，输出编译次数、Run 时间、checksum。
- 混合参数 Sensitivity/Monte Carlo 校验 Case 输入和编译次数。
- 一个参数绑定元素 Slider 与多个画布 Slider 面板，记录目标/非目标刷新和面板重建次数。

前台运行 Release profile，再执行 Release 后 Debug 的 all-test-targets 与完整 CTest。XMILE 修改额外开启 `QDS_ENABLE_XMILE_CORPUS_TESTS` 跑全量语料。完成后自审并停止等待用户审核，不自动提交、合并或推送。

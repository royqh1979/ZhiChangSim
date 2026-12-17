# 实时仿真设计

状态：已定稿（6A/6B 均已实现并完成双构建回归，待合并）。功能定位见 [参数扫描、分布计算与优化设计](parameter-experiments.md) §1.1：交互式实时模拟是机理理解的首要工具，参数扫描负责系统覆盖，两者双向连接。

## 1. 定位与范围

用户在画布上直接拖动输入变量（模型参数）的 slider，图/表格随取值变化实时重算并重绘，随手探查模型行为的方向、量级、非线性和阈值位置。

首版范围：

- 复用现有单变量 `ModelParameterSlider`（画布上选中输入变量时出现）；持久画布 Slider 面板 集中布置留待 6B。
- 实时结果以临时曲线叠加进各 Chart 画布对象，Run results 对话框的 Graph/Data/Causes Strip 显示实时 Run 本身；Chart/画布 Slider 面板 的对象模型、Run 图例和多 View 边界见 [可视化工作区、Run 管理与多 View 设计](visualization-workspace.md)。
- **随时建立快照**：把当前实时 Run 提升为命名 Run，冻结当次输入与结果（见第 5 节）。
- 画布上输入变量以颜色与普通变量区分，且未选中时也直接显示当前数值。
- 与参数扫描的两个连接点（见第 7 节）。

### 1.1 实施阶段拆分

为遵守单功能门禁，上述完整目标按两个垂直阶段实施，不在一个审核批次中混合：

- **6A 实时仿真（本次实施）**：复用现有单变量 ModelParameterSlider，完成 Live 模式、latest-wins、会话种子、临时结果身份、Canvas Chart/Table 实时显示、快照、输入变量颜色和未选中数值显示。保留 Constants Dock，不实现持久画布 Slider 面板，不实现参数扫描 UI 连接。
- **6B 持久画布 Slider 面板（本次实施）**：实现 View 私有 SliderGroupDefinition、集中控件、布局/Layer/QDS/undo、同参数同步，并在验收后移除 Constants Dock。每个 View 可创建任意多个面板；同一参数可出现在同 View 的不同面板和不同 View 中。紧凑布局、公共右键、勾选配置及共享 CanvasWidgetItem 几何见 [画布 Slider 面板设计](slider-groups.md)。6A 的 SimulationController 会话和 Chart 显示接口直接复用，不建立第二套实时执行通道。

第 7 节参数扫描连接属于后续对应 UI 功能，不属于 6A 验收边界；没有已实施的扫描结果对话框时不创建占位入口。

本期不做（won't this time，均列为后续阶段而非放弃）：

- 任意 Widget 画布容器或通用仪表盘；首版持久对象只有 Chart 与 画布 Slider 面板。
- 快照输入值回写（把某快照的参数值写回 Document/滑块）；首版快照只冻结，不恢复。
- 结构编辑期间的实时重算。
- Lookup 命名备选表的任意运行时 X/Y 编辑；命名备选表核心/QDS 已实现，Live ComboBox 由独立的 [Lookup 参数与备选表 UI 设计](lookup-parameter-ui.md) 分步实施，仍复用本文的同一会话与执行通道。
- 拖动过程录制/回放。
- Stock 初值和 Constant Flow 的 Model Parameter Slider；后续扩展只具有运行前固定参数语义，见 [Model Parameters](simulation-inputs.md)，不得在当前时间续算或充当 Interactive 当前值覆盖。

## 2. 技术前提（已验证）

- Model Parameter 值是 `SimulationRunner` 的运行时 Literal 值（`SimulationLiteralValues`），不编入 Plan；改参数只发出 `evaluationRequired` 通知，不推进 `modelDefinitionRevision` 或 `planRevision`，缓存 Plan 直接复用，历史 Run 仍保持 Current，拖动不重编译。非参数 Literal 数值变化属于模型固定定义编辑，推进 modelDefinitionRevision、使旧 Run 过期，但可继续复用 Plan。
- 典型模型 1000 步单次 Run 约 0.85ms（参数实验执行器 profile），低于 60Hz 拖动的帧预算；实时性瓶颈在 Worker 调度与重绘，不在积分循环。
- `ModelParameterSlider` 已实现按拖动手势合并 undo 宏（sliderPressed/Released 包一个 macro），实时改动不污染撤销栈粒度。
- Plan 期已完成引用绑定、固定布局与上下文复用（docs/profile/simulation-hotspots.md 四个阶段），无需为实时性另建执行路径。

## 3. 会话与执行语义

### 3.1 模式开关

Simulation 菜单/工具栏新增 checkable QAction `Live simulation`（objectName `liveSimulationAction`，独立图标）。打开即开始会话并强制进入 Lock model，关闭即结束会话；会话全程禁止通过工具栏、菜单或画布右键解锁，而不只是 Worker 在途时禁止。工具栏中 Live 位于 Cancel 前；Live 开启期间 Cancel 始终可用，点击同时结束 Live 会话并取消在途 Worker，普通命名 Run 的取消语义不变。画布几何、模型结构和公式编辑仍受 Lock 限制，Chart Settings 的变量/类型/样式作为分析配置仍可使用。slider 在锁定时出现，模式开关同时控制"值变化是否触发实时 Run"和结果叠加显示。

### 3.2 实时 Run 触发

会话开启期间，`ChangeNotification::evaluationRequired` 为 true 即请求一次实时 Run。任意 Literal 实际数值变化或 planRevision 推进都会设置该事实；Model Parameter 角色-only、Parameter range、布局和无实际变化的编辑不触发 Worker。输入变化复用 Plan，Plan 内容变化使旧 Plan 失效。

- **软实时边界**：Live 表示输入变化后尽快自动重算并只保留最新结果，不承诺硬实时截止期限、固定帧率或每次中间值都产生一个 Run。
- **Latest-wins 合并**：同一时刻至多一个在途实时 Worker；新请求到来时协作式取消在途 Worker，立即以最新参数快照启动新 Run，不排队积压。
- **可被显式任务抢占**：会话期间启动命名 Run、参数扫描或 Sensitivity 时，Controller 先取消在途实时 Run 再执行显式任务，不报"已有运行"错误；显式任务进行期间的实时请求直接丢弃，下一次值变化重新触发。
- 实时 Run 使用与普通 Run 相同的 QThread/Worker/generation 机制；`isBusy()` 在在途期间为 true（毫秒级瞬态），不为此引入第二执行通道。
- 结构编辑（planRevision 前进）后下一次实时请求走正常重编译路径，不特判。

### 3.3 会话种子

会话开启时从时钟生成一个 quint32 会话 Run 种子，会话期间全部实时 Run 共用，使含随机函数的模型在拖动中噪声可复现、参数效应可隔离（与扫描的 Run 批次种子同理）。关闭会话即丢弃，不持久化，不进入结果元数据以外的任何状态。

### 3.4 结果身份

实时 Run 是临时、无名的：`shared_ptr<const SimulationRun>` 经独立信号 `liveRunReady` 发布，不进入 RunCatalog 的命名 Run 集合，不修改 `lastRun()`/`lastRunName()`，不参与过期判定。图例显示名固定为 "Live"。会话关闭时丢弃当前实时 Run。实时 Run 可随时经快照提升为命名 Run（第 5 节）。

## 4. 结果呈现

- Chart 画布对象：实时曲线作为各 Chart 图例中的独立 `Live` 项叠加在该图已选命名 Run 之上，使用固定区分色与虚线样式；每次 `liveRunReady` 整体替换上一条实时曲线。每张 Chart 是否显示 Live 独立设置，缩放/平移状态不因实时更新而复位。Live 中可通过既有 Chart Settings 改变量、类型或样式；这些纯 Chart 修改不推进任何模型定义/Plan revision、不启动额外 Worker，而是用当前 Live Run 立即重绘。
- Run results 对话框：当前 Live Run 可用时，Graph、Data 和 Causes Strip 同时显示 Live 与全部已勾选命名 Run，状态行标识 Live；Graph/Causes 的命名序列先添加、Live 最后添加，Data 和 Compare Parameters 保持 Live 在前。会话关闭恢复局部选择的命名 Run。隐藏的结果对话框不为每次 Live 更新重建图表和表格，重新显示时一次性同步当前状态；只有可见对话框持续实时刷新。左侧 Run 列表把 Live 置顶为始终勾选、不可取消勾选的临时项，但不改变 Loaded、不进入 RunCatalog。Compare Parameters 仅在 Live 满足同一 Current 门禁时把它作为一个参数值列，不设基准、不计算 Difference；关闭 Live 后移除该列并恢复命名 Run 比较。
- **Run 输入悬停提示**：Chart 图例、Run results 数据集与 Run 管理器 Loaded 条目悬停时，tooltip 列出该 Run 的**全部 Literal Values（含非参数固定定义）**，随后列出 Lookup Model Parameters 的命名选择；名称和数值使用 HTML 富文本。能够访问当前 Document 时，与当前值/choiceKey 不同的项用区分色高亮，基准随拖动变化；Run Manager 无当前 Document 上下文时只展示历史记录。列表过长时超出部分省略并显示总数。命名 Run、快照和实时 Run 都适用同一共享 helper；Live 只在 Chart 图例和 Run results 临时项出现，不进入 Run 管理器。
- 会话关闭、文档替换或编译失败时移除实时曲线；编译失败沿用现有 `compilationFailed` 诊断通道，不弹额外错误框。

## 5. 快照

快照把当前实时 Run 提升为命名 Run，是探索过程的"冻结帧"：

- **建立时机与入口**：会话开启且当前存在成功的实时 Run 时可用；入口为 Simulation 菜单/工具栏的 `Take snapshot` action（objectName `snapshotAction`）。
- **语义**：当前实时 Run 以自动生成的名称（Snapshot1、Snapshot2…，会话内递增、不与现有命名 Run 冲突）进入 RunCatalog 的命名 Run 集合，此后与普通命名 Run 完全同等：可由各 Chart 图例独立选择、由模态 Run 管理器管理、参与 Compare Parameters 和过期判定。`SimulationRun` 元数据已记录当次全部 Literal Values 和 Lookup 选择身份/显示名，因此快照同时冻结数值参数、Lookup 选择、固定定义值与结果曲线，不需要第二套快照数据结构。
- **不修改 Document**：快照只是结果登记，不进撤销栈；建立后探索继续，实时曲线继续随拖动替换，已快照曲线作为命名 Run 保留。
- **会话边界**：快照属于文档会话而非交互会话——关闭交互模式不影响已建立的快照；文档替换时随 RunCatalog 一起清空。
- **持久性**：快照提升后即命名 Run，其落盘、重开文档后的列出/加载、重命名/删除统一由 [Run 持久化设计](run-persistence.md) 提供，本功能不含持久化特例。
- 快照来源是会话种子驱动的实时 Run；含随机函数的模型中，快照曲线是该会话种子下的一个实现，不构成噪声分布证据。

## 6. 画布外观

- Model Parameter 的名称使用专用颜色（`DiagramPalette::ModelParameterColor`），与普通元素区分；Literal Variable、Stock 初值和 Constant Flow 均适用。Lock/Live 下单选参数显示元素 Slider；Parameter range 是必需的有效模型元数据，不再为无 range 的 Literal 创建临时 Slider。
- Literal Variable 与 Stock 初值在名称下方显示参数值，Constant Flow 在名称附近显示固定流量；未选中时也显示，字号不缩小。选中原有 hover/选中样式不变，非参数不使用参数专用外观。
- 数值随 `diagramUpdated` 变更通知刷新（与 Slider 写入 Document 的通知同一路径），不另建刷新通道。已选元素的 `updated` 通知同步 Slider 代理，使首次声明参数、Parameter range 变化、参数资格失效/恢复和数值行几何变化都能立即显示、隐藏或重定位，不要求重新选择。
- 颜色和数值显示恒常启用，不随交互模式开关切换：建模期同样可见，避免两套渲染规则。

## 7. 与参数扫描的连接

- **扫描 → 交互**：扫描结果对话框选中 Case 后提供 "Explore interactively"，把该 Case 的全部参数值经 DocumentController 一次 undo 宏写入 Document，开启交互会话并立即触发一次实时 Run，用户从该点继续拖动。
- **交互 → 扫描**：扫描设置对话框的自定义列表支持"加入当前值"，把画布当前参数值追加为该参数的列表项；Range 来源支持"以当前值为中心"预填。
- 两个方向都只经 Document 当前值和 ExperimentSpec 传递，不共享内部状态；扫描结果保持不可变。
- 曲线叠加复用第 4 节机制：扫描结果对话框内图表可同时显示选中 Case 与实时曲线，不需要新图表类型。持久 Chart 首版只直接引用命名 Run 与 Live；需要长期保留的 Case 必须显式提升为命名 Run，不隐式持有实验对话框结果。

## 8. 集成要点

- `SimulationController` 新增 `setLiveSimulationEnabled(bool)`、`liveSessionSeed()`、`liveRunReady` 信号和内部 latest-wins 请求合并；实时请求载荷复用普通 Run 的 Plan + 参数快照，无 runName/覆盖语义。
- MainWindow 持有模式 action，SimulationController 直接根据 `documentChanged` 的 `evaluationRequired` 请求实时 Run；不使用独立 Live 输入 revision。文档替换/关闭时自动关闭会话。快照 action 由 MainWindow 持有，调用 `SimulationController` 的提升入口（取当前实时 Run、分配 SnapshotN 名称、登记 RunCatalog 并发目录变更通知），仅在会话开启且有成功实时 Run 时启用。
- 各 Chart 画布对象接收 `liveRunReady` 维护自己的实时叠加曲线；它们只读共享 Run 值，不各自创建会话或 Worker。Live 与当前勾选的命名 Run 同时显示，Live 图例固定置首，命名序列先添加而 Live 最后添加并覆盖其它曲线；Run results 使用同一顺序和 RunPresentation。非活动 View 的 Chart 不持续重绘，激活时刷新。每个成功 Live 结果都在当前 View 没有 Graph 类型画布 Chart 时自动打开 Run results，位置避开活动 Slider；用户上次关闭不抑制后续结果的自动打开。
- 画布 Slider 面板 通过 DocumentController 编辑同一参数值，组成员、布局和 Layer 归属持久化；所属 Layer Locked 禁止编辑，全局 Lock model 下仍遵循 Slider 例外。
- 用户可见字符串全部 `tr()` 英文，中文只改 TS；新增图标登记 icons.qrc。

## 9. 测试与 profile

新增 `tests/app/TestLiveSimulation.cpp`：

- 模式开关：开启后参数变化触发实时 Run，关闭后不触发；会话期间 `compilationCount` 不因纯参数变化增加。
- 合并协议：快速连续多次值变化后实际 Run 数小于变化数，最终曲线对应最后一次取值。
- 隔离性：RunCatalog 命名 Run、lastRun、过期判定不受实时 Run 影响；显式 Run/扫描抢占实时任务且不报错。
- 随机模型：同一会话内相同取值的两次实时 Run 逐值一致；新会话种子更换。
- 快照：建立后进入 RunCatalog 且名称不冲突、元数据含当次参数值、实时曲线继续替换而快照曲线保留；无实时 Run 或会话关闭时快照 action 禁用；快照不产生撤销项；关闭会话后快照仍可用。
- 画布：输入变量颜色与普通变量区分；未选中输入变量显示当前数值；slider 拖动后未选中项数值同步刷新；非参数元素无数值行。每个成功 Live 结果在当前 View 无 Graph 时自动打开 Run results 且不遮挡活动 Slider，用户上次关闭不抑制后续自动打开。
- 画布 Slider 面板/Chart：组配置和图配置参与 QDS 与 undo/redo；同 View 多面板及同一参数多组同步；Layer Locked 禁止组编辑，全局 Lock 仍允许值编辑；各 Chart 的 Live 显隐独立，非活动 View 不重复重绘。
- Run Literal 值 tooltip：列出全部 Literal Values（含非参数固定定义）；与当前文档值不同的项高亮；命名 Run、快照、实时 Run 行为一致；拖动后 tooltip 基准跟随当前值。
- 生命周期：文档替换、关闭会话、销毁顺序下无悬挂更新。
- profile：在 `docs/profile/` 新增交互式小节，模拟 N 次连续值变化，测量单次更新端到端延迟（请求→Run→发布→重绘）的分布，Release 前台运行并记录负载规模与结论；完成后 Release 后 Debug 全量回归。

## 10. 后续候选：快捷时间控制（未评审）

- 评估在模拟工具栏或结果区提供结束时间和积分步长的快捷编辑入口，避免每次探索都打开完整 Simulation Settings。完整设置对话框仍是时间单位、SAVEPER、积分方法和随机种子的权威入口，快捷控件只覆盖高频字段。
- 需要单独确定：控件与 Document/SimulationSettings 的双向同步、undo 宏粒度、非法值和 SAVEPER 联动、运行中禁用还是只影响下一次 Run，以及交互会话中修改后如何按 latest-wins 触发新实时 Run。活动 Worker 的不可变请求不得被就地修改，历史 Run 设置不得被重写。

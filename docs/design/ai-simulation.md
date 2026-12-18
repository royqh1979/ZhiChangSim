# AI 仿真与后续分析实施计划

状态：阶段 C（普通 Run）、D（Monte Carlo）和 E（Sensitivity/模型解释）均已实施；最终 Release、Debug 全量 CTest 均为 62/62，各阶段专项 Profile 已记录。F 类后续方向未实施。前置基础见 [DocumentEditor 职责设计](document-editor.md)，AI 首个编辑闭环见 [AI Headless App](ai-headless-app.md) 和 [AI 编辑协议](ai-editing-protocol.md)。本文只确定阶段、职责和验收边界；普通 Run 的详细协议及共享运行协调层迁移计划将在对应阶段单独定稿。

## 1. 目标与基本原则

AI 仿真的目标不是复刻 GUI，而是完成：

```text
当前 Document → 可复现 Run / What-if → 结构化结果
              → 分布与敏感性分析 → 解释模型行为
```

基本原则：

- 运行当前 Editor 中的最新模型，包括尚未保存的修改；Run 不保存 QDS、不改变 dirty/nativePath。
- 普通 Run 使用不可变输入快照和不可变结果，后续编辑不篡改历史 Run。
- AI 只需要模型语义、执行、统计和诊断，不需要 Widget、画布选择、ProgressDialog 或 Qt Charts。
- GUI 与 AI 必须共享 Plan 准备、外部分析数据、Run 执行和取消语义，不能各写一套引擎。
- 每阶段独立完成实现、测试、Profile、Release 后 Debug 全量回归和自审，然后停止等待审核。

## 2. 总体阶段

| 阶段 | 交付 | 依赖与审核边界 |
| --- | --- | --- |
| A | DocumentEditor：唯一写入口、可选历史、dirty、双 revision、文件生命周期、Qt 信号 | 先完成结构迁移并单独审核 |
| B | AI QDS 新建/打开/编辑/校验/保存和 modeling skill | 只基于已审核的 DocumentEditor |
| C | 共享普通 Run 协调层 + AI 普通 Run/What-if/结果查询 | 本文重点；详细设计评审后实施 |
| D | AI Monte Carlo 分布计算 | 复用阶段 C 的 AnalysisContext/Plan/Worker |
| E | AI Sensitivity 与模型解释工具 | Sensitivity、因果/Loop/Units 分项审核 |
| F | 声明式外部冲击、参数网格/LHS、持久化导出等 | 后续方向，不预先扩大当前范围 |

阶段 C 不等待 D/E/F，也不顺带实现它们。

## 3. 阶段 C：共享普通 Run 协调层

### 3.1 当前边界

Core 已提供 compileSimulation、SimulationRunner、不可变 SimulationRun 和实验算法；IO 提供外部数据加载。当前 SimulationController 还持有：

- SimulationPlanCacheKey 和 Plan/DataOptions/LookupValues 缓存；
- 每分析外部数据快照及读取计数；
- SimulationRunRequest、Worker/QThread、取消和 generation；
- Named Run、RunCatalog、Live、Interactive、Workbench 和 GUI 展示状态。

AI 不应链接整个 SimulationController，也不应在 src/ai 复制前半部分。阶段 C 先建立无 UI 的普通 Run 协调层，正式名称和公开接口在详细设计中确定。

### 3.2 目标职责

无 UI 协调层负责：

- 从 DocumentEditor 固定本次 Analysis/Run 的定义、revision、设置和外部数据基准目录。
- 以 modelPlanRevision + assertionCheckingEnabled 等正式键准备和复用 Plan。临时 SimulationSettings 覆盖必须进入有效 Plan 缓存身份，不得复用旧时间步长/积分方法的 Plan；数值参数、Lookup choice 和 randomSeed 覆盖不触发重编。
- 每次新分析加载一次外部数据，分析内共享；每个 Run 初始化自己的派生 Data。
- 组合默认 Literal、临时 Model Parameter 覆盖、Lookup choice 和 randomSeed。
- 在 Worker 中执行 Core SimulationRunner，支持协作取消和过期回调隔离。
- 一次性发布不可变 SimulationRun，不依赖 Document/Editor 指针继续存活。

GUI SimulationController 保留 Named Run 持久化、RunCatalog、Live/Interactive、Workbench 和显示逻辑，并迁移到共享普通 Run 协调路径。AI 使用内存 Run Store，不自动写 `.qdsrun`。

迁移边界和同场景验收见 [AI 普通 Run 共享协调层重构计划](../history/2026-12-17-ai-simulation-done.md)；不顺带迁移 Live/Interactive。

### 3.3 首版 AI 执行政策

- 每个 documentId 同时最多一个活动普通 Run；不同文档可独立运行。
- 请求建立后固定不可变快照。首版运行期间拒绝同一文档的编辑/load/import/close，允许状态查询和标准取消；其它文档不受影响。
- 完成或取消后解除 busy。RunCoordinator 的结果信号只表示结果已经发布，AI 同步普通 Run/Monte Carlo/Sensitivity 必须同时取得结果并等待协调器 `isBusy()==false`（QThread 收尾完成）后才返回，保证紧接着的下一次分析不会被旧线程拒绝。已完成 Run 随后续模型编辑标记 Current/Outdated，但始终可查询。
- 编译失败返回结构化 Issue，不创建虚假成功 Run；执行失败可保留带诊断的 Failed Run；取消不发布部分 Run。
- Worker 不持有 DocumentEditor 的裸指针，不直接响应后续编辑。
- stdout 仍只承载 MCP 帧；状态/进度通知必须是协议消息，日志写 stderr。

## 4. 阶段 C：AI 协议范围

详细 Schema 在 `qds.ai-simulation/v1` 协议中定义，首版工具族：

| 工具 | 作用 |
| --- | --- |
| `zhichangsim.run_simulation` | 运行当前 Document，可带临时设置、参数、Lookup、seed 和断言覆盖 |
| `zhichangsim.list_runs` | 列出当前文档内存 Run、状态、输入摘要和 Current/Outdated |
| `zhichangsim.describe_run` | 返回设置、完整输入、目标元数据、诊断和结果摘要 |
| `zhichangsim.get_run_series` | 按 nameKey、时间范围和游标读取标量/数组序列 |
| `zhichangsim.delete_run` | 显式释放不再需要的内存结果 |

### 4.1 Run 请求

支持且仅支持明确覆盖：

- SimulationSettings 的必要字段覆盖，用于步长复核和方法对齐；不写回 Document。
- 数值 Model Parameter `nameKey → finite number`。
- Lookup Model Parameter `nameKey → choiceKey`。
- randomSeed；缺省时遵守现有 NOISE SEED/系统随机规则。
- assertionCheckingEnabled。
- 可选 label 和结果摘要 targets。targets 只控制首次返回的投影，不改变 Core 完整 Run，也不按 UI Workbench 猜目标。

所有 nameKey/choiceKey 通过当前 Plan/Document 校验，未知或重复输入报错。覆盖值不进入 DocumentEditor 历史，不使 dirty 变化。

### 4.2 Run 结果

- AI runId 是不透明字符串，与 GUI RunCatalog RunId 不混用。
- describe_run 返回实际设置、Literal/Lookup 输入、definitionRevision、状态、时间轴元数据和 Issue。
- 摘要至少包含最终值、min/max/mean、有效样本数和单位；无定义统计明确为 null，不伪造数值。
- get_run_series 同时支持标量与数组：数组返回维度、shape、元素下标和逻辑行主序值；NA 使用 null。
- 大结果分页，页大小和总帧大小受限；切换目标或分页不重新执行 Run、不重新读外部文件。
- 内存 Run 数量/字节超限返回明确错误，由 AI delete_run 或用户决定，不静默删除历史结果。

### 4.3 取消与进度

- 使用 MCP 标准取消通知关联原请求，stdin 读取循环在 Worker 运行期间保持响应。
- 普通 Run 首版至少发布 queued/compiling/running/completed/failed/cancelled 状态。
- 只有 Core 提供真实进度时才报告 determinate percentage，不用时间猜测或虚假进度条。
- 取消与完成竞争、客户端 EOF、documentId 销毁和 app 退出均通过 generation/共享取消状态处理，过期结果不得发布。

## 5. 阶段 C：Skill 扩展

在 modeling skill 已稳定后增加仿真工作流，或新增独立分析 skill，阶段 C 详细设计时二选一：

1. 先确认当前 Document 已校验；运行不需要先保存。
2. 基线与 What-if 使用相同设置和随机种子，除研究变量外不隐式改变其它输入。
3. 每次 Run 记录 runId、实际输入、积分方法/步长和 definitionRevision。
4. 先读摘要，再按需读取序列；不把大数组或全部 Run 一次性倒入上下文。
5. 不把 Outdated Run 当作当前模型结果，不把单次随机 Run 当作分布结论。
6. Run 成功不等于业务结论正确；解释时保留诊断、单位和外部数据边界。
7. 不自动保存 QDS、不自动导出文件、不删除 Run，除非用户任务明确需要。

## 6. 阶段 C：验证与 Profile

### 6.1 自动化

- GUI 与 AI 对同一模型/输入得到相同时间轴和 checksum，普通 Named Run 行为不回归。
- 未保存模型运行、数值/Lookup 覆盖、设置覆盖、seed 复现、Euler/RK4 和 Assertions。
- 标量、数组、NA、外部 Data、派生 Data 和 Unicode nameKey 的结构化投影。
- 编译失败、初始化失败、运行失败、取消、超时、EOF 和不同销毁顺序。
- 运行中同文档写入门禁、其它文档隔离、完成后编辑导致 Outdated，历史 Run 不变。
- dirty/nativePath/QDS/RunCatalog 不被 AI Run 改变，不自动写 `.qdsrun`。
- 真实 QProcess MCP 场景覆盖 run/list/describe/get/delete、分页和标准取消，不只测试内部函数。
- 固定种子和输入比较 GUI/AI 结果；数组逐元素断言，不把首元素当整个数组。

### 6.2 Profile

建立同场景 GUI/共享协调层/AI Release Profile，分别记录：

- Plan 编译次数、外部分析次数、文件读取/解析次数、DataInitializer 次数和实际 Run 数；
- 请求准备、编译、运行、JSON 投影和 MCP 传输 self-time；
- 返回字节数、分页次数、Run 存储与复制、取消/通知次数；
- 重复 describe/get 不得重编译、重跑或重读文件；参数覆盖不得触发无意义重编；
- 大数组分页不得复制完整历史到每个响应。

没有热点证据不做并发 Runner、结果压缩或额外缓存优化。完成后 Release 后 Debug 全量回归并停止审核。

## 7. 后续分析阶段

### 7.1 阶段 D：Monte Carlo

- 直接复用 DocumentEditor 中保存的 MonteCarloSettings 和当前 Lookup alternatives。
- 支持显式样本数、分布、Lookup 权重、design/run seed 覆盖，不修改 QDS。
- 返回成功/失败 Case 数、Summary、分位数和 Time bands；Cases 分页或显式导出。
- 整次实验共享外部分析快照，每个 Case 使用自己的 Literal/Lookup/派生 Data 和 Case seed。
- 不需要 Qt Histogram/Box plot；输出足以让 AI 解释或外部绘图的数据。

### 7.2 阶段 E：Sensitivity 与模型解释

- Sensitivity 支持数值 Literal 和 Lookup 分类情景、五种指标、多目标共享 Run。
- Causes/Uses Tree、Causal Chain、Loop Analysis、Units Check 作为独立结构化分析工具，不依赖画布选择。
- 各能力分别评审和验收，不打包成一个不可审查的大阶段。

### 7.3 阶段 F：后续方向

声明式 External Shock Timeline、Scenario Analysis、参数网格/LHS、Run 文件持久化、CSV/JSON 导出和自动优化均未排期。Interactive Forward/Backward、Live Slider、Snapshot、Canvas Chart 和 ProgressDialog 不作为 AI 兼容目标。

## 8. 当前决策点

实施前只需按阶段评审，不一次性细化全部未来协议：

1. 先评审并实施 DocumentEditor。
2. 再评审 AI 编辑 app/skill 的实际闭环。
3. 阶段 C 开始前定稿共享普通 Run 协调层 history 计划和 `qds.ai-simulation/v1` 详细协议。
4. D/E/F 均不得借阶段 C 顺带开始。

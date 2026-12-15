# 交互式恢复与回放讨论

状态：讨论暂停，未评审为实施功能，未编写实现。本文只保留当前结论和重启该工作时必须重新审查的边界，不构成 Replay 文件格式或 UI 的实施授权。

关联文档：[交互式仿真](interactive-simulation.md)、[What-if / Scenario Analysis](scenario-analysis.md)、[Run 持久化与模态管理](run-persistence.md)。

## 1. 定位讨论结论

曾考虑将 Replay 定义为“可恢复、可复现、可继续编辑的交互实验记录”。讨论后认为该表述混合了不同层次：

- 可恢复是用户价值；
- 可复现是恢复保存点前状态与曲线的正确性不变量；
- 可继续编辑有歧义，应区分继续交互和修改历史。

若未来继续该功能，合理定位应收窄为：**保存并恢复一次交互实验，使用户从保存点或历史步骤继续 What-if 探索；保存点之前必须可复现。** Replay 是内部重建过程，Resume 是用户操作，不需要成为独立持久化对象。

该价值主要适用于包含多步操作、需要跨日期继续或从关键节点重新探索的会话。若模型很小且重新执行几次操作更简单，则不应仅因已有日志和 Checkpoint 就默认实现。

## 2. 不建立平行 Replay 文件

当前 `SimulationRun` 已保存 SimulationSettings、初始输入、Interactive 净编辑历史、变量曲线、状态、诊断和模型 revision；`.qdsrun` 已有完整持久化与管理入口。因此未来恢复功能应优先复用 Run：

- Run 始终不可变，继续用于 Graph、Compare 和结果管理。
- 从兼容 Run 恢复时创建新的可变 Interactive 会话，不编辑来源 Run。
- 新会话再次保存时创建新的 Run，不覆盖来源。
- 不新增 ReplayCatalog、`.qdsreplay` 或独立 Load/Save Replay 文件管理流程。

候选入口是 `Start from Initial State` 与 `Resume from Run...`；此前讨论的 Simulation 菜单 Load/Save Replay、专用 Replay 工具栏按钮和独立回放查看器均未采用。

## 3. 当前 Run 尚缺少的恢复信息

代码核对确认，现有 Run 不能直接保证恢复：

- `InteractiveSimulationSession` 能报告实际随机种子，但 `SimulationRunData`/`RunFile` 尚未保存该实际种子；随机模型不能忠实重放。
- currentStep 没有独立持久化，不能依赖 SAVEPER 采样末点猜测。
- modelDefinitionRevision 目前只是 provenance，重开文档后不能用内存 revision 序号证明计算语义兼容。
- Interactive Snapshot 当前只允许在 stopTime 创建；任意步骤保存需要另行评审。

这些是未来复用 Run 时必须补齐的元数据，不应通过新增平行 Replay 模型绕过。

## 4. 忠实恢复的候选兼容规则

若未来实施 Resume：

- 使用记录中的完整固定 Literal Values，不修改当前 Document；Model Parameters 只是其中可调子集，忠实恢复不能只复制该子集。界面需明确提示当前会话使用记录值。
- 使用记录中实际使用的随机种子，包括最初由系统随机生成的值；换种子属于新的随机实验，不是忠实恢复。
- 公式、初值公式、元素类型、数组维度、Lookup/Data、积分方法等计算语义必须兼容；纯布局、View、注释和 Loop 标记变化不应导致拒绝。
- initialTime、DT、积分方法和 SAVEPER 必须兼容。finalTime 只限制推进终点，可以允许当前 finalTime 覆盖保存点并继续延长；若当前 finalTime 早于保存点则拒绝，不静默截断。
- 恢复期间显示进度和 Cancel，成功后才替换当前状态；失败或取消不留下部分会话。

计算语义签名、跨版本随机算法保证和旧 Run 缺少元数据时的处理仍需专门设计。

## 5. 与 What-if 外部冲击的边界

当前 `interactiveEditLog` 是当前分支的用户编辑历史：Backward 会截断目标之后的记录，下次 Forward 使用保留的分支日志。它不是始终完整有效的外部冲击定义。

What-if 分析需要独立表达 Baseline Inputs 和 **External Shock Timeline**。回退观察不删除未来冲击，再次推进时仍在对应步骤应用。不能把现有 Interactive Edit History 直接改名为 External Shock Timeline，也不能把它不加区分地用作 What-if 输入。

Run 可以分别保存 Interactive Edit History 或 What-if Case 的 External Shock Timeline，但字段和语义必须明确区分。详细设计转入 [What-if / Scenario Analysis](scenario-analysis.md)。

## 6. 当前暂停点

不继续设计自动播放、分支树、Replay 文件管理器或历史表格编辑器。后续若重新启动，应先证明“保存现场并继续交互”的真实需求，再评审 Run 元数据补齐和 Resume UI；当前工作聚焦 What-if 分析本身。

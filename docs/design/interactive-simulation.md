# 交互式仿真设计

状态：已定稿，待实施。

## 1. 定位与既有功能边界

交互式仿真用于理解模型机理：用户逐段推进时间、回退到以前的状态、修改允许交互的 Stock/Variable/Flow 当前值，并观察模型随后如何演化。最终结果可与普通 Run 比较，用于分析手动修改前后的系统行为差异。

它与现有 **Live simulation（实时仿真）** 不同：

- Live 根据 Literal 输入自动重算完整 Run；交互式仿真由用户显式控制每个时间步。
- 交互式仿真启动后只初始化，不自动前进；Forward/Backward 均执行用户指定的步数。
- 本功能不使用 Worker/QThread，动作在 UI 线程同步执行。普通 Run、Sensitivity、Monte Carlo 与 Live 不得和交互会话并发。
- UI 不实现积分、回退或状态函数算法；Core 管理唯一权威执行状态。

## 2. 可交互属性与当前值输入

无维度 Stock、Variable、Flow 增加持久属性 `interactive`，默认 false：

- 属性表示该元素允许在交互会话中编辑当前值，不改变普通 Run、Live 或 Monte Carlo 的公式语义。
- 属性进入 ElementSnapshot、QDS 和 undo/redo；MDL/XMILE 没有对应标准字段，导入默认 false，导出丢弃。
- 属性修改不增加 simulation/compilation revision，不使既有 Plan/Run 过期；活动交互会话根据通知重新建立允许编辑的集合。
- 首版只支持标量。数组交互编辑不作为本期目标，不以数组首元素冒充标量。

`interactive` 是模型分析配置，不是当前值。运行时的 **Manual Input（手动输入）** 只修改当前会话状态：

- Stock 的输入直接替换当前 Stock 状态，之后从该值继续积分，不重跑 initialEquation。
- Variable/Flow 的输入替换当前时刻的状态值，供当前分支使用；下一步 Forward 时仍按普通公式自动计算，输入不是持续覆盖公式的 Override。
- 编辑时不强制重算下游；Forward 按正常依赖顺序求值，刚输入的状态与其它当前状态共同作为输入。Variable/Flow 因而不需要 Clear override，Stock 也不需要恢复初值。
- 手动输入只属于当前交互会话，不写入 Document、公式、QDS 或普通 Run 的 Literal 值表。
- 非交互元素、非有限值和不匹配类型拒绝编辑，不改变执行状态。

普通公式始终是唯一模型定义，手动输入只是会话状态，不形成第二套模型或持续 Override 机制。

## 3. 时间与步进规则

交互控制区提供 Backward、Forward、Forward to End、步数 SpinBox 和当前时间：

- 步数为正整数，默认 1；每一步使用当前 SimulationSettings 的 `dt`，不是 `saveInterval`。
- Forward 连续执行 N 个实际积分步；Forward to End 执行剩余全部实际积分步，最后不足一个 dt 的区间沿用现有短步长规则，恰好停在 stopTime。长任务可取消，不因按钮不同改变积分语义。
- 到 stopTime 后禁止 Forward 但不结束会话，仍可 Backward、改值和形成新分支；到 initialTime 后禁止 Backward。
- Backward 恢复 N 个实际积分步之前的完整检查点；输出采样间隔只决定历史输出点，不决定检查点密度。
- 启动时执行一次初始化并显示 initialTime 状态，不自动执行 Forward。
- 失败步骤不推进时间，保留最后一个有效检查点供修改或回退。

## 4. Backward 的权威语义

**Backward 是恢复仿真状态，不是浏览历史曲线。**

Core 会话持有不可变 Plan、当前可变状态、输出历史以及逐实际步检查点。每个检查点至少包含：

- 当前时间、实际步索引和输出历史长度；
- Stock/Variable/Flow 当前值，包括用户刚输入的状态；
- Delay、CachedValue、IntegratedState、Queue、Conveyor、Depreciation/IRR、Simultaneous/FindZero 等全部运行期状态；
- 随机流状态。

Plan 不复制，检查点只保存可变状态。检查点不能仅保存 `SimulationRun` 时间序列，因为该序列不足以继续正确仿真。

规则：

1. 启动初始化后建立首个检查点，每个成功 Forward 步后建立新检查点。
2. Backward 恢复目标检查点，并立即截断该点之后的检查点、输出历史和编辑日志，行为与 undo/redo 后建立新分支一致，无需用户先手动清除历史或输入值。
3. 修改当前值后若继续前进，也从当前检查点形成新分支；原未来不再保留。已经显式保存的历史结果不随当前日志截断而改变。
4. 没有独立的 Redo 时间线。未修改时重新 Forward 必须依靠恢复的状态得到相同结果，而不是回放旧曲线。
5. 检查点只在当前内存会话中保存，关闭会话、reset 或结构性模型变化时释放；编辑日志可以单独持久化。

### 4.1 编辑日志与重放恢复

会话同时维护有序 **InteractiveEditLog**，记录用户输入而不是内部状态快照：

```text
InteractiveEditLog
├─ initialLiteralValues
├─ randomSeed
├─ currentStepIndex
└─ entries：stepIndex + sequence + nameKey + previousValue + newValue
```

- 编辑日志是当前分析结果的一部分，可在结果界面按步序号和元素查看修改前后值；它不是模型公式或 Document 编辑历史，不要求默认写入 QDS。
- stepIndex 使用实际积分步序号，sequence 保证同一步多次编辑的顺序；只记录用户动作，不记录每次 Forward 的完整状态。
- 恢复时从 initialTime 初始化，按日志重放到 currentStepIndex，在对应步写入手动输入，再继续普通公式求值，重建与保存时相同的分支和检查点。不是只把最后一次输入套到当前状态上。
- 编辑日志可在用户选择保存结果时随结果文件保存，默认只保留在会话内；打开已保存记录时由用户显式选择 Resume 才重放，不自动执行。模型结构修订不匹配时标记 Outdated，不静默重放到新结构。
- 重放成本随步数增长，不能把日志恢复伪装成零成本状态加载。持久化兼容性与算法版本变化必须显式报告，不保证跨不同仿真语义版本得到相同结果。

## 5. Core 会话接口与现有 Runner 的关系

新增 Core 交互会话对象，使用私有实现保存可变状态，避免把 Runner 内部状态类型泄漏到 UI：

```text
InteractiveSimulationSession
├─ initialize(plan, literalValues, interactiveNameKeys, randomSeed)
├─ advance(stepCount)
├─ rewind(stepCount)
├─ setCurrentValue(nameKey, value)
├─ currentValue(nameKey)
├─ currentTime()
├─ currentResult()              当前输出历史、当前值和编辑日志的不可变投影
└─ reset()
```

- 现有 `SimulationRunner::run()` 的初始化、求值、积分、短步长、随机流和诊断逻辑应提取为共享执行状态机，交互会话与完整 Run 调用同一实现，不复制积分算法。
- 会话使用自己的可变执行状态，绝不修改共享 Plan；普通 Run 的不可变结果协议不变。
- `currentResult()` 只提供当前分支历史、当前值和编辑日志的只读投影，后续推进不得改写已发布投影；活动结果不进入 RunCatalog。
- 结构/公式/端点/数组布局变化必须重建会话；纯手动输入不触发重新编译。
- Live 的 Literal latest-wins 重算不能直接充当本会话实现，因为 Backward 需要内部状态和随机流恢复。

## 6. 界面与结果呈现

复用现有非模态 **Run results** 与画布 Graph，不另做 modal 对话框、独立工具栏或子菜单。Simulation 菜单在 Take snapshot 后、Sensitivity to all... 前提供 **Interactive simulation** 开关，打开结果对话框并创建或结束会话：

- 启动只初始化，不自动 Forward；Live 与 Interactive 互斥，普通 Run、Sensitivity 和 Monte Carlo 不得并发。
- 活动会话禁止所有 Document 修改，包括 Literal Slider、公式、仿真设置和 interactive 属性；手动输入只写会话状态，退出后恢复普通编辑。
- Run results 顶部在活动会话中显示 Backward、Forward、Forward to End、Take snapshot、步数和当前时间；无效边界动作禁用，长任务可取消。Take snapshot 仅在当前时间等于 stopTime 时可用。
- 选中的交互元素在画布上持续显示当前值，选中后显示输入框；Results Tab 的 Current value 也允许编辑。两处调用同一 `setCurrentValue()`，不保存平行状态。
- 关闭 Run results 只隐藏界面，不停止会话；停止动作才固化最终结果，reset/关闭文档释放全部状态。

结果页签：

- **Graph**：复用现有单变量多 Run 折线图，显示当前 Interactive 分支和其它已加载 Run。
- **Data**：复用只读 SeriesTable，显示 Time 与当前变量数据，支持多选和复制到 Excel，不编辑结果。
- **Results**：仅交互会话活动时显示，列出全部无维度 Stock/Variable/Flow 的 Initial value、Current/Final value、Change、Unit；interactive 元素的 Current value 可编辑，其它元素只读。数组不以首元素伪装标量。
- **Edit history**：仅交互会话活动时显示，按 Step、Time、Variable、Previous value、New value、Unit 展示手动输入；Backward 时同步截断，不显示 Forward/Backward 动作本身。

活动 Interactive 数据源遵循与 Live 类似的图例规则：

- 固定位于图例最上方，活动会话中不可取消勾选；数据系列最后绘制，覆盖其它曲线。
- 使用独立于 Live 和普通 Run 的颜色/线型，不进入 RunCatalog，不写文件。
- 活动会话结束后移除活动行。

到达 stopTime 后可显式 Take snapshot，将当前分支固化为普通 **SnapshotN**：

- 到达 final time 不等于推演结束；不会自动创建 Snapshot，仍可 Backward 并继续新分支。停止会话也不自动创建结果，但需执行下述未保存提示。
- 会话为当前分支维护 Snapshot 修订标记。停止会话时，如果已到 stopTime 且当前分支尚未创建 Snapshot，提示“停止前是否创建 Snapshot？”：Yes 创建后停止，No 明确放弃结果后停止，Cancel 继续会话。当前分支已 Snapshot 则不提示，Snapshot 创建失败时不得停止会话。
- Snapshot 作为最新普通 Run 进入 RunCatalog，可参与 Graph、Data、Causes Strip 和 Runs Compare，保存输出历史、初始 Literal、随机种子、模型修订和 InteractiveEditLog，普通 Run 的附加日志为空。
- Snapshot 是不可变分析结果，不保存可恢复的内部检查点，**不能用于恢复仿真过程**；编辑日志只用于分析和查看，不通过 Snapshot 重放。

## 7. 生命周期与错误处理

- 文档 reset、结构性修改、Controller 销毁和退出会话都会释放检查点及手动输入日志。
- 已发布的历史视图保持不可变；当前检查点只能在调用栈内访问，不把内部状态裸指针交给 Widget 或长命 Lambda。
- 非交互元素编辑、非法数值、越界步进、会话冲突和未初始化调用均返回明确诊断且不改变状态。
- 普通 Run、Live、Sensitivity、Monte Carlo 的既有行为与持久化协议不变。

## 8. 验收测试

- 初始化不自动推进；N 步 Forward/Backward、Forward to End、起止边界和最后短步长正确。
- Stock 输入改变后续积分；Variable/Flow 输入在当前分支有效，下一步自动恢复普通公式求值并正确影响下游，不需要 Clear override。
- Backward 后 Delay、CachedValue、随机流和其它状态函数与原始路径一致；修改后形成不同分支，不回放旧结果。
- 普通模型 Euler/RK4 与完整 Run 在相同输入下逐输出点一致。
- Run results 的 Graph、只读 Data、Results 和 Edit history 与当前分支一致；两个专用 Tab 仅活动时显示，关闭对话框不停止会话。
- 活动 Interactive 图例置顶且最后绘制，停止后移除；到 stopTime 才能 Take snapshot，SnapshotN 可参与普通 Run 比较但不能恢复仿真过程。
- 画布输入与 Results Tab 输入同步，活动会话禁止全部 Document 修改；Take snapshot 只在 stopTime 可用，停止时当前分支未 Snapshot 必须提示，取消或保存失败不得结束会话。
- 非交互元素、非法值、空会话和会话冲突不改变状态；reset 与不同销毁顺序安全。
- interactive 属性的 QDS/undo 正确；编辑日志在结果中可查，选择保存时包含初始 Literal、随机种子、当前步序号和同步有序输入，重放后与原路径一致，模型修订不匹配时不静默恢复。
- Profile 覆盖大量检查点的推进/回退、状态复制、内存规模和典型 Delay/数组模型，不能只记录总墙钟。

## 9. 本期非目标

数组交互编辑、内部状态直接序列化、Redo 时间线、自动连续播放、后台 Worker、并行分支编辑、优化器、Python 集成和出版级交互控件。恢复统一采用编辑日志重放。

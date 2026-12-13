# 仿真共享执行状态与日志恢复重构计划

创建时间：2026-12-13 09:06:48 +0800

状态：第二阶段有界 Checkpoint、配置页、QDS 完整配置写出、专项测试和 profile 已实现；Debug 全量 52/52 通过，Release 全量 50/52，剩余两项仅涉及 Windows 系统剪贴板环境失败，Release 门禁尚未完全通过。

## 1. 背景与问题证据

交互式仿真需要 Forward、Backward、当前值输入和分支重放。现有 `SimulationRunner::run()` 将以下职责集中在一个函数中：

- 建立 `SimulationRun`、ValueArena 和 EvaluationContext；
- 初始化 Literal、输出变量和全部运行期状态；
- 初始化公式求值、运行期求值和输出采样；
- Euler/RK4 阶段推进、离散状态提交和失败/取消处理；
- 时间、实际步序号和下一采样点管理。

Delay、CachedValue、IntegratedState、Queue、Conveyor、Depreciation、IRR、Simultaneous、FindZero 和随机流均为 `run()` 的局部状态。完整阅读执行路径后确认：若另写交互积分循环，必然复制初始点、RK 阶段、短步长、状态提交和诊断语义，形成第二套执行引擎。

本次需要重构的是执行状态所有权和推进边界，不是给 `run()` 增加回调或条件分支来模拟交互。

## 2. 目标模型与唯一权威

### 2.1 私有共享执行状态机

新增 Core 私有 `SimulationExecution`，完整承接现有单次 Run 的可变执行状态：

```text
SimulationExecution（Core 私有，不进入公开头文件）
├─ const SimulationPlan &          非拥有；调用方保证寿命
├─ 本次 Literal 输入与实际随机种子
├─ EvaluationContext / ValueArena / ExecutionStack
├─ 当前变量值、下一值和 RK 阶段值
├─ 全部状态函数及运行期 Plan 副本
├─ 随机流
├─ currentTime / evaluationTime / stepIndex / nextSave
└─ 当前输出历史与诊断
```

- 初始化、当前点求值与采样、单个实际 DT 推进分别由私有成员函数负责；Euler/RK4 仍只有一份实现。
- `SimulationRunner::run()` 创建一个 `SimulationExecution`，初始化后推进到终点。普通 Run 不捕获 Checkpoint，不增加公开单步/多步接口。
- `InteractiveSimulationSession` 持有自己的私有 `SimulationExecution`，提供已定稿的交互接口。单步/多步只是交互会话的操作和等价性验证方式，不是普通仿真的新运行模式。
- EvaluationContext 的 reader 回调和状态指针只在 Execution 内使用；不进入 Run、编辑日志、Checkpoint 或 Widget。
- `currentResult()` 按值发布独立投影，调用方不得获得当前内部状态的非 const 引用或指针。

### 2.2 日志是唯一恢复依据

交互会话的权威分析事实为：

- 不可变 Plan 与编译/模型修订；
- 初始 Literal 值；
- 实际使用的随机种子，包括未显式指定时生成的种子；
- 当前实际步序号；
- 按 stepIndex、sequence 排序的手动输入日志。

Forward/Backward 动作不逐条写入编辑日志。目标步序号与各步有序输入足以确定重放路径。

完整日志重放从初始状态建立全新的 Execution，按普通 `advanceOneStep()` 推进，并在对应实际步按顺序调用同一当前值输入通道。重放使用实际随机种子，因此随机流、状态函数和输出采样均沿原始路径重建。

Backward 先构造目标分支的临时 Execution 和日志前缀，全部成功后才替换当前会话；取消或失败不得破坏原分支。目标越界时拒绝操作且不改变状态。

### 2.3 Checkpoint 是必做的有界加速缓存

最终功能必须包含 Checkpoint，但其实施晚于纯日志恢复：

- Checkpoint 不是第二份权威历史；全部删除后仍可从日志完整恢复。
- Checkpoint 保存目标步的完整可变执行状态、输出历史和已经应用的日志位置。
- 恢复时选择目标之前最近的兼容 Checkpoint，仅重放其后的日志后缀；没有可用 Checkpoint 时退回完整日志重放。
- Checkpoint 不绑定输出采样点，采样只负责结果展示。
- Checkpoint 数量和内存必须有界；位置由实际步数、状态规模或估算内存等确定性指标决定，不以机器负载相关的墙钟时间改变语义或测试路径。
- Checkpoint 只在当前交互会话内使用，不进入普通 Run、QDS、Snapshot 或公开接口。
- Backward 成功形成新分支后，删除目标之后的 Checkpoint、日志和输出历史；旧 Checkpoint 不得把已截断未来带回来。

Checkpoint 的记录位置必须包含已应用日志数量，避免恢复后重复应用或漏掉同一实际步的手动输入。

## 3. 范围与非目标

本次 Core 阶段包括：

1. 提取私有共享执行状态机，普通 Runner 完整迁移到该实现；
2. 建立 Core 交互会话的初始化、Forward、Backward、当前值输入和日志重放；
3. 逐算例验证直接 Run、交互单步/多步和完整日志重放；
4. 建立普通 Run 修改前后 profile，以及完整日志重放 profile；
5. 后续独立阶段实现有界 Checkpoint 缓存及同场景验证。

本阶段不包括：

- 普通 `SimulationRunner` 的公开增量执行或 Backward；
- 独立通用 `SimulationSession` 公共类型；
- 画布、Run results、菜单、交互属性持久化和 Snapshot UI；
- Checkpoint 内部状态序列化；
- 自动连续播放、后台交互 Worker 或 Redo 时间线；
- 借本次重构修改积分算法、数组布局、函数求值或采样规则。

第二阶段 Checkpoint 必须另行实施、测试和 profile，不因第一阶段完成而取消，也不自动开始。

## 4. 等价性验收

### 4.1 直接、单步与多步

每个成功算例比较：

1. `SimulationRunner::run()` 直接执行；
2. 交互会话一次 `advance(totalSteps)`；
3. 交互会话连续 `advance(1)`；
4. 交互会话按不规则分组推进，例如 1、3、2、剩余全部。

逐输出点严格比较状态、时间轴、endTime、Literal、全部标量序列、数组 dimensions/shape/逐元素值和诊断。这里只验证交互推进分组不改变结果，不提供普通增量运行功能。

### 4.2 完整日志重放

每个恢复算例执行：

1. 沿原交互路径推进并在不同实际步输入值，保存日志和结果；设值后的 Forward 必须先保持本轮手动元素、重算当前时刻下游与 K1，再积分，下一实际 DT 释放 Variable/Flow/Literal 手动值；
2. 从初始状态创建全新会话，以相同 Plan、Literal 和实际随机种子完整重放；
3. 比较当前结果、当前值、步序号和日志；
4. 若尚未到 stopTime，两条路径继续推进到终点，再比较完整结果，验证隐藏内部状态的一致性；
5. Back 后截断日志并形成新分支，再从初始状态完整重放该分支，比较全部结果。

不得只比较终值或当前可见曲线。随机、Delay、Queue、Conveyor、CachedValue、IntegratedState、Simultaneous、FindZero、Depreciation、IRR 和 ArrayShift 必须通过继续执行来验证续算状态。

### 4.3 Checkpoint 阶段

同一日志必须满足：

```text
原始交互路径
    = 无 Checkpoint 的完整日志重放
    = 最近 Checkpoint + 日志后缀重放
```

覆盖无缓存、缓存命中、缓存全部淘汰、同一步多次输入、分支截断和兼容性问题。纯日志重放始终是 Checkpoint 路径的对照基准。

### 4.4 算例矩阵

数据驱动算例至少覆盖：

- Euler、RK4、零时长、最后短步和不同 saveInterval；
- 标量 Stock/Flow/Variable、数组、Literal、Data、Lookup 和宏；
- 固定种子的随机函数；
- INITIAL、PREVIOUS、SAMPLE IF TRUE；
- INTEG、NPV、FORECAST、TREND；
- DELAY/SMOOTH、Conveyor、Queue、Delay Batch、ArrayShift；
- SIMULTANEOUS、FIND ZERO、Depreciation、IRR；
- 初始化失败、RK 中间阶段失败、取消、非法输入和空会话。

现有解析解、积分阶数、参考 CSV、黄金结果和全量测试继续保护旧行为，避免直接执行与交互执行共同改错但彼此相等。

## 5. 性能基线与复测

修改前在同一 MinGW GCC 8.1.0、Qt 5.15.18 静态 Release 环境前台运行三轮 `profile-simulation 1000`。固定负载包括标量 Euler/RK4 各 100 万步、16 元素数组 Euler 100 万步，以及 Lookup、时间函数、宏、随机和 Literal 场景。

| 场景 | 三轮总耗时 ms | 确定性校验 |
| --- | ---: | --- |
| 标量 Euler | 295.649 / 321.089 / 298.934 | 1001000 点/轮，checksum 一致 |
| 标量 RK4 | 795.472 / 817.157 / 812.318 | 100 万步、400 万阶段求值/轮，checksum 一致 |
| 16 元素数组 Euler | 2395.90 / 2426.84 / 2457.49 | 16016000 个保存元素值/轮，checksum 一致 |
| Lookup | 234.265 / 236.328 / 239.962 | checksum=10000 |
| 随机五函数 | 852.951 / 857.450 / 871.673 | 固定种子 checksum 一致 |

完整原始输出同时包含 compile/run 分解、每场景每次求值耗时和微基准。基线详情见 [共享执行状态与日志恢复 Profile](../profile/simulation-execution-state.md)。

第一阶段完成后使用同一构建和负载再跑三轮，比较总耗时、归一化耗时、样本数和 checksum，并审查是否引入逐步重复分配、上下文重建或结果复制。新增交互 profile 直接测完整日志重放，不设置 100/1000/10000 步 Back 1 的人为梯度。

第二阶段另行比较无 Checkpoint 完整重放与有界缓存恢复，记录捕获、恢复、后缀重放、内存和分配热点。只有耗时表不构成性能审查。

## 6. 实施与门禁

1. 当前分支 `feature/simulation-execution-state`；设计评审通过后才写测试和生产代码。
2. 测试先行或同步表达直接/分组推进、完整重放、错误与生命周期验收。
3. 第一阶段完成后运行专项测试、完整重放 profile、普通 Run 同场景 profile，再依次执行 Release、Debug 的 `all-test-targets` 和 `ctest --output-on-failure`。
4. 自我审核旧单体执行路径是否已消除、是否存在平行算法或绕过权威状态的通道。
5. 第一阶段停止等待用户审核；不自动提交、合并、推送，也不自动进入 Checkpoint 阶段。
6. Checkpoint 阶段完成后重复等价性、profile 和双构建门禁，再停止等待审核。

## 7. 第一阶段实施、复制证据与 KISS 审查

### 7.1 已完成实现

- 提交 `841102e Add interactive simulation execution state`。
- 私有 `SimulationExecution` 拥有单次执行状态；普通 Runner 和交互会话共用初始化、当前点求值、Euler/RK4 和状态提交实现。
- `InteractiveSimulationSession` 支持初始化、单步/多步 Forward、Backward、当前标量输入、日志重放、失败恢复和 reset。
- 当前步输入使用显式 `QHash<StateSlot,double>` 参数，从 Session 日志提取并传到 RK 阶段；求值 Environment 不持有该输入，也不把它误作日志。
- 本轮手动元素跳过自身公式并重算下游/K1；下一 DT 普通变量恢复公式，Literal 从 Run 初始输入恢复。
- 数据驱动测试覆盖 28 个模型/积分方法组合的直接 Run、一次多步、连续单步、不规则分组、完整日志重放及重放后继续到终点；另有本轮输入、分支、失败/取消、边界和结果值语义测试，共 63 项专项断言场景。
- Release 与 Debug 全量 CTest 均为 52/52 通过。

### 7.2 普通 Run 性能与复制证据

修改前后普通 Run checksum、样本数和 Literal 编译次数一致，但独立交替 A/B 仍有部分场景约 3–8% 回退，性能门禁未通过。

`profile-execution-state` 对 Euler、RK4、Lookup、Macro、framework_1/5 逐次比较分配：两边 allocations/run 和 bytes/run 完全一致，没有发现额外堆复制或深拷贝。单次 Literal COW、结果返回引用计数等即使可以清理，也不能解释逐步回退。

gprof 中基线 Runner self-time 为 0.19 s，当前外层相关函数合计同为 0.19 s；evaluateScheduled 为 0.10 s 对 0.09 s。插桩自身约占 70%，没有证据支持“空 manual 判断”或“成员函数调用本身”是根因。详细原始比较见 [共享执行状态与日志恢复 Profile](../profile/simulation-execution-state.md)。

### 7.3 KISS 审查结论

当前合理且应保留的边界：

- 只有一个初始化、求值和积分算法实现，没有普通/交互平行引擎。
- Plan 不可变；Execution 拥有可变状态；Session 日志是恢复权威；Checkpoint 尚未提前混入。
- 当前步输入是显式 step 参数，不属于 Environment，也不进入普通 Run。
- `currentResult()` 和 `editLog()` 按值发布，不泄漏内部指针。

应在下一次结构修改前整体评审的简化项，不做零散性能补丁：

1. `SimulationExecution::initialize(cancelled, evaluate)` 的布尔模式可去掉：初始化只建立状态，普通 Runner、Session 初始化和重放分别显式调用当前点求值，使处理顺序一目了然。
2. 重放循环目前 `inputsAtStep()` 与 `applyEntries()` 分别扫描日志。两者应合并为一个“提取并应用当前步输入”的成员函数，返回当前步 Slot 输入表；这是实际重复遍历，但与普通 Run 回退无关。
3. Execution 的 Literal 输入当前按值保存，普通 `execute()` 返回成员 Run 也存在值返回路径；应通过统一所有权审查决定是否使用调用栈内 const 引用和移动返回。这些至多影响每次 Run 边界，不能宣称能解决每步 8% 回退。
4. Session 的 `currentStepIndex` 与 Execution 步序号不是无条件重复：前者表示最后有效日志分支，失败时后者可能已进入失败步骤。只有证明失败回滚后两者始终一致，才能进一步合并，不能为减少字段破坏失败恢复。
5. 每次带手动输入的 Forward 采用完整日志重建，结构简单但成本随历史增长。第二阶段有界 Checkpoint 是既定解决方案，不在第一阶段临时加入采样点缓存或特殊路径。

在性能根因未证实前，不再加入空输入特判、强制 inline、平行普通执行器或另一套积分路径。若继续性能工作，应先取得指令级热块证据；若用户接受当前小幅回退，也必须明确记录为接受的权衡，而不是宣称门禁通过。

### 7.4 性能根因闭环与 K1 原地填充

继续执行 RDTSC 分阶段对照后，差异集中在 Rates 而非积分主体。调用计数显示：每 600 万个当前点，Delay/Conveyor/Integrated 三组 K1 共产生 1800 万次“临时结果→持久成员”移动赋值，并额外产生约 1800 万次 QVector<double> 析构；热路径 optional 移动赋值同为约 1800 万次。堆分配次数和字节数不变，因此根因是临时结果生命周期和引用计数操作，不是深拷贝。

三个 Rates 函数统一改为重置并填充调用方结果对象，K1 复用持久存储，K2/K3/K4 使用同一接口。没有新增空状态特判、强制 inline 或平行执行器。

修复后 QVector<double> 析构从 202,144,026 降至 184,126,026，基线为 184,102,026；optional 热路径移动赋值降至 6000 次。Euler Rates 从约 64–70M cycles 降至 41.9M，低于基线约 50M。普通 Release 交替 A/B 不再出现原先约 8% 的稳定回退，全部样本数、checksum 和 Literal 编译次数保持一致。

最终 Release、Debug 全量 CTest 均为 52/52 通过，完整日志重放 profile 的一致性断言通过。第一阶段在提交 `841102e` 之后保留上述性能修复和分析文档，等待用户审核，不自动提交或进入 Checkpoint 阶段。

## 8. 第二阶段 Checkpoint 内容边界与实施计划

### 8.1 设计证据与捕获边界

直接复制 `SimulationExecution` 不成立：`EvaluationContext` 含有指向 Execution 成员的状态指针和捕获 `this` 的 reader/writer，ValueArena 又不可复制。若简单复制整个对象，恢复后会留下指向旧 Execution 的悬垂回调；若另写一套恢复求值，则会形成平行执行路径。

Checkpoint 因此采用“动态状态值快照 + 新 Execution 重绑”，并取在实际 DT 已提交、当前点尚未求值的边界。若在已求值状态上恢复后再次调用当前点求值，RANDOM、SAMPLE IF TRUE、Delay 输入采样和求解器历史会重复推进；若跳过当前点求值直接积分，又必须保存 K1–K4 等阶段结果。求值前边界同时避免这两类问题。

### 8.2 内容清单

必须保存：

1. stepIndex、当前时间、appliedEntryCount、nextSave/firstPoint；
2. 上一条已求值当前点之前的输出时间轴、标量/数组历史和诊断；
3. 下一当前点求值前仍会读取的当前值区动态槽，包括 Stock 和求解器上一时刻观察值；
4. Delay、CachedValue、IntegratedState、ArrayShift、Queue/DelayBatch、Conveyor、Depreciation/IRR、Simultaneous/FindZero 的跨步状态；
5. 运行期 Plan 副本中的动态 shape、shapeLocked、timeArgument 等可变数据；
6. 每个随机 stream 的完整引擎状态。

明确排除：Plan/AST/ExpandedModel、基础 Plan、设置、输出元数据、初始 Literal 表和实际种子等会话常量区；next/stage ValueArena、K1–K4 和 NetRate；EvaluationContext 指针、回调、栈、scope 和取消状态；FindZeroWork 等迭代 scratch；可由 Plan/步序号重建的派生字段。

当前 ValueArena 没有独立常量区，不能凭空假定所有数值常量都可省略。只有证明在求值前边界之后不再读取或修改的槽才能排除；会话共享的不变输入一律不随 Checkpoint 复制。

### 8.3 捕获、恢复和有界策略

- DT 提交后先形成待提交快照，当前点求值成功才进入缓存；失败/取消丢弃。
- 恢复通过 `initialize(cancelled, false)` 建立常量区和绑定，再覆盖动态状态、重绑指针；不得复制整个 Execution/EvaluationContext。
- 缓存恢复与完整重放共用同一后缀循环。目标 Backward 步先普通求值再应用目标日志，保持当前手动输入语义。
- Checkpoint 间隔为模型级交互分析配置：默认每 1024 个实际步，0 禁用，范围 0–10,000,000；最多 4 项、总逻辑负载 64 MiB 仍为私有参数。短运行默认不捕获。超预算淘汰最旧项，单项超预算则跳过。允许全部淘汰，路径只由步数和逻辑字节决定，不用墙钟时间。对于 1000 步完整重放仍不足约 0.5 秒的模型，16 步捕获会反复复制增长中的输出历史，缓存成本可能高于收益，因此不采用密集捕获。
- 新分支删除目标之后缓存；不兼容缓存直接忽略并完整重放。initialize/reset/关闭会话清空。

### 8.4 实施顺序与验收

1. 用私有快照类型表达上述动态状态，建立 Execution 捕获/恢复和统一重绑，不改普通 Runner 或增加公开 Checkpoint 操作接口。
2. 将交互推进改为复用现有 integrate/evaluate 两阶段，在成功边界提交缓存；完整重放和缓存后缀重放保持同一实现。
3. 数据驱动测试覆盖缓存命中、无缓存、全部淘汰、同一步多次输入、目标步输入、分支截断、取消/失败回滚、reset 和不兼容缓存回退；每个恢复算例继续到终点验证隐藏状态。
4. 以私有 profile 计数确认捕获/恢复/淘汰路径，不增加公开 Checkpoint 查询或运行中控制；会话构造接收不可变间隔配置。
5. 在 Document 增加独立 InteractiveSimulationSettings，完成 QDS、undo/redo 和 Simulation Settings → Interactive Simulation 页；不修改数值 SimulationSettings、Plan/Run 修订语义。设置项 tooltip 的补齐是后续独立工作，本轮不做。
6. 扩展 `profile-interactive-simulation`，对照完整重放与缓存后缀重放，记录捕获、恢复、后缀步数、分配次数/字节和逻辑缓存内存；检查是否复制 Plan、AST、常量区或阶段工作区。
7. 依次完成 Release、Debug 全量回归和自我审核，停止等待用户审核；不自动提交、合并或推送。

本节为第二阶段目标设计，实施过程与最终结果记录于后续小节。
### 8.5 QDS 配置完整写出（用户补充范围）

- 默认值只用于新建对象和读取旧文件；保存配置对象时无条件写出当前字段，不执行默认值相等判断。
- 本轮统一 Simulation Settings 对话框已有配置：SimulationSettings 的 save-per-time-step/time-unit、MonteCarloSettings 配置节、InteractiveSimulationSettings 配置节，以及 Workspace 的 run-directory-mode/run-directory。
- 空参数列表不伪造子项；固定随机种子“未设置”等语义可选状态不改成默认数值。
- 默认文档也必须能通过重新读取恢复相同完整配置；旧文件缺省字段继续按各设置既有默认值读取。
- 该调整只统一现有 QDS 配置序列化，不改模型语义、XMILE/MDL 映射或可选视图对象的存在性表达。

### 8.6 第二阶段实施与验证记录

- `SimulationCheckpoint` 只保存求值前边界的动态执行值、已有输出、运行期 Plan、状态函数和随机流；新 Execution 初始化后恢复并重绑。普通 Runner 不捕获。
- 缓存恢复与完整日志重放共用后缀循环；同一步多次输入按日志位置应用，新分支删除未来缓存。最多 4 项、64 MiB 逻辑预算，超预算淘汰或跳过；0 间隔完全禁用。
- Document 新增独立 InteractiveSimulationSettings，默认 1024；设置页、undo/redo、QDS 和中英文翻译已接入，不推进 simulation/compilation revision。
- Simulation、Interactive Simulation、Monte Carlo 和 Results 的 QDS 配置均完整写出，不再比较默认值省略；旧文件缺省读取保持兼容。
- 交互专项共 93 项通过，覆盖全部既有算例的缓存/完整重放严格相等、继续执行、同步多次输入、分支、淘汰、禁用、reset、取消以及当前点求值失败丢弃待提交快照。修复了原测试给交互会话传空 Literal 表导致部分合法模型初始化失败的夹具问题，未删除场景。
- 三轮缓存 profile 和普通 Run 复测结果见 [共享执行状态与日志恢复 Profile](../profile/simulation-execution-state.md)：本负载完整重放 55.4934–56.7699 ms，缓存恢复加后缀 20.3333–21.6601 ms，checksum 一致；普通 Run 样本数和 checksum 不变。
- 最新代码 Release `all-test-targets` 构建成功，CTest 50/52；`editor-commands` 的 pngExportAndClipboard、causalAnalysisDialog、resultsDialog 和 `editor-sensitivity-dialog` 均因 Windows OpenClipboard COM 错误失败/超时。独立单用例仍出现同一系统错误；Release 静态应用没有可用 offscreen 插件，不以此绕过。Debug `all-test-targets` 和 offscreen CTest 为 52/52。
- 未提交、合并或推送。Release 系统剪贴板环境恢复后需重跑这两项或全量 CTest，再完成最终门禁。

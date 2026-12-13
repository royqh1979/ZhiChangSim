# 仿真共享执行状态与日志恢复重构计划

创建时间：2026-12-13 09:06:48 +0800

状态：第一阶段设计已评审，正在实施共享执行状态机、Core 交互会话与纯日志重放；第二阶段有界 Checkpoint 尚未实施。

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

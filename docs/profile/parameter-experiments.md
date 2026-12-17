# 参数实验执行器 Profile

## 工具与负载

使用 `profile-experiment <iterations> <steps> <literalCount> <targetCount> [sampleCount]`，分别覆盖 Independent、Cartesian、Monte Carlo 和 Latin Hypercube。固定模型含一个 Stock、一个入流、指定数量的普通标量 Literal 和公式目标；编译只在计时前完成一次。省略 `sampleCount` 时，采样实验为 `max(4, literalCount * 2)` 个 Case。

正式负载为 `5 1000 8 4`：Independent 每次 16 Case，Cartesian 256 Case，Monte Carlo/LHS 各 16 Case。Independent/Cartesian 各另有一次基准 Run；Monte Carlo/LHS 不执行基准 Run。Monte Carlo 分布计算专项负载为 `3 100 2 2 10000`，两个采样模式各执行 10000 Case。

输出矩阵生成、执行、分布聚合耗时，基准/Case/摘要阶段耗时，实际 Run 数、进度通知数、结果序列标量存储规模和三类 checksum。最后一个参数允许直接指定样本数（例如 N=10000 或 N=50000），不改变抽样算法或模型。

阶段插桩默认 OFF。需要阶段数据时显式开启：

```bash
cmake -S . -B <RELEASE_BUILD_DIR> -DQDS_PROFILE_EXPERIMENT_TIMING=ON
cmake --build <RELEASE_BUILD_DIR> --target profile-experiment --parallel 4
<RELEASE_BUILD_DIR>/tests/profile/profile-experiment.exe 5 1000 8 4
<RELEASE_BUILD_DIR>/tests/profile/profile-experiment.exe 3 100 2 2 10000
```

本次在 Windows 11、Qt 5.15.18 静态 Release、MinGW GCC 8.1 下前台执行。计时使用 QElapsedTimer；矩阵、基准 Run、Case Run 和摘要互不嵌套，阶段耗时不作 inclusive 相加。总执行 inclusive 包含执行器内部工作和分布聚合，不包含前面单独测量的矩阵基准循环。

## 标准负载结果

| 模式 | Case 数 | Run/迭代 | 矩阵 ms/迭代 | 总执行 inclusive ms/迭代 | 基准 ms/迭代 | Case ms/迭代 | 摘要 ms/迭代 | 分布聚合 ms/迭代 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Independent | 16 | 17 | 0.010900 | 18.2160 | 0.864600 | 13.8394 | 0.065980 | 3.23174 |
| Cartesian | 256 | 257 | 0.160340 | 270.178 | 0.860960 | 220.271 | 1.00588 | 44.9149 |
| Monte Carlo | 16 | 16 | 0.010300 | 16.9032 | 0 | 13.4769 | 0.058720 | 3.19384 |
| Latin Hypercube | 16 | 16 | 0.011740 | 17.0431 | 0 | 13.4041 | 0.061380 | 3.39842 |

所有状态、Case 数、Run 数、基准 Run 有无和分布检查通过；每次进度通知数等于 Run 数。Case Run 占主要执行耗时，矩阵生成很小。采样结果 checksum 与执行器语义一致，不使用已取消的采样基准 Run。

## Monte Carlo N=10000 专项

每个 Case 有 101 个时点，两个 Literal、两个目标，连续执行三轮；表中为每迭代均值。

| 模式 | Case/Run/通知数 | 矩阵 ms | 总执行 inclusive ms | Case self-time ms | 摘要 ms | 分布聚合 ms | 保存的序列标量数 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Monte Carlo | 10000 | 2.82000 | 810.420 | 539.055 | 3.95413 | 247.734 | 6060000 |
| Latin Hypercube | 10000 | 2.86287 | 823.442 | 545.878 | 4.06760 | 254.026 | 6060000 |

Monte Carlo 三轮累计 checksum：矩阵 `65968.987244942531`，执行摘要 `53340616.38268631`，分布 `227656.37538035627`。LHS 对应值分别为 `66000.000145922677`、`53364000.110024773`、`227829.56003566101`。固定模型、固定设计种子、输出和命令保证可重复比较；不将本轮绝对耗时与其它机器或其它负载直接比较。

### 热点与复制审查

- N=10000 时 Case self-time 约 539 ms，分布聚合约 248 ms，后者是不可忽略的独立阶段，不能只记录总墙钟。
- 每个目标的最终值阶段会对 10000 个 Run 各调用一次 `SimulationRun::series()`；101 个时间点又各扫描 10000 个 Run。两个目标合计约 204 万次序列查询及 QVector 返回复制，另有逐时间点排序和时间集合构建。当前实现没有按 Run 一次读取并转置，存在明确重复遍历和复制热点。
- 结果保留全部 Case 的完整 Run；本负载仅序列标量就有 6060000 个 double，原始 payload 约 46.2 MiB，尚未计入时间点、QString、QVector、共享指针和对象管理开销。该列是结果规模下界，不是实际堆分配总量。
- 每个 Case 恰好发出一次进度通知，没有基准通知或额外完成通知；同步 UI 的事件处理成本不在这个 Core profile 中计时。
- 本轮只建立 Monte Carlo 功能基线并记录热点，未修改生产代码进行性能优化。用户复审后确认保留完整 Case/Run，不引入流式投影或另一套结果表示；结果生命周期由模态对话框限制，关闭时释放。

## 默认 N=50000 复核

用户在 N=10000 小于 3 秒的实测基础上确认将默认样本数改为 50000。随后以同一小模型执行 `1 100 2 2 50000`，Monte Carlo 总执行 inclusive 为 **5305.41 ms**，其中分布聚合 **2489.12 ms**，矩阵生成 **14.2467 ms**；LHS 分别为 5405.87 ms、2548.66 ms 和 16.6696 ms。两种采样均恰好执行并通知 50000 次，无基准 Run。该结果超过 3 秒，且尚未计入 UI 的 50000 次事件处理，不能按线性外推宣称 UI 在 3 秒内完成。

Monte Carlo 校验和为：矩阵 `109993.88056474512`，执行摘要 `88935385.945816979`，分布 `75921.330267462603`。完整结果含 30300000 个序列标量，原始 double payload 约 **231.2 MiB**，仍未包含其它对象开销。默认值按用户决定采用 50000，同时保留取消和逐 Run 进度；该实测不作为隐瞒成本或自动优化结果保留方式的理由。

标准 Release 构建完成后必须将 `QDS_PROFILE_EXPERIMENT_TIMING` 恢复为 OFF；本次已恢复并重新构建，默认配置不增加计时开销。

## 双 Tab 复审后的异常轮次

界面复审后以同一命令再跑两轮 N=50000，Monte Carlo 总执行 inclusive 分别为 **11754.1 ms** 和 **11605.2 ms**，分布聚合分别为 **8648.76 ms** 和 **8551.13 ms**；checksum 与前述结果一致。Core、IO 和 profile 相对提交 `3056f92` 没有差异，且没有遗留测试进程。两轮均保留为测量环境波动证据，不归因于双 Tab UI 修改，不用于替代前述基线或宣称性能回退/优化。

最终实现复测同一 N=50000 负载：Monte Carlo 总执行 inclusive **5202.49 ms**、分布聚合 **2427.80 ms**，checksum 不变。该轮接近原 5305.41 ms 基线，与前述两轮约 11.6 秒的环境异常形成对照；不对生产代码作性能归因。

## WFINV 真实模型与按目标 Lazy

使用 `profile-monte-carlo-model <sampleCount> [modelPath]`，默认模型为 `tests/data/wfinv.mdl`，也可传入 QDS。 productivity 使用 Uniform(0,2)，其它 Literal 固定，全部 13 个标量目标参与执行，设计种子固定为 42。输出 Run、全目标聚合、单目标聚合耗时和 checksum。

本次显式使用 `R:/WFINV.qds`：stop=100、dt=0.25、save=1，实际保存 101 个时点，N=50000。优化前 Run 为 15543.4 ms，全目标聚合为 12916.4 ms，单目标聚合为 1010.39 ms；实现按目标 lazy 后复测 Run 为 15533.8 ms，全目标聚合为 13661.2 ms，单目标聚合为 993.435 ms。全目标 checksum 均为 `482995.87228168081`，单目标均为 `85396.136346442087`。

首次结果发布现在只计算 Combo 当前目标，约从 12.9 秒降为 1.0 秒；重复切换直接读缓存，Export 才补齐全部目标。该优化不改变 Run、精确分位数或完整结果保留策略。全目标与单目标数值一致，耗时差异来自减少无需求的目标聚合，而不是减少采样。

## Monte Carlo 参数配置持久化 Profile

使用 `profile-monte-carlo-settings <iterations> <parameterCount>` 测量包含指定数量 Literal 的 Document 及其 Monte Carlo 配置 XML 写读。每个参数有独立 Normal 参数和截断，rate0 改为 Piecewise PDF + ModelLookup，rate1 改为 ECDF + InlineTable，覆盖引用、内联表格恢复与完整设置相等校验。所有数值参数按现行规则显式声明 Model Parameter。

本次 `100 1000` 在 Windows 11、Qt 5.15.18 静态 Release、MinGW GCC 8.1 前台运行：XML 295737 bytes，写入 5.88263 ms/迭代，读取并恢复完整 Document 228.54 ms/迭代，checksum `5174899.8999999911`。读取包含全部模型元素恢复、公式重建和默认 View/Workspace，不是仅配置节的解析时间。该基线未发现需要在本功能中额外引入配置缓存或平行模型的证据。

## 2026-12-14 零参数与逐 Case 随机种子

本功能在 `profile-experiment` 末尾新增 `monte_carlo_internal_random_zero_parameters`：一个无固定输入的 `RANDOM UNIFORM(0,1,0)` 目标，显式批次种子 123456、设计种子 42，固定 Plan。该场景验证空参数矩阵仍有 N 个空值表、无基准 Run、每 Case 一次通知，并记录相同矩阵/执行/分布阶段和 checksum。既有四模式行保持原负载；修复夹具时只补入此前遗漏的 `stock=10` 固定输入，避免非空 values 导致缺输入错误。

普通 Release、插桩 OFF 的 `5 1000 8 4` 同场景对照：有参数 Monte Carlo 总执行 inclusive 从 17.6742 到 17.6255 ms/迭代（约 -0.28%），矩阵 checksum `701.72015268728126`、执行 checksum `17576396.452660233`、分布 checksum `441894749.55144608` 均不变。未修改的 Independent/Cartesian/LHS 同轮也有波动，因此不把该差值称为优化或回退。默认路径逐 Case 调用系统随机源已包含在该有参数负载中。

显式开启 `QDS_PROFILE_EXPERIMENT_TIMING=ON` 后，零参数标准行（5×16 Case、1000 步）总执行 5.99406 ms/迭代，Case self-time 4.97854 ms、摘要 0.01858 ms、分布 0.96236 ms、矩阵 0.00112 ms；无基准，通知 16 次，保存 16016 个序列标量，执行/分布 checksum 分别为 `168.81982334928412` 和 `4969.4033256674502`。

同一插桩构建的 `3 100 2 2 10000` 中，有参数 Monte Carlo 总执行 874.145 ms、Case self-time 553.455 ms、分布 291.436 ms；LHS 总执行 872.518 ms。与历史 Monte Carlo 810.420 ms 和 LHS 823.442 ms 的同向差异不作为当前代码回退证据。零参数内部随机行总执行 534.972 ms、Case self-time 417.769 ms、摘要 2.550 ms、分布 107.266 ms、矩阵 0.025533 ms，10000 Case/通知、无基准，执行/分布 checksum 为 `60129.624286182843` / `309.28724528905468`。没有发现重复编译、额外基准 Run 或新增整条序列复制；系统随机调用没有形成可辨识的异常开销。测量结束后已将插桩恢复为 OFF 并重建。

## 2026-12-17 表格分布与模型 Lookup 来源

`profile-experiment` 新增 `monte_carlo_table_inline` 和 `monte_carlo_table_lookup`。两行使用相同 Frequency Table/ECDF/Piecewise PDF 参数、designSeed=42 和 runSeed=123456；后者只把表格来源替换为模型元素 nameKey。工具逐轮比较完整 Case 矩阵，不一致即以错误码退出，并继续比较执行与分布 checksum。

普通 Release、插桩 OFF 的 `5 1000 8 4` 结果：Inline/Model Lookup 矩阵分别为 0.033620/0.038600 ms 每迭代，总执行 inclusive 为 17.0973/17.1494 ms，分布聚合为 3.30600/3.57086 ms。两者每迭代 16 Case、16 次通知、无基准 Run，矩阵 checksum 均为 `634.67872514267856`，执行 checksum 均为 `15900247.739738107`，分布 checksum 均为 `1588808.35716428`。每轮 128 个数值样本的表格解析没有产生可辨识的矩阵主导成本。

`1 100 2 2 10000` 复测中，Inline/Model Lookup 矩阵为 2.82620/4.72470 ms，总执行 inclusive 为 762.587/760.145 ms，分布聚合为 185.626/181.287 ms；两者均为 10000 Case/通知、保存 6060000 个序列标量，三项 checksum 分别一致为 `19977.799999999937`、`16263261.199999966`、`2527.3317800000409`。引用解析矩阵耗时绝对值仍远低于完整 Run 和聚合，单次墙钟大小关系不作为优化依据。当前按样本构造 Frequency 累计扫描或 Piecewise PDF CDF，没有证据支持提前增加跨 Case CDF 缓存；后续 Lookup 分类选择仍需复测表格来源解析次数。

设置 Profile 同步覆盖 InlineTable/ModelLookup QDS 往返，结果见上一节。所有新场景均保留完整 Case/Run 与精确分布协议，没有引入额外基准 Run、文件读取或第二份 Lookup 权威。最终 Release `all-test-targets`/`all-profile-targets` 构建及 CTest 60/60 通过（99.42 秒），Debug `all-test-targets` 构建及 CTest 60/60 通过（74.71 秒）；翻译 878 finished、0 unfinished。

## 2026-12-17 Lookup Fixed/Weighted Choices

`profile-experiment` 新增 `monte_carlo_lookup_choices`：三个独立 Lookup 都以 Base/High 等权重抽样，八个数值参数继续通过 ModelLookup 引用对应表。每个 Case 必须先记录三条稳定 choice，再生成数值样本；工具断言 Base/High 均实际出现，并逐 Case 检查普通 Run 的 choice 元数据。Fixed/Weighted 的非法权重和正权重可达表预检由 Core 测试覆盖。

普通 Release、插桩 OFF 的 `5 1000 8 4` 中，每迭代 16 Case、48 条 choice、16 次通知、无基准 Run。矩阵为 0.025400 ms，总执行 inclusive 为 17.3520 ms，分布聚合为 3.50976 ms；矩阵/执行/分布 checksum 分别为 `700.64537130203109`、`17549540.505517863`、`1757538.4553297167`。既有 Inline 与固定 Model Lookup 的 checksum 仍完全相同。

`1 100 2 2 10000` 中，10000 Case 产生 30000 条 choice。矩阵为 12.8059 ms，总执行 inclusive 为 824.049 ms，分布聚合为 238.656 ms；三项 checksum 为 `21991.548507451025`、`17781627.574618116`、`2767.3692645923634`。每个 Case 建立一次选择表视图和一次 Plan-aligned LookupValues，DataInitializer 仍随该 Case Run 执行；没有重编 Plan、重读外部文件或分别给普通公式/数值分布抽表。分类矩阵成本高于固定引用，但占总执行比例较小，当前不增加跨 Case 选择或派生 Data 缓存。

`profile-monte-carlo-settings 100 1000` 同时保存一个 Weighted Lookup 配置：XML 296617 bytes，写入 5.89082 ms/迭代，完整 Document 读取 228.939 ms/迭代，数值 checksum 保持 `5174899.8999999911`。QDS 往返同时比较分类 source、choiceKey 和权重，未引入配置缓存或第二份备选表权威。最终 Release `all-test-targets`/`all-profile-targets` 构建及 CTest 60/60 通过（100.37 秒），Debug `all-test-targets` 构建及 CTest 60/60 通过（76.88 秒）；翻译 890 finished、0 unfinished。

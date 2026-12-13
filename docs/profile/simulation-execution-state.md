# 共享执行状态与日志恢复 Profile

## 1. 目的与固定条件

本记录用于比较仿真共享执行状态机重构前后的普通 Run 性能，并记录交互会话完整日志重放的可重复测量。普通 Run 的目标是无显著性能回退，不把结构重构包装成优化。

固定环境：MinGW-w64 GCC 8.1.0、Qt 5.15.18 静态 Release，直接前台运行 `profile-simulation.exe 1000`，不使用调试器或后台任务。三轮均从同一未修改生产代码的工作区执行。

```bash
cmake --build <RELEASE_BUILD_DIR> --target profile-simulation --parallel 4
<RELEASE_BUILD_DIR>/tests/profile/profile-simulation.exe 1000
```

## 2. 修改前基线

| 操作 | 数量/轮 | 第 1 轮 ms | 第 2 轮 ms | 第 3 轮 ms | 归一化范围 |
| --- | ---: | ---: | ---: | ---: | ---: |
| simulation_compile | 1000 次 | 6.1551 | 6.5629 | 6.4776 | 6.1551–6.5629 μs/次 |
| simulation_euler | 100 万步 | 295.649 | 321.089 | 298.934 | 0.295649–0.321089 μs/步 |
| simulation_rk4 | 100 万步 | 795.472 | 817.157 | 812.318 | 0.795472–0.817157 μs/步 |
| simulation_array_euler | 100 万数组步 | 2395.90 | 2426.84 | 2457.49 | 0.149744–0.153593 μs/元素步 |
| simulation_lookup_solver | 100 万次求值 | 234.265 | 236.328 | 239.962 | 0.234265–0.239962 μs/求值 |
| simulation_time_input_functions | 100 万时间步 | 599.734 | 606.259 | 597.848 | 0.597848–0.606259 μs/步 |
| simulation_macro_solver | 100 万次求值 | 277.632 | 283.900 | 277.455 | 0.277455–0.283900 μs/求值 |
| simulation_random_functions | 100 万时间步 | 852.951 | 857.450 | 871.673 | 0.170590–0.174335 μs/五函数时间步 |
| simulation_literal_full_cycle | 1000 次 | 83.7298 | 85.5501 | 86.0611 | 83.7298–86.0611 μs/次 |
| simulation_literal_reused_cycle | 1000 次 | 2.4102 | 2.4562 | 2.4891 | 2.4102–2.4891 μs/次 |

三轮确定性校验：

- Euler/RK4 每轮均保存 1001000 个样本；Euler checksum 均为 `2.09592e+07`，RK4 均为 `2.20265e+07`。
- 数组每轮保存 16016000 个元素值，checksum 均为 `2.87121e+67`。
- Lookup、时间函数和宏 checksum 分别为 10000、6000、20000。
- 随机函数显式使用固定种子，每轮 `simulation_random_checksum_per_run=23.5141`。
- Literal 完整路径编译 1000 次，复用路径编译 1 次，两者 checksum 均为 9000。

原始输出还包含 compile/run 分离的 `framework_1`、CachedValue、PREVIOUS、各随机分布等场景，以及 ExecutionStack、Number、STEP、RANDOM 微基准。这些分场景数据用于检查重复初始化、求值和分配是否异常，不能只挑选总耗时较快的场景比较。无固定种子的微基准 checksum 不用于跨轮数值比较。

## 3. 修改后普通 Run 对照

最终代码与 `07a44af` 独立基线工作树使用相同 MinGW/Qt Release 配置，按 current/baseline 交替执行。下表保留 K1 原地填充修复后的三组成对结果；每行负载为 1000 次 Run。归一化耗时可将总耗时除以基线节所列步数/求值数，比例与总耗时一致。

| 场景 | 基线三轮 ms | 当前三轮 ms |
| --- | ---: | ---: |
| 标量 Euler，100 万步 | 305.929 / 303.744 / 304.385 | 291.251 / 303.583 / 292.468 |
| 标量 RK4，100 万步 | 791.186 / 780.501 / 768.064 | 788.277 / 809.658 / 801.698 |
| 16 元素数组 Euler | 2308.72 / 2316.62 / 2286.10 | 2288.03 / 2339.10 / 2252.25 |
| Lookup，100 万次求值 | 226.023 / 226.283 / 222.821 | 218.041 / 217.803 / 217.199 |
| 时间输入函数 | 577.219 / 572.184 / 561.740 | 565.725 / 572.713 / 562.378 |
| Macro，100 万次求值 | 268.113 / 267.820 / 267.862 | 267.649 / 269.851 / 269.144 |
| 随机五函数 | 828.302 / 823.456 / 819.923 | 824.311 / 829.744 / 820.277 |
| framework_1 | 180.519 / 177.569 / 176.720 | 178.474 / 176.945 / 176.463 |
| framework_5 | 194.188 / 189.701 / 193.955 | 196.261 / 193.511 / 192.106 |

样本数、全部确定性 checksum、Literal 完整路径 1000 次编译和复用路径 1 次编译均与基线一致。原先约 8% 的 Euler/Lookup/Macro 稳定回退已消除；RK4 普通墙钟仍有正负波动，RDTSC 总 Run 为 2.074B 对基线 2.055B cycles，差约 0.9%，Advance 差约 0.7%，没有原先的稳定大幅回退。

中间曾尝试将手动输入判断模板化到整个求值/求解器调用链，代码展开后多个场景进一步变慢，已撤回。最终保留显式 `QHash<StateSlot,double>` 当前步参数，Environment 不持有该输入；普通 `evaluateVariable` 恢复原签名，同一时间点采样更新与正常追加分离。

最终审查确认：

- 普通 Run 仍只建立一次 Execution/EvaluationContext；
- `run()` 循环没有逐步回调、额外结果投影或 Checkpoint 捕获；
- 状态移动没有新增堆分配或深拷贝；
- K1 Rates 的临时结果移动赋值已消除；
- 直接 Run 与交互分组推进共用同一初始化和单步推进实现。

## 4. 回退场景的分配与复制审查

`profile-execution-state 1000 1000` 使用同一源程序分别链接当前 Core 和 `07a44af` 基线 Core，逐个覆盖 Euler、RK4、Lookup、Macro、framework_1/5。全局 new 计数只用于比较分配，不作为生产热点；计时仍直接运行 Release。

| 场景 | 基线 allocations/run | 当前 allocations/run | 基线 bytes/run | 当前 bytes/run |
| --- | ---: | ---: | ---: | ---: |
| Euler | 3.001 | 3.001 | 328.024 | 328.024 |
| RK4 | 3.000 | 3.000 | 328.000 | 328.000 |
| Lookup | 3.000 | 3.000 | 256.000 | 256.000 |
| Macro | 3.000 | 3.000 | 328.000 | 328.000 |
| framework_1 | 7.000 | 7.000 | 624.000 | 624.000 |
| framework_5 | 7.000 | 7.000 | 912.000 | 912.000 |

所有 checksum 一致，分配次数和字节数没有差异。这排除了额外堆复制或深拷贝，但不能排除临时对象的引用计数、移动赋值和析构开销。

RDTSC 将回退定位到 Rates：修复前当前为 64–70M cycles，基线约 50M；Evaluation 仅差约 2%，Advance 没有同方向大幅回退。gprof 调用计数进一步显示，每 600 万个当前点有 1800 万次三组 K1 结果移动赋值，并额外产生约 1800 万次 `QVector<double>` 析构；`optional<SimulationIssue>` 热路径移动赋值同样约 1800 万次。根因是 Delay/Conveyor/Integrated K1 从每轮局部直接构造变为“临时结果 → Execution 持久成员”的重复赋值，不是空 stepInputs 或函数调用本身。

修复将 `delayRates()`、`conveyorRates()`、`integratedRates()` 统一改为重置并填充调用方结果对象，K1 复用持久存储，K2/K3/K4 也使用同一接口，没有复制算法或增加普通/交互平行路径。修复后：

- `QVector<double>` 析构由修复前 202,144,026 降至 184,126,026，基线为 184,102,026；剩余差为 Run 边界量级。
- 热路径 optional 移动赋值由约 1800 万次降至 6000 次。
- Euler Rates 为 41.9M cycles，低于基线约 50M；总 Run cycles 与基线相当。
- 原地填充版本 allocations/run 和 bytes/run 仍与基线完全一致，数值 checksum 不变。

独立 `-O3 -g -pg` 中 profiler 自身约占 70%，绝对耗时不用于生产结论；根因依据为可重复的调用次数、RDTSC 和修复后的计数闭环。原先“成员函数调用导致回退”的假设未被采用。

## 5. 完整日志重放 Profile

交互 Core 实施后，在正式 profile 入口固定一个含 Stock、辅助变量、状态函数和多次手动输入的确定性模型。每轮从初始 Literal 和实际随机种子完整重放同一份日志，输出：

- `operation,iterations,total_ms,ns_per_replayed_step,checksum`；
- 实际重放步数、输出样本数、编辑日志条数；
- 原始路径与完整重放的逐点一致性断言；
- 必要的分配、状态复制和分阶段热点。

只测完整日志重放，不设置 100/1000/10000 步 Back 1 的梯度或人为耗时门槛。结果一致性优先于重放速度。

当前 `profile-interactive-simulation 1000` 使用 RK4 Stock/Flow、DELAY3、固定种子 RANDOM 和三次 Stock 手动输入。原始路径 16 步，随后 Back 1，从初始状态完整重放 15 步并逐点比较全部序列：

| operation | iterations | steps | total_ms | ns/step | allocations | bytes | checksum |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| original_with_inputs | 1000 | 16 | 153.3675 | 9585.469 | 55000 | 9611600000 | — |
| full_log_replay | 1000 | 15 | 52.9288 | 3528.587 | 13000 | 2402840000 | 415.74225241754795 |

每次重放包含 3 条编辑日志，16000 个输出样本全部通过一致性断言。分配字节是 1000 次累计分配量，不是同时占用内存。原始路径每次手动输入后的 Forward 会重建日志分支，因此其分配次数高于单次 Back 的完整重放；这是第一阶段无 Checkpoint 的实际成本，不据此提前加入缓存优化。

## 6. 有界 Checkpoint 对照

Checkpoint 第二阶段必须增加同日志对照：

```text
无 Checkpoint 完整重放
最近 Checkpoint + 日志后缀重放
```

记录 Checkpoint 数量、估算内存、捕获次数、恢复次数、后缀重放步数及分配热点。两条路径必须与原始交互结果逐点一致；性能数据不能替代该正确性门禁。

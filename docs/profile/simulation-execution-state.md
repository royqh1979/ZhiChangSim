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

待实施完成后填写同一可执行文件、同一负载的三轮结果。必须同时列出总耗时、归一化耗时、样本数和 checksum，并保留异常轮次；若未修改场景同步波动，不将其归因于本次代码。

审查重点：

- 普通 Run 是否仍只建立一次 Execution/EvaluationContext；
- `run()` 循环是否引入逐步回调、额外结果投影或 Checkpoint 捕获；
- 状态移动是否变成重复深拷贝；
- Initialization、Evaluation、Rates、History、Advance 各路径是否出现新的重复遍历；
- 直接 Run 与交互分组推进是否共用同一初始化和 `advanceOneStep()`。

## 4. 完整日志重放 Profile

交互 Core 实施后，在正式 profile 入口固定一个含 Stock、辅助变量、状态函数和多次手动输入的确定性模型。每轮从初始 Literal 和实际随机种子完整重放同一份日志，输出：

- `operation,iterations,total_ms,ns_per_replayed_step,checksum`；
- 实际重放步数、输出样本数、编辑日志条数；
- 原始路径与完整重放的逐点一致性断言；
- 必要的分配、状态复制和分阶段热点。

只测完整日志重放，不设置 100/1000/10000 步 Back 1 的梯度或人为耗时门槛。结果一致性优先于重放速度。

## 5. 有界 Checkpoint 对照

Checkpoint 第二阶段必须增加同日志对照：

```text
无 Checkpoint 完整重放
最近 Checkpoint + 日志后缀重放
```

记录 Checkpoint 数量、估算内存、捕获次数、恢复次数、后缀重放步数及分配热点。两条路径必须与原始交互结果逐点一致；性能数据不能替代该正确性门禁。

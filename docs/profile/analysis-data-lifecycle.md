# 分析数据生命周期 Profile

日期：2026-12-17。环境：Windows、MinGW GCC 8.1、Qt 5.15.18 静态 Release；所有正式测量均直接前台运行，不在调试器中计时。本文覆盖阶段 A（分析级外部数据）和阶段 B（Run DataInitializer）；后续 Lookup 初始选择、Live 和 Run 分析记录见各自 Profile。Interactive 的 LookupShock 已取消，不属于后续待测场景。

## 1. 工具与固定负载

```bash
export PATH="/d/qt/mingw64/bin:/d/qt/qt5-static-64/bin:$PATH"
cmake --build /r/build-qdynamic-simulator-qt5-release \
  --target profile-simulation profile-data profile-external-data profile-live-simulation --parallel
profile-simulation.exe 1000
profile-data.exe 10000
profile-external-data.exe 1000
profile-live-simulation.exe 30 2000
```

阶段 A 以合并提交 `3d4d740` 建立临时 Release 基线，按 `baseline-A → current-B → current-C → baseline-D` 运行。当时 `profile-external-data` 新增：

- `analysis_unchanged`：每次分析重新加载相同文件并准备快照，两个派生节点均应复用。
- `analysis_changed`：计时前交替写文件，每分析只重算外部分支，独立手工分支复用。
- `analysis_30_shared_runs`：每分析加载一次、准备一次，然后执行 30 个共享 Run；每轮 1000 分析共 30000 Run，但文件读取/解析必须各为 1000，而不是 30000。

Controller 的正式 Qt Test 另行覆盖普通 Run、Live、Interactive、Sensitivity 和 Experiment 的真实入口计数，Profile 的 Core 负载用于分阶段计时和 checksum/分配审查。

## 2. 普通执行与既有负载

主要总 ms：

| 场景 | baseline-A | current-B | current-C | baseline-D |
| --- | ---: | ---: | ---: | ---: |
| 普通 Euler | 310.067 | 1199.450 | 1336.100 | 1257.400 |
| 普通 RK4 | 835.187 | 3672.600 | 3611.610 | 3690.570 |
| 数组 Euler | 2468.640 | 12116.500 | 12239.800 | 12401.800 |
| Lookup 求解 | 244.007 | 1092.370 | 1003.340 | 1037.970 |
| bound_sample_run | 831.903000 | 201.946700 | 206.217800 | 208.051800 |
| bound_between_run | 1080.384500 | 241.466500 | 245.693200 | 245.508900 |
| derived_compile | 2745.404000 | 820.503000 | 831.594500 | 834.716400 |
| direct_load | 266.115100 | 273.782400 | 275.854700 | 39.735900 |
| plan_run | 63.794900 | 64.238100 | 64.818300 | 15.995700 |

不同场景在同轮中反向出现数倍变化，baseline-A 与 baseline-D 也不一致，不能把墙钟差异归因于本阶段。所有确定性 checksum 一致；bound_sample/between 每轮分配均为 30000 次/3280000 字节，derived_compile 均为 4100000 次/377200000 字节，plan_run 文件读取/解析为 0。

## 3. 新分析场景

| 场景 | 轮次 | 总 ms | 加载 ms | 准备 ms | checksum | 读取/解析 | 派生/复用 |
| --- | --- | ---: | ---: | ---: | ---: | --- | --- |
| analysis_unchanged | B | 307.048000 | 285.209900 | 21.838100 | 10458 | 1000/1000 | 0/2 |
| analysis_unchanged | C | 282.343500 | 262.421300 | 19.922200 | 10458 | 1000/1000 | 0/2 |
| analysis_changed | B | 810.539800 | 712.409400 | 98.130400 | 20058 | 1000/1000 | 1/1 |
| analysis_changed | C | 783.453900 | 707.524800 | 75.929100 | 20058 | 1000/1000 | 1/1 |
| analysis_30_shared_runs | B | 2646.275300 | — | — | 64 | 1000/1000 | — |
| analysis_30_shared_runs | C | 534.672000 | — | — | 64 | 1000/1000 | — |

结构计数证明：

- 相同内容的新分析仍实际读取文件，但未变化派生结果复用。
- 文件变化只重算外部分支，独立手工分支不变。
- 每分析 30 个 Run 只支付一次文件读取/解析，Run 阶段没有额外文件 I/O。
- 全量参考与增量快照 checksum 逐轮一致。

文件 I/O 和 Run 总墙钟在两轮间波动，不宣称性能优化或稳定回退。

## 4. Live 不变量

| 场景 | baseline-A | current-B | current-C | baseline-D |
| --- | ---: | ---: | ---: | ---: |
| serial_controller | 35.496 | 164.494 | 113.578 | 112.191 |
| definition_controller | 36.390 | 111.821 | 118.830 | 94.859 |
| serial_single_chart | 1780.790 | 833.411 | 509.778 | 574.875 |
| burst_single_chart | 156.774 | 58.657 | 58.699 | 47.596 |

四轮编译数均保持 serial/definition/single-chart/burst = 1；启动/发布和图表计数不变，checksum 分别为 64096064、126189063、64096064、124186124。图表和 I/O 墙钟不作归因。

## 5. 测量异常与结论

最初把构建和四轮测量组合在一个命令中，超过前台时限后被自动转入后台；该轮已取消且部分输出删除，不计入结果。以上全部为独立前台命令。临时基线子模块初始化还遇到同名 worktree 元数据碰撞，改用唯一目录和本机 Eigen reference 后完成标准构建。

阶段 A 的有效结论是分析/Run 文件计数、checksum、分配和 Live 结构计数正确；当前数据不足以支持墙钟优化结论。临时 worktree/build/结果目录在记录后清理。

## 6. 阶段 B：Run DataInitializer

阶段 B 基线固定为阶段 A 提交 `00d6fb9`。临时 Release worktree 只回填当前 `DataProfile.cpp`，使基线能够测量同名 `derived_data_run` 和 raw-only 准备场景；生产代码保持 `00d6fb9`。按 `baseline-A → current-B → current-C → baseline-D` 独立前台运行，Data/External 为 10000/1000 次迭代，Simulation 为 1000 Run，Live 为 30 次修改，Interactive 为 100 次会话。

### 6.1 派生工作与分配迁移

| 场景 | 指标 | baseline-A | current-B | current-C | baseline-D |
| --- | --- | ---: | ---: | ---: | ---: |
| derived_compile | 总 ms | 800.658800 | 733.685000 | 738.741800 | 796.098600 |
| derived_compile | ns/次 | 80065.880 | 73368.500 | 73874.180 | 79609.860 |
| derived_compile | 分配/字节 | 4100000 / 377200000 | 4140000 / 380880000 | 4140000 / 380880000 | 4100000 / 377200000 |
| derived_data_run | 总 ms | 1320.551100 | 2109.371000 | 2122.999700 | 1296.546500 |
| derived_data_run | ns/Run | 132055.110 | 210937.100 | 212299.970 | 129654.650 |
| derived_data_run | 分配/字节 | 30000 / 6880000 | 4190000 / 389600000 | 4190000 / 389600000 | 30000 / 6880000 |
| raw_prepare_full | 总 ms | 860.599400 | 55.375500 | 54.415600 | 854.194300 |
| raw_prepare_full | 分配/字节 | 4180000 / 383040000 | 380000 / 33440000 | 380000 / 33440000 | 4180000 / 383040000 |
| raw_prepare_unchanged | 总 ms | 865.228900 | 55.848100 | 55.533700 | 851.308200 |
| raw_prepare_unchanged | 分配/字节 | 4180000 / 383040000 | 380000 / 33440000 | 380000 / 33440000 | 4180000 / 383040000 |
| raw_prepare_leaf | 总 ms | 863.292000 | 57.054100 | 54.725600 | 850.198100 |
| raw_prepare_leaf | 分配/字节 | 4180000 / 383040000 | 380000 / 33440000 | 380000 / 33440000 | 4180000 / 383040000 |

`derived_compile` 和 `derived_data_run` checksum 四轮分别为 8320 和 256。基线 Run 使用编译期已生成的派生快照，每次仅 3 次分配/688 字节；当前每次 Run 实际计算 5 个派生节点，为 419 次分配/38960 字节。当前 `derived_data_run` 相对基线约增加 62% 墙钟，这是把必要派生工作移入每 Run 初始化的成本，不包装成优化。

`raw_prepare_*` 当前 checksum 为 8192/8256，基线为 273984/278592，差异来自当前快照按设计只含原始输入，不再含派生序列，不能把这两个快照 checksum 当作同值比较。当前准备不再计算 5 个派生节点，每次分配从 418 降为 38，准备墙钟约下降 93.5%。unchanged 与 changed 不再有派生复用分支，三者成本一致。

小规模分配审查最初发现 raw-only Run 从每 100 次 300 次/32800 字节增至 1300 次/124800 字节。增加 Plan 级 `hasDerivedData` 快速路径后，100 次和正式 10000 次测量均恢复为每 Run 3 次分配/328 字节，`bound_sample_run`/`bound_between_run` checksum 均为 64。运行期 Evaluate 不填充仅供 Definitions 使用的派生 ID 集合，避免每次 Run 额外两次集合分配。最终自审又删除准备上下文中的 DataOptions/Lookup/Literal 和无用插值覆盖输入，原始准备每次再减少 2 次分配；Model Parameter 变化不再触发原始快照准备。

### 6.2 普通积分、GET DATA 与 Interactive

| 场景 | baseline-A 总 ms | current-B 总 ms | current-C 总 ms | baseline-D 总 ms |
| --- | ---: | ---: | ---: | ---: |
| 普通 Euler | 294.094 | 327.815 | 303.417 | 294.312 |
| 普通 RK4 | 795.116 | 884.946 | 807.690 | 790.326 |
| 数组 Euler | 2322.620 | 2336.590 | 2360.820 | 2311.260 |
| Lookup 求解 | 226.273 | 227.240 | 235.855 | 223.880 |
| bound_sample_run | 192.045500 | 186.378100 | 188.735400 | 193.914800 |
| bound_between_run | 236.802100 | 232.017600 | 237.726100 | 234.682200 |

普通 Euler/RK4、数组、Lookup、GET DATA 的确定性 checksum 四轮一致。欧拉/RK4 墙钟在当前两轮之间也明显变化，未修改场景没有新增分配或运行期 Data 工作，因此不把差异归因于阶段 B。随机场景继续使用各自随机流，不把随机 checksum 当确定性黄金值。

| Interactive 场景 | baseline-A 总 ms | current-B 总 ms | current-C 总 ms | baseline-D 总 ms |
| --- | ---: | ---: | ---: | ---: |
| original_with_inputs | 10.956700 | 11.705000 | 11.384100 | 10.795800 |
| full_log_replay | 5.699900 | 6.081300 | 6.061200 | 5.745500 |
| checkpoint_replay | 2.183800 | 2.300700 | 2.266500 | 2.212500 |

四轮 original/full/checkpoint 分配分别为 7100/1500/1300，回放 checksum 均为 415.74225241754249，样本数均为 1600；每轮 100 次 Checkpoint 恢复、100 次完整回放和 1800 个重放步骤不变。墙钟只作环境记录。

### 6.3 外部分析与 Live

外部分析四轮文件读取/解析均严格为每分析一次，普通和数组 `plan_run` 均为零文件 I/O，checksum 分别保持 64 和 1144。当前 `analysis_unchanged`/`analysis_changed` 的准备快照 checksum 为 4174/7374，基线为 10458/20058，同样因为派生序列已移出分析快照；`analysis_30_shared_runs` 最终 Run checksum 四轮均为 64。

| 场景 | 指标 | baseline-A | current-B | current-C | baseline-D |
| --- | --- | ---: | ---: | ---: | ---: |
| analysis_unchanged | 总/准备 ms | 41.900900 / 3.477300 | 43.648900 / 3.141800 | 42.091200 / 3.066300 | 42.265100 / 3.502700 |
| analysis_changed | 总/准备 ms | 412.492300 / 27.926200 | 345.283600 / 5.945700 | 340.430400 / 5.843800 | 437.721100 / 30.522200 |
| analysis_30_shared_runs | 总 ms | 526.201900 | 518.353100 | 518.769600 | 517.706400 |

文件 I/O 墙钟波动不作 Core 优化结论。`analysis_changed` 的准备时间和派生计数证明当前不再计算外部分支派生结果；30 个共享 Run 的总耗时与基线接近，每分析仍只读取/解析一次。

| Live 场景 | baseline-A 总 ms | current-B 总 ms | current-C 总 ms | baseline-D 总 ms |
| --- | ---: | ---: | ---: | ---: |
| serial_controller | 24.287 | 24.872 | 24.481 | 24.896 |
| definition_controller | 26.222 | 27.040 | 26.787 | 33.948 |
| serial_single_chart | 538.161 | 517.768 | 534.906 | 517.701 |
| burst_single_chart | 37.910 | 35.204 | 36.793 | 35.153 |

四轮编译数均为 1；启动/发布/图表重建数及 checksum 64096064、126189063、64096064、124186124 不变。

### 6.4 阶段 B 结论

本阶段不是以缩短所有 Run 为目标，而是把派生数据所有权和初始输入隔离放回收敛的执行边界。测量证明：分析准备不再做派生工作，raw-only Run 没有新增分配，含派生 Data 的 Run 明确支付初始化成本，外部读取、Live 编译、Interactive 恢复和数值输出保持既定不变量。当前没有增加跨 Run 派生缓存、内容哈希或不可变结果共享；是否优化每 Run 初始化必须由后续真实热点另行评审。

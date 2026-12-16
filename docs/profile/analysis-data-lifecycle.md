# 分析数据生命周期 Profile

日期：2026-12-17。环境：Windows、MinGW GCC 8.1、Qt 5.15.18 静态 Release；所有正式测量均直接前台运行，不在调试器中计时。本文当前覆盖阶段 A（分析级外部数据），Run DataInitializer 尚未实施。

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

以合并提交 `3d4d740` 建立临时 Release 基线，按 `baseline-A → current-B → current-C → baseline-D` 运行。`profile-external-data` 新增：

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

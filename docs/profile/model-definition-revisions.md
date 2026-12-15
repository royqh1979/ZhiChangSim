# Model Definition / Plan Revision Profile

关联计划：`docs/history/2026-12-15-model-definition-revisions.md`。

## 固定场景

前台 Release，MinGW GCC 8.1.0、Qt 5.15.18 静态构建、Windows 11、R: 内存盘。生产代码修改前建立基线；修改后使用相同命令：

```bash
cmake --build <RELEASE_BUILD_DIR> --target profile-simulation profile-live-simulation --parallel
<RELEASE_BUILD_DIR>/tests/profile/profile-simulation.exe 1000
<RELEASE_BUILD_DIR>/tests/profile/profile-live-simulation.exe 30 2000
```

`profile-live-simulation` 的 `createModel()` 已补齐当前必需的 Model Parameter 显式声明；未声明时 setModelParameterValue 拒绝写入，旧夹具错误码 4 不作为基线。修正后全部串行、burst、checksum 和编译计数校验通过。

## 生产修改前基线

| 场景 | 数量 | 总耗时 ms | 归一化耗时 | 编译次数 | checksum |
| --- | ---: | ---: | ---: | ---: | ---: |
| Euler framework_1 | 1000 Run / 1000 步 | 760.065 | 760.065 µs/Run，760.065 ns/步 | 1000（独立编译路径） | 1 |
| RK4 | 1000 Run / 1000 步 | 3798.600 | 3798.600 µs/Run，3.7986 µs/步 | — | 22026500 |
| Model Parameter 完整 XML+编译+Run | 1000 | 511.632 | 511.632 µs/次 | 1000 | 9000 |
| Model Parameter 复用 Plan+Run | 1000 | 12.2376 | 12.2376 µs/次 | 1 | 9000 |
| Stock 初值+Constant Flow 复用 Plan+Run | 1000 | 9.1913 | 9.1913 µs/次 | 1 | 9500 |
| Live serial_controller | 30 次 | 100.203 | 3.340 ms/次 | 1 | 64096064 |
| Live serial_single_chart | 30 次 | 2068.885 | 68.963 ms/次 | 1 | 64096064 |
| Live burst_single_chart | 30 次 | 147.759 | 4.925 ms/次 | 1 | 124186124 |

Live 串行 Controller 的 started/published 均为 30；单 Chart 另有 30 次 rebuild。burst 为 30 started、1 published、1 rebuild，checksum 与最终值一致。

## 修改后复核

| 场景 | 修改后总耗时 ms | 修改后归一化耗时 | 相对基线 | 计数与 checksum |
| --- | ---: | ---: | ---: | --- |
| Euler framework_1 | 183.1428 | 183.1428 µs/Run，183.143 ns/步 | -75.9% | 1000 Run；checksum 1 |
| RK4 | 818.045 | 818.045 µs/Run，0.818045 µs/步 | -78.5% | checksum 22026500 |
| Model Parameter 完整 XML+编译+Run | 95.3608 | 95.3608 µs/次 | -81.4% | 编译 1000；checksum 9000 |
| Model Parameter 复用 Plan+Run | 2.3388 | 2.3388 µs/次 | -80.9% | 编译 1；checksum 9000 |
| Stock 初值+Constant Flow 复用 Plan+Run | 1.8189 | 1.8189 µs/次 | -80.2% | 编译 1；checksum 9500 |
| Live serial_controller | 87.192 | 2.906 ms/次 | -13.0% | started/published 30/30；编译 1；checksum 64096064 |
| Live serial_single_chart | 426.542 | 14.218 ms/次 | -79.4% | started/published/rebuild 30/30/30；编译 1；checksum 64096064 |
| Live burst_single_chart | 44.705 | 1.490 ms/次 | -69.7% | started/published/rebuild 30/1/1；编译 1；checksum 124186124 |

所有数值 checksum、Plan 编译次数和 Live latest-wins 计数与基线一致。普通仿真中未修改的随机、数组、Lookup 和状态函数场景也呈现相同方向的大幅墙钟差异，因此两轮存在明显机器负载或频率环境差异，**不将上述百分比解释为本次重构收益，也不据此宣称无长期性能变化**。可确认的是没有新增逐步解析、重复编译或重复 Worker。

前台 `profile-editor 100` 全场景通过。1000 次 Model Parameter 更新产生 1000 次 `evaluationRequired`、0 次 `modelDefinitionChanged`，planRevision/definitionRevision 增量均为 0；1000 次 Range 编辑新增 0 次求值通知和 0 次定义通知。RunCatalog 仅在定义通知时重判状态，Live 不保存上一 revision。

本次 `profile-editor` 使用 100 的完整前台负载；此前其它任务的 1000 负载曾超过前台限制，本阶段不引用或补写未完成的 1000 计时。

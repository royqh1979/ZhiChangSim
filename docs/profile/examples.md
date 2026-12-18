# 主要功能示例 Profile

## 工具与目的

`profile-examples` 逐个读取 `examples/ExampleCatalog.h` 中的正式 QDS。Quantitative 条目通过正式 QDS/外部数据路径打开、编译并运行；Qualitative 条目打开后执行 Sketch Loop 分析，不调用编译或 SimulationRunner。输出按 `mode` 区分分析、编译和运行次数。命令：

```bash
cmake --build <RELEASE_BUILD_DIR> --target profile-examples --parallel
<RELEASE_BUILD_DIR>/tests/profile/profile-examples.exe 20
```

输出逐模型记录重复次数、实际 open/compile/run 次数、样本数、分阶段耗时和累计 checksum。它用于发现示例损坏、意外重复编译、异常结果复制和运行失败，不设置业务示例不需要的极限耗时门槛。测试不会调用 `example-generator` 改写源码。

## 2026-12-18 纯 CLD 示例验收

Release，前台运行 `profile-examples 20`。14 个 Quantitative 示例保持每轮 open/compile/run 各一次，结果 checksum 与既有固定记录一致；新增 Qualitative 示例结果如下：

| 示例 | open | Sketch analysis | compile | Run | 回路数 | 打开 ms | 分析 ms | 20 次累计 checksum |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| cld-subscription-service | 20 | 20 | 0 | 0 | 2 | 3.4356 | 0.2382 | 240 |

- 每次打开只执行一次 Sketch 分析，两个回路为一条 Reinforcing 和一条 Balancing；没有重复打开、重复分析、公式编译或伪造 Run。
- Qualitative 的 checksum 只汇总回路路径长度与极性类别，用于重复运行一致性检查；精确变量路径、连接极性、Delay 和 R1/B1 持久化由 IO 正式断言验收。
- 本轮没有从计数或分阶段结果中发现需要修改生产代码的冗余或热点。
- 专项 IO/App 测试通过；Release 与 Debug 全量 CTest 均为 63/63。Release 初次并行执行时既有 `editor-commands` 偶发 SegFault，单独复跑及完整串行回归均通过，未修改无关生产代码。

## 2026-12-17 表格分布与派生 Data 示例验收

Release，前台运行 `profile-examples 20`。全部 14 个模型的 open/compile/run 均为 20/20/20，无失败或额外编译。

| 示例 | 样本数 | 打开 ms | 编译 ms | 运行 ms | 20 次累计 checksum |
| --- | ---: | ---: | ---: | ---: | ---: |
| assertion-checking | 41 | 4.1584 | 0.4350 | 0.4473 | 69700 |
| teacup | 241 | 4.6188 | 0.4516 | 2.0038 | 989438.17103749129 |
| workforce-inventory | 101 | 12.5195 | 1.2731 | 6.8294 | 3144137.1036055535 |
| lookup-demand | 21 | 5.4544 | 0.6622 | 0.6794 | 5249348.3141339952 |
| demand-distributions | 1000 | 16.5021 | 1.9661 | 73.0341 | 1092835.5076917871 |
| external-sales | 5 | 3.0162 | 1.4578 | 0.2781 | -3.8942226439011207e+34 |
| supply-chain | 41 | 4.5577 | 0.7284 | 1.2603 | 584959.4800364807 |
| market-allocation | 13 | 8.7982 | 1.1917 | 2.8462 | 10490 |
| financial-investment | 5 | 4.8357 | 0.8310 | 0.7448 | -3.8942226439011207e+34 |
| asset-depreciation | 2 | 5.0074 | 0.5632 | 0.2079 | 99.000000000000043 |
| macro-reporting | 1 | 4.8742 | 1.0415 | 0.1229 | 3200 |
| array-operations | 1 | 16.1453 | 1.3582 | 0.7362 | 1522000 |
| matrix-analysis | 1 | 12.6962 | 0.8235 | 0.5351 | 1020.9999999999997 |
| market-equilibrium | 1 | 3.5700 | 0.7312 | 0.2524 | 179.99999998137355 |

- Demand Distributions 每轮包含 1000 个时点、六个独立随机流及三种表格解析路径，运行阶段总计 73.0341 ms；open/compile/run 计数保持一一对应，没有逐样本重复打开或编译。该工具不单独提供 CDF 构造热点计数，表格抽样算法的分配与构造次数仍由 Core/Experiment 专项 profile 负责，本结果不触发生产代码优化。
- External Sales 的派生 Data 在每个 Run 初始化，未增加 open/compile/run 次数；NA 哨兵仍使累计 checksum 数量级很大，专项测试逐点验证原始序列、比例调整和缺失值。
- Lookup Demand 只增加实验配置，普通 Run 的 Base/High 黄金结果不变。本轮 checksum 以当前正式代码与模型为准，2026-12-16 历史值只保留当时记录，不用跨日期差值判断性能或业务语义。
- 新增随机模型使用独立 Stream ID 1–6，专项测试确认原始 QDS 与保存/重开副本逐点一致，20 轮 Profile 均完成；不通过放宽 checksum 容差掩盖求值顺序问题。

## 2026-12-16 验收结果

Release，前台运行 `profile-examples 20`。全部 13 个模型的 open/compile/run 均为 20/20/20，无失败或额外编译。

| 示例 | 样本数 | 打开 ms | 编译 ms | 运行 ms | 20 次累计 checksum |
| --- | ---: | ---: | ---: | ---: | ---: |
| assertion-checking | 41 | 15.9680 | 1.3301 | 1.3667 | 69700 |
| teacup | 241 | 17.1563 | 1.5136 | 6.7072 | 989438.17103749129 |
| workforce-inventory | 101 | 46.6177 | 4.4513 | 24.1181 | 3144137.1036055535 |
| lookup-demand | 21 | 16.6178 | 1.8261 | 2.3360 | 5248928.3141339943 |
| external-sales | 5 | 9.4477 | 6.0432 | 0.3518 | -2.5961484292674138e+34 |
| supply-chain | 41 | 18.1332 | 2.4898 | 4.9803 | 584959.4800364807 |
| market-allocation | 13 | 32.9518 | 4.2091 | 10.1565 | 10490 |
| financial-investment | 5 | 19.0209 | 2.6196 | 3.3837 | -3.8942226439011207e+34 |
| asset-depreciation | 2 | 21.9095 | 1.9548 | 0.8196 | 99.000000000000043 |
| macro-reporting | 1 | 19.4514 | 3.5197 | 0.4526 | 3200 |
| array-operations | 1 | 64.0507 | 5.1206 | 2.9229 | 1522000 |
| matrix-analysis | 1 | 48.7885 | 3.3166 | 1.9979 | 1020.9999999999997 |
| market-equilibrium | 1 | 15.2235 | 2.7188 | 0.9545 | 179.99999998137355 |

## 结论与边界

- 每个输入文件每轮只打开和编译一次，每次编译对应一次 Run；没有隐藏的额外 Run 或重复编译。
- 外部 Sales 每轮包含正式外部文件加载，其编译阶段高于无外部文件的小模型；Run 本身不重复读取文件。
- Lookup Demand 的随机流由入库固定种子复现；20 轮累计 checksum 稳定。
- External Sales 与 Financial Investment 的累计 checksum 含 Vensim NA 哨兵，因此数量级很大；专项测试已逐点确认缺失值或财务结果，不能把该数值解释为普通业务量级或溢出。
- 本 profile 证明示例可重复打开和运行，不替代真实 MainWindow 的 Chart、Slider、View/Layer 验收，也不据此修改生产代码。

最终源码的专项 IO/业务结果测试和真实 MainWindow 示例测试均通过；Release 与 Debug 分别构建 `all-test-targets`，完整 CTest 各为 60/60 通过。

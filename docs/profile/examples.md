# 主要功能示例 Profile

## 工具与目的

`profile-examples` 逐个读取 `examples/ExampleCatalog.h` 中的正式 QDS，通过正式 QDS/外部数据路径打开、编译并运行。命令：

```bash
cmake --build <RELEASE_BUILD_DIR> --target profile-examples --parallel
<RELEASE_BUILD_DIR>/tests/profile/profile-examples.exe 20
```

输出逐模型记录重复次数、实际 open/compile/run 次数、样本数、分阶段耗时和累计 checksum。它用于发现示例损坏、意外重复编译、异常结果复制和运行失败，不设置业务示例不需要的极限耗时门槛。测试不会调用 `example-generator` 改写源码。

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

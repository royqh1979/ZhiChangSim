# 多目标敏感性分析 Profile

## 目的与负载

验证多目标共享 Run 的执行边界，并记录新增指标计算的工作量。该测量不是极限性能门槛，也不据此修改普通 Runner。

使用 `profile-sensitivity <iterations> <steps> <literalCount> <targetCount>`。固定模型含一个 Stock、一个入流、八个普通标量 Literal 和可配置数量的公式目标；编译只在计时前执行一次。每次迭代包含一次基准 Run 和每个 Literal 的两次扰动 Run。输出总耗时、每次迭代耗时、inclusive 归一化耗时、实际 Run 数、指标方向计算次数和 checksum。

本次在 Windows 11、Qt 5.15.18 静态构建、MinGW GCC 8.1、Release 下前台执行：

```bash
cmake --build <RELEASE_BUILD_DIR> --target profile-sensitivity --parallel 4
<RELEASE_BUILD_DIR>/tests/profile/profile-sensitivity.exe 50 2000 8 1
<RELEASE_BUILD_DIR>/tests/profile/profile-sensitivity.exe 50 2000 8 4
```

每种目标数执行两轮。每次 Run 保存 2001 个样本；两个负载均为每轮 17 次 Run，总计 850 次 Run。

## 原始结果

| 轮次 | 目标数 | 总耗时 ms | 每迭代 ms | inclusive ns/Run | inclusive ns/目标 | 指标方向计算次数 | checksum |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 1 | 1 | 1378.915 | 27.5783 | 1622250 | 27578300 | 800 | 21356089344.420288 |
| 1 | 4 | 2910.408 | 58.2082 | 3424010 | 14552000 | 3200 | 640600988046.60413 |
| 2 | 1 | 1388.181 | 27.7636 | 1633150 | 27763600 | 800 | 21356089344.420288 |
| 2 | 4 | 3344.891 | 66.8978 | 3935170 | 16724500 | 3200 | 640600988046.60413 |

所有轮次状态、目标数、每目标八个 Bar、排序和有限指标检查均通过；同负载两轮 checksum 完全一致。目标从 1 增至 4 时 Run 数不变，指标方向计算次数从 800 增至 3200，符合共享 Run 设计。每目标 inclusive 耗时低于单目标场景，反映基准和扰动 Run 被共同摊销；不能将 inclusive ns/Run 当作纯 Runner self-time。

第二轮四目标总耗时比第一轮高约 14.9%，保留该波动，不作选择性平均。当前测量证明没有随目标数重复执行仿真，但没有采样 profiler 证据用于归因剩余耗时，因此不调整生产代码。后续若需优化，应另行分阶段测量指标统计与序列访问，不把本表当作优化收益。

## nameKey 接口与内部转换审查

公开接口迁移为 nameKey 后，按调用路径审查得到：

- Run 的 `series/arraySeries` 直接通过 nameKey→StateSlot 读取历史，不再先转换为 EntityId。
- Controller 只用源 Document 的名称建立 Literal/Range；Runner 在 Run 建立时按名称读取本次输入，积分循环仍只使用 StateSlot。
- Plan 的名称输出、变量元数据和 Causes 转换只发生在编译或元数据边界；Binder 的名称解析仍属于编译阶段。
- 执行器内部 SimulationIssue 保留 Plan 内 ID，发布到 Run 前转换为 ModelIssue 的 elementNameKey；正常无错误路径不执行该转换。
- 发现 `metricValues()` 曾在每个样本上调用 `run.series(targetKey)`，导致同一扰动 Run 反复定位同一序列。改为每个方向一次取得 QVector 后，纯数值循环不再查询名称。

同负载基线为接口迁移后、删除逐样本查询前：单目标 1414.558 ms，四目标 2822.535 ms。删除查询后执行两轮：

| 轮次 | 目标数 | 总耗时 ms | 每迭代 ms | inclusive ns/Run | inclusive ns/目标 | Run 数 | checksum |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 1 | 1 | 1009.947 | 20.1989 | 1188170 | 20198900 | 850 | 21356089344.420288 |
| 2 | 1 | 1007.539 | 20.1508 | 1185340 | 20150800 | 850 | 21356089344.420288 |
| 1 | 4 | 1419.156 | 28.3831 | 1669590 | 7095780 | 850 | 640600988046.60413 |
| 2 | 4 | 1419.009 | 28.3802 | 1669420 | 7095040 | 850 | 640600988046.60413 |

相对上述同负载基线，单目标和四目标总耗时分别下降约 28.7% 和 49.7%。所有轮次的实际 Run 数、指标方向计算次数和 checksum 不变；这次变化只删除重复序列定位，不改变 Runner、积分或指标公式。

同次接口迁移后的 `profile-simulation 1000` 中，Euler、RK4、数组、Lookup、宏、随机函数、Literal 完整编译/复用等场景 checksum 均保持既有值；Literal 复用仍只有一次完整编译。基础 Euler/RK4 两轮分别为 292.344/774.557 ms 和 289.695/745.363 ms；相对近期同工具链约 283–288/752–755 ms 的记录，两轮方向不一致，没有发现稳定回退。墙钟时间按当次环境记录，不将不同负载或不同轮次的波动包装成普通 Runner 优化。

## 2026-12-17 Lookup 分类情景

`profile-sensitivity` 在同一模型上增加一个 Base/High/Extreme 三备选 Lookup，目标公式同时依赖该表。数值基线仍执行 `1+2N` Run；分类场景增加两个非基准备选表，执行 `1+2N+2` Run。每个目标必须有一条 ChoiceBar 和两条命名 scenario，所有五种指标均检查有限值。

Release 前台 `10 1000 8 4`：数值场景每迭代 17 Run、15.1871 ms；分类场景每迭代 19 Run、17.3667 ms，两个情景共执行 190 Run，分类 checksum 为 `32189936787320`。`3 1000 8 1` 仍分别为 17/19 Run，分类每迭代 12.9337 ms，证明目标从 4 降为 1 只减少指标投影，不减少或重复情景 Run。分类 inclusive/run 分别为约 0.914/0.681 ms，不能脱离不同负载直接比较。

每个情景使用同一 Plan、外部分析数据和批次种子，建立一次选择后的 LookupValues，并由 Runner 初始化自己的派生 Data。没有按目标重跑、重编 Plan 或读取外部文件；结果只增加分类投影，未引入跨情景缓存。数值 lower/upper 行为及既有 checksum 保持独立，score 使用所有非基准情景的最大绝对指标。最终 Release `all-test-targets`/`all-profile-targets` 构建及 CTest 60/60 通过（101.43 秒），Debug `all-test-targets` 构建及 CTest 60/60 通过（77.21 秒）；翻译 892 finished、0 unfinished。

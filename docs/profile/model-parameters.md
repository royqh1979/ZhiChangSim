# Model Parameters 与 Plan/Slider Profile

> 早期轮次使用旧 simulation/compilation revision 语义；当前 definition/plan 双修订与通知计数见 [Model Definition / Plan Revision](model-definition-revisions.md)。本文保留历史负载和原始结果，不据此推断新语义。

## 范围与运行命令

验证 Literal Variable、Stock 初值和 Constant Flow 的固定输入复用，以及同一参数在多个画布 Slider 面板中的刷新边界。使用 Windows、MinGW GCC 8.1、Qt 5.15.18 静态 Release，前台直接运行：

```bash
cmake --build <RELEASE_BUILD_DIR> --target profile-simulation profile-slider-groups --parallel
<RELEASE_BUILD_DIR>/tests/profile/profile-simulation.exe 1000
<RELEASE_BUILD_DIR>/tests/profile/profile-slider-groups.exe 10 20 100
```

核心新增场景使用 Stock 初值 2/3 和 Constant Flow 3/4 交替执行 1000 次，固定共享一个 Plan。Euler 两次推进后单次终值为 8 或 11，累计 checksum 必须为 9500。输出 `simulation_stock_flow_reused_compilations=1`，用于排除隐藏重编译。

术语重构后的输出映射为：`simulation_literal_*` → `simulation_model_parameter_*`，`update_literal` → `update_parameter`。历史基线保留原名，当前轮次使用新名；比较按映射逐项进行，不把名称变化当作负载变化。

## 基线与结果

| 操作 | 修改前基线 | 实现后 | 不变量 |
| --- | ---: | ---: | --- |
| Literal Variable 完整路径，1000 次 | 89.9771 ms | 85.1773 ms | 编译 1000 次，checksum 9000 |
| Literal Variable 复用路径，1000 次 | 2.5109 ms | 2.2900 ms | 编译 1 次，checksum 9000 |
| Stock 初值 + Constant Flow 复用路径，1000 次 | — | 1.8087 ms | 编译 1 次，checksum 9500 |

完整路径和复用路径的差异继续由编译次数支持，不仅依据耗时。新旧 Literal Variable 结果一致；新增两类输入的逐 Case 数值由 Core/UI 测试覆盖，profile checksum 与解析期望一致。

画布 Slider 面板使用 10 面板×20 参数、同一参数更新 100 次：

| 操作 | 实现后总耗时 | 计数结论 |
| --- | ---: | --- |
| create_panels | 89.688 ms | 10 面板、200 Slider、10 Proxy、80 手柄 |
| update_parameter | 10.501 ms | 目标刷新 1000，非目标刷新 0，编译修订不变 |
| resize_one | 0.318 ms | 仅目标尺寸改变 |
| view_restore | 54.305 ms | 面板与绑定恢复一致 |
| qds_roundtrip | 109.408 ms | 参数成员与面板数完整恢复 |

没有逐步公式解析、名称查找、额外模型公式任务或无关面板刷新证据，不需要增加缓存或新的执行通道。耗时只用于同场景复核，不作为跨机器门槛。

## 术语重构后的参数路径复测

“完整路径”包含修改公式、XML 复制、重新编译和 Run；“复用路径”固定同一个 Plan，只更新固定输入并执行 Run。二者都不能替代纯积分/模型计算测量。固定 Release、相同模型、1000 次 Run，结果如下；耗时均为总毫秒数：

| 场景 | 重构前 | 重构轮 1 | 重构轮 2 | 不变量 |
| --- | ---: | ---: | ---: | --- |
| Literal/Model Parameter 完整路径 | 85.1773 | 90.2160 | 91.7955 | 编译均为 1000 次；完整 XML 副本包含新增 parameter/range 元数据 |
| Literal/Model Parameter 复用路径 | 2.2900 | 2.2834 | 2.4518 | 编译均为 1 次，checksum 9000 |
| Stock 初值 + Constant Flow 复用路径 | 1.8087 | 1.8239 | 2.1736 | 编译均为 1 次，checksum 9500 |
| 画布 Slider 面板参数更新 | 10.5010 | 10.5590 | 10.8950 | 目标刷新均为 1000，非目标刷新均为 0，编译修订不变 |

## 纯积分与模型计算复核

`profile-simulation 1000` 另含固定 Plan 的纯计算场景：标量指数模型各执行 1000 个 Euler/RK4 Run，每 Run 1000 步；数组模型为 16 元素、1000 个 Euler Run。它们不包含编译、XML 复制或 Slider 更新。最初两轮非交错结果为：

| 场景 | 重构前两轮 ms | 重构后两轮 ms | 归一化口径 |
| --- | ---: | ---: | --- |
| 标量 Euler | 301.228 / 300.249 | 309.153 / 308.851 | 每步总耗时 ÷ 1,000,000 |
| 标量 RK4 | 815.804 / 819.392 | 816.853 / 798.526 | 每次求值总耗时 ÷ 4,000,000 |
| 16 元素数组 Euler | 2327.38 / 2368.08 | 2365.90 / 2359.19 | 每元素步总耗时 ÷ 16,000,000 |

为区分时间漂移与代码差异，又以重构前提交 `2eefdf0` 建立独立 Release 基线，按基线→当前顺序交错执行三轮。三轮的原始积分结果全部保留：

| 场景 | 轮次 | 基线 ms | 当前 ms | 当前相对基线 |
| --- | ---: | ---: | ---: | ---: |
| 标量 Euler | 1 | 307.650 | 311.360 | +1.20% |
| 标量 RK4 | 1 | 816.683 | 817.087 | +0.05% |
| 16 元素数组 Euler | 1 | 2353.30 | 2351.65 | -0.07% |
| 标量 Euler | 2 | 310.219 | 316.112 | +1.90% |
| 标量 RK4 | 2 | 829.419 | 866.872 | +4.50% |
| 16 元素数组 Euler | 2 | 2774.55 | 4648.38 | 环境异常，不用于归因 |
| 标量 Euler | 3 | 881.672 | 1278.93 | 环境异常，不用于归因 |
| 标量 RK4 | 3 | 1519.30 | 3390.11 | 环境异常，不用于归因 |
| 16 元素数组 Euler | 3 | 8074.84 | 11761.20 | 环境异常，不用于归因 |

第 2 轮未修改的模型公式场景整体约为正常值的 4–5 倍，第 3 轮基线本身也显著膨胀；两轮均受系统负载影响，不用其百分比判断代码回退。冷却 10 秒后第 3 轮仍异常，故不选择性删除或平均这些轮次。

第 1 轮有效交错结果同时覆盖普通模型公式求值。总耗时单位为 ms，归一化耗时单位为 ns/求值：

| 模型计算场景 | 基线总耗时 | 当前总耗时 | 基线归一化 | 当前归一化 | 变化 |
| --- | ---: | ---: | ---: | ---: | ---: |
| framework_1 | 186.6954 | 190.2655 | 186.695 | 190.266 | +1.91% |
| framework_5 | 204.2619 | 209.9253 | 40.852 | 41.985 | +2.77% |
| cached_framework_2 | 266.2447 | 266.6968 | 133.122 | 133.348 | +0.17% |
| sample_update | 325.7701 | 328.2733 | 162.885 | 164.137 | +0.77% |
| sample_hold | 298.4594 | 302.6548 | 149.230 | 151.327 | +1.40% |
| previous | 312.8763 | 311.7993 | 156.438 | 155.900 | -0.34% |
| reinitial | 260.8637 | 264.1800 | 130.432 | 132.090 | +1.27% |

有效轮次的标量 Euler 归一化耗时为 0.307650 → 0.311360 µs/步，RK4 为 0.204171 → 0.204272 µs/求值，数组 Euler 为 0.147081 → 0.146978 µs/元素步。所有 checksum、采样点数和编译次数保持不变；Core 实际 diff 仅为 `literalValues`/`restoreLiteralInputs` 等标识符改名，没有新增积分分支、查找、复制或公式任务。现有证据未显示大幅算法性回退，但 Euler 在有效测量中仍有约 1%–3% 的小幅差异，不能完全排除二进制布局或测量环境的影响，因此不再概括为“已证明完全无回退”。本次术语重构不据此引入额外性能改造。

## 元素 Slider 可见性修复复核

元素 Slider 修复只在默认模式隐藏画布面板专用的名称和紧凑当前值，不改变更新、布局切换或积分路径。真实元素 Slider、画布 Slider 面板和 Live 专项测试分别通过；新增断言保证默认模式的 Minimum/Current/Maximum 可见且 Name/Compact value 不可见，原有紧凑模式反向断言继续保留。

前台 Release `profile-slider-groups 10 20 100` 结果：`create_panels=100.532 ms`，`update_parameter=10.427 ms`（104.274 µs/次、6210 次分配、159440 字节）、`resize_one=0.313 ms`、`view_restore=77.630 ms`、`qds_roundtrip=121.171 ms`。参数更新仍为目标刷新 1000、非目标刷新 0、编译修订不变，10 面板/200 Slider/10 Proxy/80 手柄及 checksum 均正确。与上一记录 10.895 ms 属同一负载，但本次未修改紧凑模式计算路径，不把差值解释为性能收益。

完整 `profile-editor 1000` 在前台 300 秒内未返回，被工具转入后台后立即停止，没有采用该轮计时。补充尝试的小规模 `profile-editor 1` 被参数校验拒绝，`profile-editor 2` 异常退出且没有有效 CSV；二者均不视为通过，也不用于性能结论。本次可用的性能证据来自上述独立面板 profile 和完整 GUI 回归，未据此展开额外优化。

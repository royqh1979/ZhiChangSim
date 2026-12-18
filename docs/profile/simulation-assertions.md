# Simulation Assertions Core Profile

## 场景与命令

第一批覆盖标量 Boundary 与 Conditional Assertion。固定 1000 次 Run、每次 1000 个实际积分步，Euler/RK4 分别测量；每个场景只编译一次 Plan。模型为单 Stock、单 Flow，条件场景关闭 Boundary 以隔离成本，违例场景使用不会在网格点恰好归零的 −1.9 流量。

```bash
cmake --build <RELEASE_BUILD_DIR> --target profile-assertions --parallel
<RELEASE_BUILD_DIR>/tests/profile/profile-assertions.exe 1000 1000
<RELEASE_BUILD_DIR>/tests/profile/profile-simulation.exe 1000
```

正确性约束：所有通过场景的 checksum 在相同积分方法下完全一致；每个完整场景检查次数为 `1000 × 1001`，Boundary 场景比较次数为 `1000 × 1001 × 2`；false precondition 的 consequence 次数为 0，true precondition 的 precondition/consequence 次数均为 `1000 × 1001`；违例在 t=0.53 中止，保留 53 个已验证采样点，检查 54 个点。普通关闭与空计划的全部断言计数必须为 0。

## 原仿真基线与环境异常

修改前 `profile-simulation 1000`：Euler 301.560 µs/Run，RK4 806.573 µs/Run，数组 Euler 2320.580 µs/Run；`evaluation_number` 为 3.154 ns，`evaluation_step` 为 29.905 ns。checksum 分别为 2.09592e7、2.20265e7、2.87121e67。

实现后同一原 profile 在系统负载异常轮次测得 Euler 1233.870 µs、RK4 3784.890 µs、数组 Euler 11928.200 µs；同时未修改的微基准 `evaluation_number` 变为 39.885 ns、`evaluation_step` 变为 243.310 ns。所有模型与微基准同步变慢，不能把这些墙钟比值归因于断言实现。数值 checksum 不变。该轮完整保留，不用修改前快轮与修改后慢轮宣称功能回退或优化收益。

断言 profile 调试中另有两轮在违例夹具期望错误处提前退出，不作为完整性能轮次；修正期望后完成下表两轮。冷却 5 秒后的第二轮与第一轮处于同一慢速环境，相对开销可重复。

## 完成后同环境结果

下表为冷却后的完整轮次，时间单位均为 µs/Run；括号内为相对同轮 disabled 的变化。

| 方法 | 场景 | 时间 | 检查/Run | Boundary 比较/Run | Precondition/Run | Consequence/Run |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| Euler | disabled | 1295.931 | 0 | 0 | 0 | 0 |
| Euler | empty | 1266.588 (−2.26%) | 0 | 0 | 0 | 0 |
| Euler | boundaries | 1303.362 (+0.57%) | 1001 | 2002 | 0 | 0 |
| Euler | precondition false | 1363.927 (+5.25%) | 1001 | 0 | 1001 | 0 |
| Euler | precondition true | 1636.389 (+26.27%) | 1001 | 0 | 1001 | 1001 |
| Euler | violation | 73.976 | 54 | 54 | 0 | 0 |
| RK4 | disabled | 3698.745 | 0 | 0 | 0 | 0 |
| RK4 | empty | 3709.488 (+0.29%) | 0 | 0 | 0 | 0 |
| RK4 | boundaries | 3701.238 (+0.07%) | 1001 | 2002 | 0 | 0 |
| RK4 | precondition false | 3754.819 (+1.52%) | 1001 | 0 | 1001 | 0 |
| RK4 | precondition true | 4162.020 (+12.52%) | 1001 | 0 | 1001 | 1001 |
| RK4 | violation | 156.511 | 54 | 54 | 0 | 0 |

前一完整轮次对应 disabled/boundaries/precondition true：Euler 1283.497/1259.923/1626.282 µs，RK4 3577.546/3603.144/3882.649 µs；方向一致。违例 checksum 为 1529.9999999999775，通过场景 Euler checksum 为 1105.1653926032357，RK4 为 1105.1709180756266。

## 热点与冗余审查

- 每个场景 `plan_compilations=1`；运行期没有公式解析、宏展开或名称绑定。
- 关闭和空计划的 checks、Boundary 比较及条件求值均为 0；普通路径只在当前点增加一次空计划判断。
- Boundary 直接读取 StateSlot 标量并比较，没有创建 AST、ArrayValue 副本或诊断容器；诊断只在失败点追加。
- false precondition 完全短路 consequences；true precondition 只求值一次，consequence 次数与检查点一致。
- Euler/RK4 都是初始点加实际完整步数，违例为 54 点；没有 RK 中间阶段检查。
- 本批不修改积分、状态函数、历史采样或数组执行，也未基于墙钟波动追加优化。后续数组 Boundary 与 Input Grid 必须扩展独立场景，不能复用本批标量结论。

## UI Profile

```bash
cmake --build <RELEASE_BUILD_DIR> --target profile-assertions-ui --parallel
<RELEASE_BUILD_DIR>/tests/profile/profile-assertions-ui.exe 100
```

100 次真实控件构造/刷新及状态切换结果：

| 操作 | 总耗时 ms | 每次 µs | 校验值 |
| --- | ---: | ---: | ---: |
| Boundary 对话框构造 | 1279.220 | 12792.200 | 300（3 页 × 100） |
| Assertion 对话框构造 | 698.518 | 6985.180 | 200（2 consequences × 100） |
| 100 断言的 Model 面板刷新 | 9.452 | 94.515 | 10000 |
| 工具栏状态切换 | 0.239 | 2.388 | 50 |

每次面板刷新均核对 7 个分类和 100 个断言条目；状态切换前后 simulation/compilation revision 完全不变。没有逐步创建对话框、重复编译或文档修订。构造计时包含 Qt 控件树建立，不作为仿真执行耗时；核心执行开销以上述 Core profile 为准。

## 2026-12-18 断言后件与诊断文本修订

前台 Release 重跑 `profile-assertions 1000 1000` 和 `profile-assertions-ui 100`。Euler/RK4 的 disabled、empty、boundaries、precondition false/true 与 violation 场景均保持原有检查、比较、短路和求值次数，所有 checksum 不变；例如每种完整条件场景仍为 1,001,000 次检查，false precondition 的 consequent 求值为 0，true precondition 为 1,001,000 次，violation 仍在 54,000 次总检查后按原边界结束。

本轮总墙钟 70.943 秒（含构建与两个 Profile）；UI 构造在当前系统负载下为 Boundary 6396.080 ms、Assertion 3272.560 ms，Model 面板刷新 54.667 ms，工具栏切换 0.601 ms，校验值仍分别为 300、200、10000、50。文本翻译只在诊断产生时执行，成功路径没有新增公式求值、名称查找或 Plan 编译；现有计时没有提供需要修改生产代码的热点证据，不做额外优化。

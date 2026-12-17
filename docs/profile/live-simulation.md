# 实时仿真 Profile

日期：2026-12-11。环境：Windows、MinGW GCC 8.1、Qt 5.15.18 静态 Release；直接前台运行，不在调试器中计时。

## 工具与固定负载

工具为 `tests/profile/LiveSimulationProfile.cpp`，目标 `profile-live-simulation`：

```bash
export PATH="/d/qt/mingw64/bin:/d/qt/qt5-static-64/bin:$PATH"
cmake --build /r/build-qdynamic-simulator-qt5-release --target profile-live-simulation --parallel 4
QT_FORCE_STDERR_LOGGING=1 QT_QPA_FONTDIR=C:/Windows/Fonts \
  /r/build-qdynamic-simulator-qt5-release/tests/profile/profile-live-simulation.exe 30 2000
```

两个参数依次为各场景实际修改次数和每次 Run 的积分步数。Literal 模型由 `rate = 2`、`output = rate` 组成；Definition 模型由常量 Lookup、原始 Data 及两者求和的 output 组成。标准负载的时间范围为 0…2000，TIME STEP/SAVEPER 均为 1，因此每次 Run 发布 2001 个样本。程序使用真实 QThread Worker、MainWindow、ChartItem 和 Qt Charts，不创建结果文件或仓库外临时负载。

输出 CSV 字段为：场景、输入变化数、实际启动 Worker 数、发布 Live Run 数、活动 Canvas Chart 重建数、Plan 编译数、Data 准备数、外部分析/文件读取数、总毫秒、每次变化毫秒、P50/P95/最大毫秒和最终 checksum。串行场景的分布是每次“修改 Literal → Worker 完成 → Live 发布 → 活动 Chart 序列替换”的端到端延迟；等待结束后处理一次 Qt 事件。它是本机软实时测量，不承诺固定帧率或硬实时截止期限。

场景：

- `serial_controller`：无 Chart，逐次等待最后一次值发布后再修改，隔离 Plan 复用、Worker 调度和 Run 发布。
- `serial_single_chart`：一张活动 Chart，逐次执行同样的端到端更新，要求每次只增加一次 Chart 重建。
- `burst_single_chart`：不进入事件循环，连续写入 30 个值，再等待最终值；验证 latest-wins 只发布并绘制最终结果。取消的 Worker 计入启动数，不计入发布数。
- `definition_controller`：交替修改常量 Lookup 表和原始 DataSeries，每次实际修改后紧接着写入相同 Lookup/Data 定义；验证实际定义变化刷新，相同定义不增加 Worker、发布或编译。输出为两者之和，checksum 为逐样本加权和。
- `lookup_choice_controller`：连续执行 30 次 Base/High Model Parameter 选择，普通公式与派生 Data 同时使用当前表；验证每次实际选择的发布和 DataInitializer、固定 Plan、外部分析与 checksum。2026-12-17 结果见 [Lookup 参数 UI Profile](lookup-parameters.md#6-混合-parameter-panel-与-live第-2-步)。

三个 Literal 场景断言 `compilationCount == 1`；Definition 场景断言 `compilationCount == changes + 1`，且启动/发布数均等于实际修改数。Literal 串行 checksum 为 64096064，最终 Literal 为 32；突发 checksum 为 124186124，最终 Literal 为 62。checksum 包含最终 Literal 和逐样本加权输出，程序同时按模型解析结果计算期望值，不匹配即失败。Definition 场景也按最终 Lookup/Data 值计算期望 checksum。

## 原始结果

首轮及随后连续三轮均使用同一 Release 可执行文件和负载。保留全部轮次，不选择性平均。

| 轮次 | 场景 | 启动 / 发布 / Chart 重建 / 编译 | 总 ms | 每次 ms | P50 ms | P95 ms | 最大 ms |
| --- | --- | --- | ---: | ---: | ---: | ---: | ---: |
| 1 | serial_controller | 30 / 30 / 0 / 1 | 22.421 | 0.747 | 0.730 | 0.889 | 0.897 |
| 1 | serial_single_chart | 30 / 30 / 30 / 1 | 645.099 | 21.503 | 21.240 | 24.890 | 27.166 |
| 1 | burst_single_chart | 30 / 1 / 1 / 1 | 42.137 | 1.405 | — | — | 42.137 |
| 2 | serial_controller | 30 / 30 / 0 / 1 | 22.450 | 0.748 | 0.709 | 0.998 | 1.038 |
| 2 | serial_single_chart | 30 / 30 / 30 / 1 | 657.967 | 21.932 | 21.831 | 23.388 | 28.496 |
| 2 | burst_single_chart | 30 / 1 / 1 / 1 | 42.318 | 1.411 | — | — | 42.318 |
| 3 | serial_controller | 30 / 30 / 0 / 1 | 23.389 | 0.780 | 0.765 | 0.901 | 1.157 |
| 3 | serial_single_chart | 30 / 30 / 30 / 1 | 658.861 | 21.962 | 21.847 | 23.111 | 27.511 |
| 3 | burst_single_chart | 30 / 1 / 1 / 1 | 42.683 | 1.423 | — | — | 42.683 |
| 4 | serial_controller | 30 / 30 / 0 / 1 | 23.850 | 0.795 | 0.711 | 1.378 | 1.855 |
| 4 | serial_single_chart | 30 / 30 / 30 / 1 | 650.320 | 21.677 | 21.494 | 24.684 | 26.798 |
| 4 | burst_single_chart | 30 / 1 / 1 / 1 | 43.244 | 1.441 | — | — | 43.244 |

四轮 checksum 均与上述固定值一致，无失败或异常轮次。

用户评审修正后，以同一负载复测一轮：Controller 30/30/0/1，总 23.983 ms、每次 0.799 ms、P95 0.984 ms；单图 30/30/30/1，总 685.186 ms、每次 22.840 ms、P95 25.455 ms；突发 30/1/1/1，总 43.016 ms，checksum 全部不变。该轮保留为最终界面语义下的数据，不用早期较低耗时替代；计数不变量均未改变。

恢复无显式 Range 的默认 Slider 后，在系统负载较高时复测一轮：Controller 总 56.643 ms、每次 1.888 ms、P95 4.067 ms；单图总 655.567 ms、每次 21.852 ms、P95 24.024 ms；突发总 54.488 ms。启动/发布/重建/编译计数仍为 30/30/0/1、30/30/30/1 和 30/1/1/1，checksum 不变；Controller 墙钟上升不归因于 Slider 展示修改。

Run results 接入 Live Graph/Data/Causes、左侧临时项和 Compare 后，隐藏结果对话框仍逐次重建，单图串行复测为 906.111 ms、每次 30.204 ms、P95 32.915 ms。改为隐藏期间只记录 deferred Live 更新、可见时持续刷新且 show 时只补一次后，同一轮单图为 502.086 ms、每次 16.736 ms、P95 17.554 ms；Controller 为 23.980 ms、每次 0.799 ms，突发为 36.300 ms。三类场景的启动/发布/重建/编译计数与 checksum 均不变。普通命名 Run 不经过 deferred 路径，避免额外表图重建清除 tooltip。

结果变量改为当前模型列表并移除 Run Combo 后复测：Controller 23.734 ms、每次 0.791 ms，单图 508.231 ms、每次 16.941 ms、P95 19.794 ms，突发 39.859 ms；计数和 checksum 仍不变，隐藏结果对话框没有新增逐次重绘。

RunPresentation 统一及 Live 图例置首、序列最后绘制后，前台复测：Controller 22.791 ms、每次 0.760 ms、P95 0.900 ms，单图 520.211 ms、每次 17.340 ms、P95 23.333 ms，突发 36.809 ms。启动/发布/重建/编译计数仍为 30/30/0/1、30/30/30/1 和 30/1/1/1，checksum 不变；没有新增 Live Worker、Plan 编译或活动 Chart 重建。

共享 CanvasWidgetItem 与紧凑 ScalarLiteralSlider 后复测：Controller 25.337 ms、每次 0.845 ms、P95 1.466 ms，单图 410.140 ms、每次 13.671 ms、P95 18.288 ms，突发 30.572 ms。三类启动/发布/重建/编译计数和 checksum 均不变；没有新增 Worker、编译或活动图重建。

2026-12-16 Lookup/Data revision 修复后，使用 `30 2000` 前台复测：Literal Controller 为 30/30/0/1，总 19.953 ms、每次 0.665 ms、P95 0.747 ms；单图为 30/30/30/1，总 484.314 ms、每次 16.144 ms、P95 20.471 ms；突发为 30/1/1/1，总 36.117 ms，三项 checksum 均不变。新增 Definition Controller 为 30/30/0/31，总 29.087 ms、每次 0.970 ms、P95 1.285 ms、最大 1.422 ms，checksum 126189063；每次实际修改恰好增加一次 Worker、发布和编译，穿插的相同定义写入没有增加计数。

## 热点与冗余审查

- 串行 Controller 每次约 0.75–0.80 ms，单活动 Chart 每次约 21.5–22.0 ms；当前端到端成本主要在 2001 点的 Qt Charts 序列、坐标轴和图例重建，不在积分或 Plan 编译。该结论有无图对照和逐次计数支持，但不是采样 profiler 的 self-time 分解。
- 每个串行输入只启动/发布一次，活动 Chart 只重建一次；30 次输入始终只编译一次。未发现重复解析、重复 Plan 建立或同一 Live 发布触发多张活动图重建。
- 突发输入实际启动 30 个 Worker，其中 29 个被协作取消，只发布并绘制第 30 个值。取消和等待使突发总耗时约 42–43 ms，没有排队执行 30 次积分和绘制。
- Causes Strip 在变量结构不变时复用现有子图并调用保留视图的更新入口；Graph 只在用户已经缩放/平移时恢复旧 X/Y 范围，未调整视图时仍按新数据自动定界。
- Definition Controller 的 30 次实际 Lookup/Data 编辑对应 30 次启动/发布和 30 次额外编译，初始编译一次；相同定义通知没有产生额外任务或编译。当前未发现重复 Plan 建立，不增加第二套定义缓存或跳过编译的兼容路径。
- 当前计数没有证明额外冗余，本阶段不追加增量点更新、缓存或另一套绘图通道。若后续需要降低大图重绘成本，应先取得 Qt Charts 内部 self-time 热点，再独立评审优化范围。

## 测量工具修正

初版 profile 的串行计数 lambda 以长命 Controller 为 receiver，却按引用捕获函数局部计数器；后续突发运行触发悬空写并在 Release 下崩溃。栈定位后改为与局部计数器同寿命的 QObject context，返回时自动断开。修正后上述四轮全部通过。该问题位于 profile 脚手架，未据此修改生产代码。

# Run 显示一致性结构修正计划

创建时间：2026-12-12 10:18:19（Asia/Shanghai）

## 目标与问题

运行结果和 Canvas Chart 当前分别维护颜色：MainWindow 按目录顺序补充分配，Qt Charts 又自行选择默认色，导致同一 Run 跨图颜色不一致。运行结果在 Live 存在时直接替换全部命名 Run；Canvas Chart 把图例创建顺序和序列绘制顺序绑定，无法同时满足 Live 图例置首和曲线最后绘制。颜色不是 Run 会话身份的一部分，目录对账前也不存在稳定分配时点。

目标不是增加局部特判，而是建立单一 Run 展示身份和统一序列规则：

- `SimulationController` 的 `RunCatalogEntry` 持有非持久 `RunPresentation`（颜色和线型）；普通 Run 完成、快照创建、目录发现时立即分配。
- 前 32 个预设颜色用于实线，第二组 32 个复用颜色但用于虚线，共 64 种组合；超过后继续生成新颜色，任何现有 `(color,lineStyle)` 组合不得重复。Live 使用独立固定展示，不进入命名 Run 分配序列。
- 改名、Load/Unload/Reload、Refresh 和 View 切换保持展示身份；覆盖产生的新 RunId 重新分配，Delete 移除。展示身份不进入 `.qdsrun`、QDS、Core SimulationRun 或 undo。
- 所有折线图通过同一入口应用 RunPresentation。运行结果与 Canvas Graph 的命名 Run 和 Live 同时显示；图例中 Live 置首，序列中命名 Run 先添加、Live 最后添加，使 Live 可以覆盖其它曲线。
- 新创建 Canvas Chart 的默认宽、高分别为原 480×360 的 5/7，即 2400/7×1800/7；已有持久尺寸和最小调整尺寸不变。

## 范围与非目标

只修改应用层 Run 目录、图表展示、MainWindow 会话接线、对应设计/测试/profile 和默认 Chart 尺寸。Run 数值、文件格式、Loaded 语义、Worker、Plan、撤销、View/Layer 和其它图表配置不变。不建立通用图表插件框架，不改变用户选择的 Line/LinePoints/Points 绘制类型，不处理多变量 Graph。

## 迁移步骤

1. 在 `run-persistence.md`、`canvas-charts.md`、`simulation-ui.md` 和 `live-simulation.md` 固定上述权威与顺序规则。
2. 先增加目录展示身份、运行结果多 Run+Live、跨图颜色/线型、Canvas Live 图例/序列顺序、默认尺寸及超过 32/64 组合的正式断言。
3. 将展示分配集中到 SimulationController 的全部 RunCatalogEntry 创建入口，删除 MainWindow 的 `m_runColors/m_nextRunColor` 和 CanvasChartWidget 的颜色副本。
4. 由 TimeSeriesChartWidget 统一应用 RunPresentation；分离 Canvas 图例构建与序列追加顺序；修正运行结果的 displayedRuns 为命名 Run 加 Live，而不是二选一。
5. 运行 TestRunCatalog、TestLiveSimulation、TestCanvasCharts 专项，执行 canvas/live profile 并审查重建次数和重复颜色目录遍历；再执行 Release 后 Debug 全量回归。

## 验收边界

- 32 个实线组合、随后 32 个虚线组合及第 65 个 Run 均不与现有组合冲突；改名、加载状态变化和 Refresh 不变，覆盖和删除符合 RunId 生命周期。
- 同一 Run 在 Run results 与所有 Canvas Graph/Causes Strip 中颜色、线型一致，Run 文件不含展示字段。
- Live 与全部已勾选 Run 同时出现在 Graph/Data/Causes；Live 在两侧图例置首，且是 Graph 最后一条序列；取消某 Chart 的 Live 不影响其它 Chart。
- 默认 Chart 尺寸精确为原值的 5/7，旧 QDS 尺寸、resize 和 undo/redo 不变。
- 无第二份 Run→颜色表或 Qt Charts 默认色逃逸路径；无新增全图重建、文件 I/O 或 Run 数据复制。
- 完成后停止等待用户审核，不自动提交、合并或推送。

## 实施记录

- 在 `feature/run-presentation-consistency` 分支完成单一垂直迁移：RunCatalogEntry 增加非持久 RunPresentation；普通完成、快照和目录发现三个入口统一分配；MainWindow/Canvas 颜色副本及 Qt Charts 最终默认配色路径删除。
- 32 实线＋32 虚线及第 65 个新颜色的分配生命周期由 `TestRunCatalog::presentationLifecycle()` 覆盖；目录发现、改名、刷新、覆盖和 Load/Reload 均有正式断言。
- Run results 改为表格 Live 置首、Graph/Causes 命名序列在前且 Live 最后；Canvas 先创建 Live 图例再创建命名图例，序列仍最后追加 Live。跨结果图和两张 Canvas Graph 的颜色/线型逐项对照 SimulationController。
- 缩小默认尺寸后发现 QStackedWidget minimumSizeHint 把 Proxy 撑出 body；先补充设计约束，再让 Stack 使用 Ignored 尺寸策略。缩放光标测试原硬编码旧 480×360，已改为读取当前 ChartDefinition，未删除原场景。
- Release 专项全部通过：TestRunCatalog 9 项、TestLiveSimulation 12 项、TestCanvasCharts 14 项。
- 前台 Release profile 全部通过：`profile-run-catalog 200 1000`、`profile-canvas-charts 10 200 100`、`profile-live-simulation 30 2000`。RunCatalog 200 项对账 34.064 ms；Canvas 重建计数 10/1/0/10/10/1/1/1；Live 启动/发布/重建/编译计数与 checksum 不变。详细数据已写入对应 `docs/profile/` 文档，没有实施额外性能优化。
- Release 后 Debug 全量回归均构建 `all-test-targets`，CTest 各 48/48 通过。自审删除旧颜色目录、默认配色和过期设计描述，未发现第二套 RunPresentation 权威或额外临时产物。
- 用户已审核并授权提交、合并和推送，计划完成。

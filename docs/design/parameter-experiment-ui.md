# 参数扫描 UI 设计

状态：待评审。功能定位与三族边界见 [参数扫描、分布计算与优化设计](parameter-experiments.md)，执行器与 Controller 边界见 [参数实验执行器设计](parameter-experiment-executor.md)。本文档把参数扫描（Independent/Cartesian）的界面细化为可实施方案；Monte Carlo/LHS 属于分布计算功能，其统计与 UI 另行设计，不进入本文档。

## 1. 范围与边界

本阶段交付参数扫描的设置对话框与结果视图，复用第一阶段 `evaluateExperiment()`、`buildExperimentMatrix()`、`SimulationController::startExperiment()` 和 `experimentTerminated` 信号，不修改 Core 执行语义。

- UI 只产生 Independent/Cartesian 的 `ExperimentSpec` 并展示不可变 `ExperimentResult`，不自行拼接参数值、不重算摘要指标。
- 矩阵预览与正式执行使用同一个 `buildExperimentMatrix()`，预览不另写生成逻辑。
- 结果视图服务扫描的三类用途（机理理解的系统化部分、确定性鲁棒性、情景比较与有界优选）：逐 Case 摘要、跨 Case 极值高亮、逐 Case 完整轨迹。不使用 optimization 等暗示寻优承诺的文案。
- 结果对话框预留与交互式模拟的连接点（"Explore interactively" 与自定义列表"加入当前值"），在交互式模拟实现后作为后续子阶段接入；首版结果视图本身不依赖交互会话。
- 首版不持久化实验配置，不提供报告复制，不修改 `lastRun()`/RunCatalog 命名 Run，不自动创建普通 Chart 或改变任何 Chart 的 Run 显隐。
- 应用某组参数回写 Document 不属于本阶段；结果视图完全只读。

## 2. 入口与启用条件

Simulation 菜单和模拟工具栏新增共享 QAction `Parameter sweep...`（objectName `experimentAction`），位于 Sensitivity to all 之后，使用独立图标 `icons/experiment.svg` 并登记 `icons.qrc`。

- 启用条件：当前无活动任务（`!isBusy()`）且文档至少存在一个 `Document::isScalarLiteralVariable()` 接受的标量 Literal。不要求画布选择；参数和目标都在对话框内选择。
- 启用状态在 `updateSimulationControls()` 与 busy 变化时同步刷新，与 `m_sensitivityAction` 同一处维护。
- 入口不写 Document；只有显式点击 Run 才经 `SimulationController::startExperiment()` 创建批次。

## 3. 基准值共享辅助

`SimulationController.cpp` 匿名命名空间中的 `currentScalarLiteralValues(const Document&)` 是"当前标量 Literal 快照"的唯一权威实现。设置对话框预览矩阵需要同一快照，因此把它提取为应用层可复用声明（SimulationController 公开静态函数），Controller 三个启动入口与设置对话框共用，不复制第二份遍历逻辑。

## 4. 设置对话框 ExperimentSetupDialog

模态对话框，构造输入为 `const Document &`，accept 后输出 `ExperimentSpec`。内部维护参数行状态，切换模式不清空已输入内容。

### 4.1 模式

模式选择仅 Independent / Cartesian 两项，默认 Independent。切换模式保留各参数已输入内容。

### 4.2 参数区

列出文档全部标量 Literal（按 Model 面板 Variables 分类顺序），每行：

- 启用勾选与显示名；勾选才进入 Spec。
- 来源选择 Range 或自定义列表。
  - Range：minimum/maximum/step 三个数值输入。元素已设置 Simulation range 时预填其副本；否则预填 minimum = maximum = 当前 Literal 值、step = 1，由用户修改。
  - 自定义列表：单行文本，空白/逗号分隔，保持输入顺序；解析失败（空、NA、非有限）在预览区报错。

### 4.3 目标区

复用 Sensitivity 目标规则：标量 Stock/Variable/Flow 可勾选，Data、Lookup、数组、Comment/Cloud/Connector 不进入列表。构造时预填画布当前选中元素中的合法目标（与 SensitivityTargetDialog 的过滤一致），至少勾选一个目标才能运行。

### 4.4 预览与校验

参数、模式任一变化时，用第 3 节的共享快照调用 `buildExperimentMatrix(spec, baseValues)` 同步重算预览（不触发 Run）：

- 显示每个已启用参数的实际取值序列（序列过长时显示前若干个加总数）、Case 数和总 Run 数（1 + Case 数）。
- 显示校验错误列表（重复/缺失参数、非法 Range、空 List、NA/Inf、规模溢出等）；有错误时禁用 Run 按钮。
- 预览在 GUI 线程同步执行：矩阵规模已由 Core 校验限制，合法输入下生成耗时按第一阶段 profile 为亚毫秒级，不需要后台线程。

### 4.5 输出

`accept()` 仅在预览无错误且至少一个参数、一个目标时可用；输出仅含 `ExperimentSpec`（含 displayName 用于结果表头；`sampleCount` 恒 0、`designSeed` 恒空），不输出矩阵，正式执行由 Controller 重新生成。

## 5. 结果对话框 ExperimentDialog

非模态单实例（仿 SensitivityDialog），由 MainWindow 持有并复用。`start(const ExperimentSpec &)` 清空旧结果进入运行态；`showResult(std::shared_ptr<const ExperimentResult>)` 由 `experimentTerminated` 驱动。

### 5.1 布局

- 顶部表单：Target 下拉框，列出结果中的目标（请求顺序），显示 displayName、以 nameKey 为数据。
- 状态行：批次状态、Run 数、实际 Run 种子；失败时显示诊断。
- 摘要表：首行为 Baseline（无参数扰动，Difference 列显示 0），其后每行一个 Case，按 `caseIndex` 升序。列：Case 编号（UI 生成的显示号，从 1 开始）、每个参数的实际值（列头用 displayName）、Final value、Average value、Minimum、Maximum、Final difference、Average difference。
  - 失败 Case 行保留实际参数值，摘要单元格留空（不写零），状态与诊断显示在状态列和 tooltip。
  - 当前目标下 Final value 最大/最小的成功 Case 行以文字标记（如 "max"/"min"）高亮，服务有界优选用途；仅为只读参考，不使用"最优"文案。
  - 目标摘要只对成功 Run 存在；切换 Target 只换列数据源，不重算、不重跑。
- 下方 QSplitter/QTabWidget：Graph 页使用现有 `TimeSeriesChartWidget`、Table 页使用现有 `SimulationTableModel`，显示当前选中摘要行的 Run 与基准 Run 两条曲线（命名为 Baseline 与 Case n）。选中摘要行变化时只重填图表/表格。
- 按钮：Cancel（仅运行中可用，发 `cancelRequested`）和 Close。`reject()` 在运行中先请求取消再关闭。

### 5.2 状态规则

- 批次 Cancelled：显示取消状态，不展示部分矩阵（Core 首版不发布部分结果）。
- 批次 Failed：已成功 Case 仍可选中查看；基准失败时状态行显示诊断、摘要表为空。
- 结果对象发布后不可变且不持有 Document/Plan 指针；文档随后编辑、替换或销毁不影响已显示结果。
- 切换 Case、Target、Graph/Table 页均不触发新 Run；只有设置对话框的 Run 创建新批次。

## 6. MainWindow 集成

- 新增 `showExperiment()`：构造 `ExperimentSetupDialog`（模态）；accept 后取 Spec，创建或复用 `ExperimentDialog` 并 `start(spec)`、show/raise，然后调用 `m_simulation->startExperiment(spec)`；返回 false（如并发占用）时关闭结果对话框。
- `experimentTerminated` 路由到 `m_experimentDialog->showResult()`，与 sensitivityTerminated 同一模式。
- `ExperimentDialog::cancelRequested` 连接 `SimulationController::cancel()`。
- 文档替换/关闭后再次打开入口时，设置对话框按新文档重新构造；已打开的结果对话框保留旧批次结果。

## 7. 图标与翻译

- 新增 `src/app/resources/icons/experiment.svg`，沿用统一彩色 SVG 几何与配色规则，登记 `icons.qrc`；TestIcons 覆盖新 action 图标存在性。
- 全部用户可见字符串使用 `tr()` 英文，中文翻译只改 `translations/qds_zh_CN.ts`。

## 8. 测试与 profile

新增 `tests/app/TestExperimentDialog.cpp`，GUI 测试遵循真实控件与显式坐标约定：

- 设置对话框：Literal 列表完整性与排序、Range/List 输入随来源切换且模式切换保留、非法 Range/空 List/NA 禁用 Run 并显示诊断、预览 Run 数与 `buildExperimentMatrix` 一致、目标预填与勾选约束。
- 结果对话框：摘要表逐格对拍 `ExperimentResult`（含 Baseline 行、失败 Case 行和 max/min 标记）、Target 切换只换数据、Case 选择更新图表与表格内容、切换不重跑（结果对象不变）、运行中 Cancel 发出取消请求、关闭后结果不依赖 Document。
- MainWindow：`experimentAction` 启用条件（busy、无 Literal 文档）、`experimentTerminated` 路由、启动失败关闭对话框。
- profile：在 `docs/profile/parameter-experiments.md` 追加 UI 小节，用正式负载（Cartesian 256 Case）测量摘要表重建、Target 切换和 Case 切换重绘耗时，Release 前台运行，记录 Case 数与结论；完成专项验证后执行 Release 后 Debug 全量回归。

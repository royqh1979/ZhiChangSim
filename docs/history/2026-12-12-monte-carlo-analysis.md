# Monte Carlo 分布计算实施计划

创建时间：2026-12-12 13:18:04（Asia/Shanghai）

## 背景与决定

用户重新评估全参数网格的价值：如果只是执行 Cartesian 并展示巨大 Run 表或全部曲线，价值有限。记录结论为：网格只在实时仿真发现兴趣区域后，用于一维/二维指标曲线、热图、行为分类和边界分析；点击局部 Case 回到 Live，不优先做全参数网格 UI。拉丁方属于分布计算而非网格寻优。

下一项改为 Monte Carlo 分布计算，复用已完成的执行器，不实现自动优化。用户最初明确默认总样本数 10000 并要求进度条；看到 N=10000 的实测性能后，复审决定将默认值调整为 50000。

## 目标与范围

在 `feature/monte-carlo-analysis` 完成一个垂直功能：

- 每个常量独立 Fixed 或指定随机分布，所有参数共享 N=50000 个样本行，共 N 个 Run；种子自动产生且不在界面显示。设计复审取消基准 Run：单点对照没有统计意义，模型含随机函数时单次实现不能作为参考。
- 复用 Plan、取消和 generation；在 UI 线程同步循环，每个 Run 后更新标准模态 QProgressDialog 并处理事件，不新增 Worker/QThread；取消不发布部分结果。
- 新增独立分布投影：最终值均值/样本标准差/标准误/极值/P05/P25/P50/P75/P95、直方图、箱线图，以及随时间的均值和分位数带。
- 模态对话框包含全参数表、目标勾选、Start/Cancel、Summary/Histogram/Box plot/Time bands 和成功/失败诊断；目标切换不重跑。用户复审后决定打开期间保留完整 Case/Run，关闭时释放结果，轻量配置保留。
- Export... 由独立 I/O 层导出 Case 宽表、目标摘要和时间带三个 UTF-8 CSV，不导出完整 Case 时间序列；失败目标留空并覆盖写入，报告具体文件错误。
- 完整单元测试、真实 UI 测试、N=50000 profile、Release 后 Debug 全量回归。

详细权威规则见 `docs/design/monte-carlo-analysis.md`。

## 非目标

不做 LHS、模型内随机重复、Sobol、参数相关性、联合分布、网格 UI、优化、实验持久化、Case 自动命名 Run 或 Python 集成。

## 步骤与验收

1. 记录网格定位并定稿 Monte Carlo 设计。
2. 先写分布统计、进度和执行/UI 失败测试。
3. 实现独立分布投影、同步进度和模态对话框，复用现有执行器。
4. 验证取消、失败、reset、重复启动、销毁顺序和 RunCatalog/Live 隔离。
5. 前台 N=50000 profile 后执行 Release 后 Debug 全量回归，自审并停止等待用户审核。

未经明确授权不提交、合并或推送。

## 实施与验收记录

- 完成 Core 分布描述、抽样、分布统计和时间带，复用既有执行器；Monte Carlo/LHS 不执行基准 Run，确定性模式语义不变。同步 UI 入口只通过返回值交付结果，Live 按既有规则抢占，不创建 Worker/QThread。
- 完成模态配置/结果对话框、逐参数全字段表、标准进度对话框、Summary/Histogram/Box plot/Time bands。默认 N 经复审由 10000 调整为 50000；打开期间保留完整 Case/Run，关闭时通过结果代数忽略迟到结果并释放数据，轻量配置保留。
- 完成独立 I/O 的三类 CSV 导出，执行配置随结果冻结；覆盖 Unicode、逗号、双引号、换行、失败空值、覆盖和打开失败。直方图误用未排序首尾值的问题由真实随机 UI 测试定位，改为使用统计极值并保留回归断言。
- Core 15/15、I/O 导出 4/4、Monte Carlo UI 9/9、同步 Live 抢占专项通过；翻译 687 条全部 finished。测试覆盖 N=1、同值、全部 Case 失败、非法配置、多目标、重复 Start、取消/reset/关闭和 Controller 销毁。
- Release profile 使用 `profile-experiment 3 100 2 2 10000` 和 `1 100 2 2 50000`，记录矩阵、Case、摘要、分布聚合、通知数、checksum 和结果序列规模。N=50000 总执行 inclusive 约 5.31 秒，分布聚合约 2.49 秒；用户知悉成本后保留默认值和完整结果表示，不做流式优化。插桩开关已恢复 OFF。
- 最终 Release 全量为 49/51：`editor-commands` 与 `editor-sensitivity-dialog` 中既有 Windows 剪贴板断言因 `OpenClipboard` COM 错误失败；新增实验、I/O、Monte Carlo、图标、菜单和翻译检查全部通过。单独复跑剪贴板场景仍失败，未修改无关测试或强制静态 Qt 使用 offscreen。
- 最终 Debug 全量 51/51 通过。当前仍有 Release 环境验收阻塞，未提交、未合并、未推送，保留工作区等待用户审核。

## 界面复审与键盘默认按钮修正

- 用户要求缩小默认对话框、Distribution parameters 列 Stretch，并改为 Parameters/Results 两个主 Tab；Results 顶部单一目标 Combo 与运行结果一致。执行和导出仍覆盖全部合法目标，切换显示目标不重跑。
- WFINV 正式回归确认：分布 Combo 中按 Enter 会触发 autoDefault Start，导致非预期的 50000 Case 执行和进度框。按钮统一禁用 autoDefault，只有显式 Start 点击可执行；该键盘路径保留为正式断言。

### 复审验收补充

- 用户随后明确实际操作为鼠标而非 Enter。使用哈希完全相同的 `R:/WFINV.mdl` 与 `tests/data/wfinv.mdl`，真实鼠标打开 productivity 的 Combo 并点击 Normal，修改前后均未触发编译、Busy 或进度框；因此不把 Enter 问题宣称为该鼠标场景的根因。鼠标与键盘两条路径均保留回归，按钮 autoDefault 已禁用。
- 初版双 Tab 在高 DPI 环境被同一行运行控件撑大到 921×566。样本数和 Start/Cancel 拆成两行，表格/图表允许较小初始高度，最终默认尺寸断言为 760×520；Distribution parameters 列使用 Stretch。
- 结果目标改为 Results 页单一 Combo，执行和 CSV 覆盖全部合法目标；切换不重跑，关闭保留 Combo 配置但释放实验结果。Monte Carlo 专项 10/10 通过，翻译 687 条全部 finished。
- UI 复审后的同场景 N=50000 profile 两轮总执行 inclusive 分别为 11754.1 ms 和 11605.2 ms，分布聚合分别为 8648.76 ms 和 8551.13 ms。Core/IO/profile 相对提交 `3056f92` 无差异，无遗留测试进程；保留异常轮次并归为测量环境波动，不归因于 UI 修改，也不据此实施优化。
- 最终 Release 全量曾出现一次既有 `connectorAnnotationTools` 未执行断言，单独复跑通过后再次全量 51/51；此前剪贴板失败在本轮消失。最终 Debug 全量 51/51。未自动提交本轮复审修改。

### 一次性进度窗修正

用户截图显示 Start 仍启用、Cancel 禁用且状态保持配置，证明常驻进度窗可在非执行状态显示。复审确认原约定是 start 处理函数内的局部 QProgressDialog，而不是 MonteCarloDialog 成员。改为执行作用域栈对象和局部信号连接，同步返回即析构；Start 按钮仅负责显式启动和重入保护。

### 最终界面简化约定

- 参数页只保留 Start Simulation，移除在 modal 进度期间不可使用、空闲时无对象的 Cancel；执行取消只由局部 QProgressDialog 提供。
- Export... 移至 Results 页目标 Combo 右侧，底部只保留 Close；页面 margin/spacing 为 6px。
- 三列均 Interactive 且最后一列吸收剩余空间。行内分布控件改为参数摘要文本和 `...` 按钮，独立对话框编辑参数/截断，接受才应用；该方案取代行尾弹簧，不再需要嵌套控件伸缩。
- m_busy 和对话框自有执行代数属于重复状态；modal 负责用户重入，Controller busy/generation 负责执行与 reset。Start 是按钮而非标志，按钮生命周期由 Qt 父对象管理，与指针是否成员无关。

### 最终实现验收

- 参数表改为摘要文本与 `...` 行级编辑对话框，取消保留原参数，截断与 Lookup 在同一编辑器；三列 Interactive 且最后一列吸收剩余空间。
- 页面 margin/spacing 为 6px，Start Simulation 位于参数页，参数页无 Cancel；Export... 位于 Results 页目标 Combo 右侧，底部仅 Close。
- 删除 m_busy、m_progress 和对话框自有结果代数。QProgressDialog 是 start 内局部栈对象，执行返回即析构；MainWindow 不再转发进度。modal 负责用户重入，Controller busy/generation 与 QPointer/可见性负责执行和生命周期。
- Monte Carlo 专项 11/11，Release 全量 51/51，Debug 全量 51/51；692 条翻译全部 finished。最终 N=50000 profile 总执行 inclusive 5202.49 ms、分布聚合 2427.80 ms，checksum 不变，与前两轮环境异常形成对照。
- 本轮复审修改尚未提交，等待用户审核。

### 进度显示补充

局部 QProgressDialog 内部的标准 QProgressBar 显式使用居中 `%p%` 并显示文字，Case 计数仍在标签中，不自绘。新增格式、居中和可见性断言后，Release/Debug 全量均为 51/51。

### 直方图类别对应修正

空白类别占位会让标签与 bin 失去一一对应，已撤除该方案。每个 bin 现在都有唯一的左边界短数值标签，+45° 斜排；完整边界和 Count 仍由悬停 tooltip 提供。柱体保持 `barWidth=1.0`，零计数 bin 不删除。

轴标签默认最多 3 位有效数字，仅相邻标签重复时增加精度，兼顾可读性与一一对应；单 bin 的 1.234567 显示为 1.23。最终 Release/Debug 全量均为 51/51。

### 参数持久化与标签最终验收

- Document 新增 MonteCarloSettings，保存样本数和 nameKey→DistributionSpec；Controller 提供 undo/redo，修订号不变。QDS version 2 增加可选 monte-carlo 节，Lookup 延迟到模型恢复后按 nameKey 绑定，未知参数/引用拒绝恢复。目标、种子和结果不保存。
- QDS 往返覆盖 Normal、截断、Lookup、move/clear 和非法引用；应用覆盖参数修改、Start、undo/redo、保存重开及结果不恢复。`profile-monte-carlo-settings 100 1000` 记录 XML 278483 bytes、写入 5.65232 ms、完整恢复 226.056 ms。
- 直方图标签最终改为每 bin 唯一的左边界短数值、最多 3 位有效数字和 +90° 竖排；实际渲染确认 20 个标签完整可见且对应正确，不再使用空白类别。临时截图已删除。
- 最终 Monte Carlo 专项与 Release/Debug 全量均通过（51/51），未自动提交。

### 默认样本数与坐标单位

默认样本数按用户复审改回 10000；已有 QDS 配置保持原值，N=50000 profile 仍作为大规模基线。Time bands 横轴使用仿真 timeUnit 并通过 UnitCatalog 本地化，纵轴使用目标单位；`Time: Month` 中文显示为“时间：月”。最终 Release/Debug 全量均为 51/51。

### 数值直方图与关闭确认

QBarCategoryAxis 的字符串排序/省略导致标签错位和空图，已彻底改为 QValueAxis + 每 bin QAreaSeries 数值矩形，不再使用类别轴。坐标小数位按 tick 间距自适应，极小宽度边界用 nextafter 保持矩形可绘制；WFINV production 有可见柱体和真实 X 范围。关闭已有结果时弹出确认，No 保留结果，Yes 清空并关闭。最终 Release/Debug 全量回归。

数值直方图与关闭确认的最终专项 14/14，Release/Debug 全量均为 51/51，697 条翻译全部 finished。当前修改未提交。

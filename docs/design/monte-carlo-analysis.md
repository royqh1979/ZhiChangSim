# Monte Carlo 分布计算设计

状态：数值参数独立分布的主流程已定稿并实施。数值分布类型与 InlineTable/ModelLookup 表格来源正交，以及 Lookup Model Parameter Fixed/Weighted Choices 分类抽样均已实施并完成 Core、真实编辑器、QDS/CSV 和 Profile 验证，Release、Debug 全量 CTest 均为 60/60。本功能属于 [参数扫描、分布计算与优化设计](parameter-experiments.md) 的分布计算族，复用 [参数实验执行器](parameter-experiment-executor.md)，不复用逐 Case 扫描摘要视图。Lookup 分类选择及每分析外部数据共享见已评审的 [Lookup 参数设计](lookup-parameters.md) 和 [分析数据生命周期设计](analysis-data-lifecycle.md)，不改变当前数值参数实现。

## 1. 定位与范围

在用户假定输入参数服从指定分布的前提下，通过 Monte Carlo 样本估计目标变量的输出分布，回答“结果有多不确定、各种结果可能性多大”，不寻找最优参数。

首版包括：每个常量独立的 Fixed 或随机分布、总样本数、自动种子、可取消的同步执行与进度、最终值统计、直方图、标准箱线图，以及随时间变化的均值和分位数带。默认总样本数 **N=10000**，实际 Run 数为 **N**。本版不执行基准 Run：单点对照没有统计意义，模型含随机函数时单次基准实现更不能代表正常状态。确定性参数扫描仍保留其基准语义。

N 是整个实验共享的样本行数，不是每个参数各自的采样次数。每一行同时包含所有选中数值参数的一次取值和分类 Lookup 的一次选择；未选中的 Literal 与 Fixed Lookup 保持各自配置的当前值。矩阵和 Case 仍由现有 Core 生成，不在 UI 另写抽样算法。

非目标：零参数 LHS 及其逐 Case 种子调整、参数相关性、联合概率、Sobol 指数、自动优化、网格 UI、目标/结果/种子持久化、自动提升为命名 Run、Python 内嵌、出版级统计图。实验 Case 不进入 RunCatalog，不改变 lastRun 或现有 Chart 显隐。零参数和内部随机流规则见 [随机分析输入与零参数 Monte Carlo 设计](random-analysis-inputs.md)。

## 2. 配置与执行流程

Simulation → **Monte Carlo...** 打开独立模态对话框；对话框显示期间不能操作其它应用窗口。默认尺寸为 760×520，只包含 **Parameters** 和 **Results** 两个主 Tab：

- Parameters 页包含 Sample count、按数值参数与 Lookup 参数分区的全参数表，以及右下方的 **Start Simulation（开始模拟）**，不放无效的 Cancel。参数表三列均使用 Interactive 允许手动调宽，并启用 stretchLastSection 让 Distribution parameters 默认吸收剩余空间。
- Start Simulation 不是默认按钮，对话框内按钮均禁用 autoDefault；在分布 Combo 中按 Enter 只确认当前选择，不得启动实验或关闭对话框。只有显式点击 Start Simulation 才执行。Start 按钮在构造时创建，不保存执行状态或冗余标志。
- 两个主页面根布局的 contentsMargins 和 spacing 均为 6px。Results 页的目标 Combo 占用剩余宽度，Export... 紧跟其右；底部按钮区只保留 Close。
- 数值参数区直接列出全部 Scalar Literal，每行同时显示分布类型和全部字段，不需要先选中变量。默认全部为 Fixed 当前值；每行可独立改为 Uniform、Normal、Lognormal、Exponential、Gamma、Weibull、Beta、Triangular、Pareto、Bounded power law、Binomial、Negative binomial、Poisson、Frequency Table、ECDF 或 Piecewise PDF。**Lookup 不是分布类型**，而是后三种表格型分布可选的表格来源。参数字段按行内类型变化，不使用含义模糊的 A/B/C 列。
- Distribution parameters 单元格显示当前参数的文本摘要和一个小型 `...` 编辑按钮，不在表格内嵌整排 SpinBox。点击打开该行的参数对话框，接受才应用、取消保留原值；摘要过长时省略并以 tooltip 显示完整文本。可选截断与分布参数在同一对话框设置，只在需要时显示；Normal 等无界分布可设置上下界，Pareto 可设置上限，Fixed/Uniform/Bounded power law 等不需要额外截断的类型不显示冗余字段。
- Frequency Table、ECDF 和 Piecewise PDF 的参数对话框都包含 **Table source**。`Inline table` 在分布配置中保存表格草稿；`Model Lookup` 显示含 LookupDefinition 的模型元素（包括独立 Lookup 和变量/Flow 内联 Lookup）的可筛选 ComboBox，并只保存 nameKey 引用。切换来源不改变分布类型，也不创建隐藏 Lookup 或把引用复制成第二份模型表。配置编辑器的引用预览使用当前 Document choice，并在 Weighted Choices 情况下明确运行时可能逐 Case 变化；实际执行中的表格引用与抽样使用当前 Case 已选择的表。
- Lookup 参数区列出全部 Lookup Model Parameters，每行提供 **Fixed** 或 **Weighted Choices**。Fixed 使用备选表 ComboBox，默认固定当前 choiceKey；Weighted Choices 打开分类权重编辑器，逐行列出 Alternative、Weight 和归一化 Probability。权重为非负有限数且总和大于零，显示名重复时沿用 choiceKey 消歧，不能把备选表位置或显示名当作身份。
- 抽样复用现有 random_functions 与 std 分布协议，不在 UI 另写算法。Pareto Type I 使用 `Xm / U^(1/alpha)`；有界幂律使用区间逆 CDF，alpha=1 时退化为对数均匀分布。Frequency Table、ECDF 和 Piecewise PDF 共用表格来源解析，但分别按离散权重、累计概率和分段密度解释同一张表，不能共用一个含义模糊的 `Lookup` 分布实现。
- Results 页顶部使用单一目标 Combo，列出全部无维度 Stock/Variable/Flow，不再使用目标勾选页。默认选择当前 Workbench；没有时选择首个 Stock，否则首个合法变量。执行和导出覆盖全部合法目标，Combo 只控制当前显示目标，切换不重跑。
- `Sample count` 默认 10000，必须为正整数。当前 UI 不设置种子，每次 Start 都从操作系统随机源生成新的批次种子和逐 Case 种子，Case 种子互不由批次值派生；Core 的可选 `ExperimentSpec::runSeed` 只供显式复现调用，此时使用独立的固定 MT19937 Case 种子序列，完全不读取 NOISE SEED。实际批次/Case 种子仅保留在底层结果、测试和 CSV 中，主界面不显示固定种子入口；详细协议见随机分析输入设计。
- Start 前只校验并产生 ExperimentSpec，不触发 Run。参数重复定义、空目标、非法分布参数、未知表格引用、非法分类权重或样本数给出明确提示，不写 Document、不产生 undo。

执行流程：

```text
ExperimentSpec
  → prepareSimulationPlan（复用现有缓存）
  → N 个 Monte Carlo Case
  → 聚合 DistributionResult
  → 一次性发布不可变结果
```

使用 UI 线程同步循环和现有 Plan/generation/原子取消，不创建 Worker/QThread。每个 Run 后调用一次 `QCoreApplication::processEvents()` 更新局部 QProgressDialog 并处理取消。开始新实验前不得与普通 Run、Sensitivity 或其它实验并发；Live 按既有抢占规则处理。modal 进度窗阻止用户再次操作 Start，不另设对话框 m_busy 或按钮启停状态；Controller 的 busy/generation 是执行冲突的唯一权威，QPointer 与当前可见性防止关闭/销毁后发布结果。取消或 reset 时不发布部分矩阵或部分分布。单个 Case 失败保留诊断并继续其它 Case；聚合只使用 Completed Case，并在界面明确成功/失败数量和总体失败状态，不把失败当零值。

## 3. 参数分布描述与抽样

### 3.1 分布类型与表格来源正交

`DistributionKind` 只描述数学分布，不再包含 `Lookup`。在现有 Fixed、参数化连续/离散类型之外增加 Frequency Table、ECDF 和 Piecewise PDF；只有这三种类型持有表格参数。

逻辑表示为：

```text
DistributionSpec
├─ kind
├─ parameters                 普通数值参数及 stretch/shift
├─ table                      仅表格型分布使用
│  ├─ InlineTable {x, y}
│  └─ ModelLookup {lookupNameKey}
└─ truncateMinimum / truncateMaximum

LookupChoiceDistributionSpec
├─ Fixed {choiceKey}
└─ WeightedChoices {{choiceKey, weight}...}
```

- InlineTable 属于数值参数的 DistributionSpec；ModelLookup 只保存含 LookupDefinition 的模型元素 nameKey 引用，保留既有独立/内联 Lookup 引用能力。两者在抽样前形成相同的只读 X/Y 表格视图，但后续解释完全由 DistributionKind 决定。
- LookupChoiceDistributionSpec 是分类输入的独立类型，不能编码为数值 DistributionSpec、数组下标或浮点 choice。MonteCarloSettings 分别保存数值参数和 Lookup 参数配置。
- 现有 `DistributionKind::Lookup` 不保留为平行类型。当前 QDS 中的 Lookup 分布在读取边界迁移为 `Piecewise PDF + ModelLookup`；现有 nameKey 引用、stretch/shift 和截断保持不变，写回只使用新表示。
- 不通过把 ModelLookup 复制成 InlineTable 来规避引用生命周期。普通模型编辑仍以 Document 为表定义权威，实验配置只保存引用或自己的 InlineTable。

### 3.2 三种表格型分布的解释

| 类型 | X | Y | 抽样规则 |
| --- | --- | --- | --- |
| Frequency Table | 离散结果值 | 非负频数/权重 | 权重归一化后抽取一个确切 X 值 |
| ECDF | 严格递增观测支撑值 | 严格递增累计概率，末值为 1 | 取首个满足 `U <= F(x)` 的 X，不在观测值之间插值 |
| Piecewise PDF | 严格递增横坐标 | 非负密度 | 按现有 Lookup 分段面积和密度线性变化规则反演 |

- InlineTable 在提交时规范化：数值必须有限，X 严格递增；Frequency Table 的重复值先合并权重，零总权重拒绝。ECDF 必须位于 `(0,1]` 且严格递增到 1，重复观测通过累计质量合并，不伪造中间插值点。
- ModelLookup 继续满足 LookupDefinition 自身约束；引用后还必须通过所用分布的表格解释校验。表格来源只读取 X/Y，LookupKind 仍服务于模型查表，不暗中决定 MC 分布语义。同一张 Lookup 可以合法作为 Piecewise PDF，但不一定是合法 ECDF。
- 三种类型都在取得标准样本后应用各自 stretch/shift 和可选截断；达到拒绝上限、非有限样本或非法参数继续产生明确诊断，不把 NA 纳入统计。
- ECDF 原始观测导入只是生成上述累计表的 UI 转换，不形成第二种运行期 ECDF 表示。首版不提供区间频数表的隐式中点/区间内均匀假设，也不提供插值经验分位数分布。

### 3.3 Lookup 分类选择与逐 Case 顺序

每个 Lookup Model Parameter 默认 Fixed 当前 choiceKey；Weighted Choices 为两个或更多备选表保存非负权重，总权重必须大于零，抽样前归一化。没有声明 Model Parameter 的 Lookup 不能被单独抽样，引用时使用其当前默认表。

每个 Case 使用固定、可复现的顺序：

1. 按稳定的模型参数顺序为全部 Weighted Choices Lookup 抽取 choiceKey；Fixed Lookup 直接解析固定选择。
2. 建立该 Case 完整的 SimulationLookupValues，并用同一选择生成派生 Data。
3. 解析数值参数的 ModelLookup 表格来源。若该 Lookup 是分类实验参数，引用与模型普通公式、派生 Data 共享本 Case 已选表；多个数值参数引用同一 Lookup 时也不会分别抽表。
4. 按既有数值参数顺序抽样并执行 Case。

设计矩阵同时包含数值样本和分类选择：Lookup 分类抽样与数值参数抽样共用同一 designSeed，按上述固定顺序生成；二者与逐 Case Run 随机种子分离，不为分类选择另建隐含随机流。相同设计、配置和种子必须复现选择序列、数值矩阵和结果。

ExperimentSpec 与 ExperimentMatrix 在逻辑上分别增加 Lookup 分类参数定义和逐 Case choice 记录。每个 CaseInput 同时持有 literalValues 与有序 lookupChoices，不能只把数值矩阵留给执行器后再从当前 Document 猜表。执行时由 CaseInput 建立 LookupValues，ExperimentCase、Case Run 和 Cases CSV 使用同一份选择身份记录，不增加另一套分类结果权威。

Start 前必须校验全部可达表格：Fixed 选择以及 Weighted Choices 中所有正权重备选表，都要按每个引用它的数值分布类型分别验证。非法引用应指出数值参数、Lookup 和备选表，不允许等到随机抽中后才让部分 Case 失败。零权重项不参与抽样，也不要求作为该次实验的可达表格通过解释校验，但仍须是合法 LookupDefinition。

该组合表达的是“先选表、再按表抽数值”的层次依赖，不自动扩大为通用联合概率、Copula 或任意参数相关矩阵。

### 3.4 既有数值分布

`ExperimentParameter::source` 在原有 Range/List 之外使用不可变 DistributionSpec；确定性扫描语义不变，采样模式只使用该描述。Fixed 保持当前值或用户编辑值。

- Uniform：min/max；Normal：mean/stddev；Lognormal：输出 mean/stddev；Exponential：stretch/shift；Gamma：order/stretch/shift；Weibull：shape/stretch/shift；Beta：alpha/beta/stretch/shift；Triangular：left/mode/right。
- Pareto：scale(Xm)/shape(alpha)，`Xm>0, alpha>0`；Bounded power law：min/max/alpha，边界为正且 min<max。
- Binomial：probability/trials/stretch/shift；Negative binomial：probability/required successes/stretch；Poisson：mean/stretch/shift。
- 连续分布的标准样本通过现有 random_functions 协议和公共截断模板处理；离散函数只承诺变换前整数性。Pareto 使用 `Xm/U^(1/alpha)`；有界幂律在 alpha≠1 时使用区间幂律逆 CDF，alpha=1 使用 `xmin*(xmax/xmin)^U`。
- 非法参数、非有限样本和达到拒绝次数上限必须产生明确诊断，不得把 NA 当作正常样本参与统计。UI 只负责生成描述，不复制抽样、分布转换或拒绝逻辑。

## 4. 进度与生命周期

进度以 Run 为确定总量：N 个 Case。同步执行循环报告已完成 Run 和总 Run 数。QProgressDialog 必须是 start 处理函数内的局部栈对象，以当前对话框为 parent，在执行前创建并显示，由局部连接更新 determinate 进度和 Case 计数；标准 QProgressBar 在进度条中央显示 `%p%`，Case 计数显示在上方标签，不自绘百分比；runExperimentSync 返回、取消或失败离开作用域时直接析构，不作为 MonteCarloDialog 长命成员，不在对话框构造时提前创建。进度对话框不需要额外确认继续。Start 按钮只用于显式启动，不承担进度窗生命周期。

- 样本阶段每完成一个 Run 增加一次，首个样本完成时为 1/N；聚合期间保持 N/N，发布时完成并关闭进度对话框。
- 每次完成一个 Run 更新一次 QProgressDialog，循环同时检查协作取消；最后完成通知必须发送。
- 进度通知只更新显示，不发布部分结果。Cancel 关闭进度对话框、清空结果区并显示 Cancelled 状态，Completed/Failed 才替换为结果或诊断。
- Document reset、关闭对话框、Controller/Document 不同销毁顺序沿用 Controller generation 和 QPointer；过期进度和结果不得修改新一代会话或已关闭对话框。Start 使用构造期局部控件，不作为成员保存，也不复制 Controller 的执行状态。

## 5. 独立分布投影

新增 Core 分布分析类型，不把 TargetSummary 改造成概率类型：

```text
DistributionStatistics
├─ count
├─ mean
├─ sampleStandardDeviation（N-1；N=1 时为 0）
├─ standardError
├─ minimum / maximum
└─ p05 / p25 / p50 / p75 / p95

DistributionTimePoint
├─ time
├─ count / mean
└─ p05 / p25 / p50 / p75 / p95

TargetDistribution
├─ nameKey / displayName / unit
├─ finalStatistics
└─ timePoints
```

- 只聚合 Completed Case 的标量序列；空集合给出无数据状态，不伪造零均值或零方差。
- 分位数按排序样本线性插值，端点和 N=1 明确定义；样本标准差使用 N-1，N=1 时为 0。
- 最终值取各 Run 的最后一个有效样本。最终值或时间为 NA/非有限时，该目标统计明确失败并给诊断，不静默跳过样本。
- 时间点取所有成功 Run 的时间并集；只有该时刻存在有效值时才计入。每个时间点保存 count，不能把提前终止的 Case 当成持续样本。分位数带只表示样本分位数，不是模型置信区间或预测区间。
- 结果投影按目标 lazy 计算并缓存：结果发布时仅分析 Combo 当前目标，切换目标时首次分析一次，重复切换直接读缓存；失败目标及其诊断同样缓存。单目标内部仍计算完整时间带，不改变精确统计口径。
- Export 使用同一缓存补齐全部执行目标后再写 CSV；新实验、reset 和关闭对话框清空缓存。首次显示不得预先计算所有目标。

## 6. 结果界面

Parameters 主 Tab 为参数/样本配置和 Start Simulation，Results 主 Tab 为目标 Combo、Export... 和结果区，执行期间显示一次性局部进度对话框：

- 目标切换不改实验、不重新执行；结果发布时保留当前 Combo 选择，不把目标 Combo 当作结果数据清空。
- 正常完成或部分 Case 失败后自动切换到 Results 主 Tab；取消、reset、编译失败或无结果时留在 Parameters，不自动切换。
- **Summary**：当前目标的 count、mean、sample stddev、standard error、min、P05、P25、P50、P75、P95、max；状态区显示成功/失败 Case 数，不显示设计种子或 Run 批次种子。
- **Histogram**：当前目标最终值直方图。使用确定性的 bin 数（默认 20，可按样本量限制），柱体 `barWidth=1.0` 相邻无间隙；展示计数，所有样本同值时使用单 bin，不制造零宽区间。X 轴使用 QValueAxis 的真实数值范围，不使用会按字符串排序和省略文字的 QBarCategoryAxis。全部 bin 共用单个阶梯状 QAreaSeries，不为每个 bin 建立独立 Series，避免 Qt Charts 为共享轴生成重复/省略装饰文本；悬停时按实际 x 坐标反查 bin，tooltip 显示该 bin 的完整边界和计数。
- **Box plot**：使用与直方图相同的样本，箱体为 P25–P75、箱内中线为 P50，whiskers 为 P05–P95；Y 轴按 P05–P95 加少量边距，避免极端 Min/Max 把箱体压成不可见细线，Min/Max 仍在 Summary/CSV 保留。不是示意外框或第二套统计口径。
- **Time bands**：当前目标的均值、P50 和 P05–P95 分位数带，X 为时间；横轴标题使用仿真 timeUnit（如 `Time: Month`，中文为“时间：月”），纵轴显示目标单位。只有有效样本的时间点参与，支持查看实际 count 和诊断。外层 P05–P95、内层 P25–P75、中间 P50 实线和 Mean 虚线，不把分位数带称为置信区间，也不默认使用极值包络。

结果只读，不自动创建画布 Chart、命名 Run 或修改 Document。`reject()` 在确认关闭后先调用 `clearResult()`，再在隐藏对话框前将主 Tab 重设为 Parameters，因此下次打开不继承上次 Results；开始实验与结果发布路径不额外重设页面，同一次运行正常完成后仍自动切换到 Results。取消关闭不会清空结果或隐藏对话框，也不切换页面。为保持通用执行器及不可变结果语义，对话框打开期间保留完整 Case/Run 和分布样本，不为此引入流式投影或另一套结果表示；关闭对话框时释放实验 Case、完整 Run 与分布结果并清空结果显示，轻量参数配置保留，reset 时同样清空。已有结果时关闭前必须确认结果将被清除，取消关闭则保留结果与对话框；无结果时直接关闭。

### 6.1 参数配置持久化

- Document 持有独立 MonteCarloSettings：sampleCount、数值 nameKey→DistributionSpec，以及 Lookup nameKey→LookupChoiceDistributionSpec。保存样本数、数值分布类型/参数/表格来源/截断，以及 Lookup Fixed choiceKey 或 Weighted Choices 权重；不保存目标 Combo、种子、结果或缓存。
- 参数编辑与样本数修改通过 DocumentController 形成 undo 命令；该配置不是模型结构，不增加 simulation/compilation revision，不使旧 Plan/Run 失效。
- QDS version 2 在 simulation 后始终写入 `<monte-carlo>` 节，包括默认样本数、空数值参数列表和空 Lookup 参数列表。读取旧文件缺省时使用 Fixed 当前值与 N=10000；旧数值 Lookup 分布按 3.1 节迁移为 Piecewise PDF + ModelLookup，写回不再产生旧类型。
- InlineTable 完整保存 X/Y；ModelLookup 只保存模型内 nameKey 引用，读取后按当前模型绑定表定义，不复制第二份 Lookup。模型元素改名必须在同一次 Document 编辑及 undo/redo 中同步这些 nameKey 引用；删除元素后保留的失效引用在恢复或 Start 时明确拒绝。Lookup 分类配置保存稳定 choiceKey 和权重，不能以显示名或列表位置恢复。
- 非法分布/表格、未知数值参数、未知 Lookup、未知 choiceKey、重复分类配置或非法权重使配置恢复失败并给出明确诊断。新数值/Lookup 参数使用各自 Fixed 默认值，已删除参数的配置拒绝恢复。
- 配置保存到 QDS 需要用户正常保存文档；对话框关闭仍只释放结果，XML/CSV 导出不包含实验结果。

### 6.2 CSV 导出

有至少一个已执行 Case 时启用 **Export...**。用户选择一个基准 CSV 文件名，I/O 层在同一目录生成 `<base>-cases.csv`、`<base>-summary.csv`、`<base>-time-bands.csv`；默认基准名为 `monte-carlo.csv`。UI 只负责文件选择、调用和诊断，不在对话框拼接 CSV。

- 执行时冻结 ExperimentSpec，并与结果共同保留；结果聚合和导出使用该快照，用户事后修改但未重新运行的配置不影响当前结果。
- Cases 为宽表：`case_index,status,case_run_seed,parameter:<nameKey>...,lookup:<nameKey>...,lookup-name:<nameKey>...,target:<nameKey>...`，每行一个 Case，包含实际 Case 种子、全部数值实验参数、Lookup choiceKey/displayName 和目标最终值。Lookup 使用独立列名，不能把分类 key 填入数值 parameter 列。失败 Case 的状态为 `failed`，不可用的目标值留空，不写伪零值；已成功取得的选择和数值输入仍按实际记录导出。
- Summary 每个目标一行，包含 nameKey、显示名、单位、count、mean、sample stddev、standard error、min、P05/P25/P50/P75/P95 和 max。
- Time bands 为长表：`target,time,count,mean,p05,p25,p50,p75,p95`，仅包含有效分布结果。
- CSV 使用 UTF-8、CRLF、标准逗号/双引号/换行转义和 17 位有效数字。每个文件分别用 QSaveFile 原子替换；多文件之间不承诺事务，失败时报告具体文件，已成功文件保留。
- 首版不导出每个 Case 的完整时间序列。导出不会复制到 RunCatalog，不改变 Document；关闭对话框后结果释放，不能再导出。

## 7. 测试

- Core：固定种子矩阵、统计均值/方差/极值/分位数、N=1、同值、插值端点、时间并集、提前终止、NA/非有限、空集合。
- 表格分布：三种 DistributionKind × InlineTable/ModelLookup 的正常路径和独立黄金样本；Frequency 重复值/零权重/总权重零，ECDF 端点/重复观测/累计概率非法/不插值，Piecewise PDF 负密度/零面积/分段反演，以及 stretch/shift/truncate 和拒绝上限。
- Lookup 分类：Fixed、Weighted Choices 归一化、Fixed 单备选表、Weighted 单备选表拒绝、重名 choiceKey 消歧、未知 key、零权重不可达项、正权重非法可达表和全部表格引用预检。固定种子覆盖选择顺序、数值抽样顺序和 Case Run 种子隔离。
- 逐 Case 一致性：模型普通公式、派生 Data 和多个数值分布引用共享同一 Lookup choice；不同 Case 可以使用不同表，不能复用基准或其它 Case 的 LookupValues/派生 Data。
- Controller/UI：默认 N=10000、双主 Tab、数值/Lookup 参数区、目标 Combo、Interactive 列宽与 stretchLastSection、表格来源切换、Fixed Combo 和真实 Weighted Choices 编辑、参数对话框接受/取消、配置 undo/redo、非法配置、无基准 Run、单 Case 失败、进度总量、取消、reset 和销毁顺序；使用 WFINV 验证鼠标或 Enter 均不触发非预期 Start。
- 结果：Summary 数值、直方图单/多 bin、分位数带、目标切换不重跑、失败诊断、没有部分分布、没有基准 Run，不为 Lookup choice 生成数值统计。
- I/O：旧 Lookup 分布到 Piecewise PDF + ModelLookup 的迁移、InlineTable/引用/分类权重 QDS 往返、未知引用/choiceKey；三类 CSV 的表头、行数、数值、Lookup key/displayName、失败 Case 空值、Unicode/逗号/双引号/换行转义、覆盖写入和打开失败；UI 在无结果时禁用导出，有结果时启用，关闭后再次禁用。
- 隔离：普通 Run/RunCatalog/Live/Document 修订不被实验改变，实验不改变 lastRun 或现有图例。

## 8. Profile

扩展 `profile-experiment` 的 Monte Carlo 场景，使用固定小模型和固定种子：

- 分开记录矩阵、Lookup 分类选择、表格来源解析、N 个 Case、聚合统计和 UI 通知次数；总量为 N，不执行基准 Run。
- 保留 N=10000 默认场景与 N=50000 大规模场景，记录总耗时、归一化耗时、分配、进度通知数和 checksum；另以固定权重覆盖 Fixed/Weighted Choices、InlineTable/ModelLookup 和多个数值参数共享一张表。
- 记录每分析外部文件读取数、Plan 编译数、每 Case DataInitializer 次数、LookupValues 建立数、各表 CDF 构造次数和实际分类选择计数，核对普通公式与数值分布没有重复解析或分别抽表。
- 审查 Run/时间序列复制、重复排序、无效进度通知和重复分布/CDF 重建；没有热点证据时不增加跨 Case 表缓存、共享派生 Data 或并发 Runner。
- profile 前台运行 Release，完成后执行 Release 后 Debug 全量回归。

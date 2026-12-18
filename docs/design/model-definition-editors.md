# Model 定义入口与独立编辑器

状态：编辑器现状已实现；Model 面板与 View 集成交互改造已实现并完成测试与 profile，等待用户审核。跨 View 的 Add to View 规则见 [多 View 核心与管理详细设计](views.md)。

## 1. 面板分类与入口

Model 面板主布局使用 5px contents margins，顶部名称搜索与模型列表之间的间距也为 5px，与 LayerPanel 保持一致；不依赖平台样式提供的默认外边距或控件间距。分类、选择和编辑语义不受紧凑布局影响。

### 1.1 类别与搜索

Model 面板按 Stocks、Flows、Variables、Lookups、Data、Macros、Assertions 固定顺序列出共享模拟与分析定义。Lookup、Macro、Assertion 等即使未被公式引用也必须列出，不执行使用情况过滤。Cloud 由 Flow 工具及本文明确定义的 Flow 恢复规则维护；Connector 不进入面板，避免大量派生 `Source → Target` 条目淹没数值定义。Comment、Loop、Chart、画布 Slider 面板是 View 内容，也不进入面板。

- 只显示实际含有定义的类别。删除类别最后一个定义后立即隐藏，undo 恢复第一个定义时重新出现；首次空文档不显示空分类。
- 组内按 displayName 本地化排序，使用 nameKey、EntityId、Macro 签名或 Assertion nameKey 保证稳定次序。Assertion 保持 Document 顺序作为同名列的稳定次序，不创建 View 项。
- 名称搜索只过滤实际定义，不匹配 Comment 正文或未收录类型。搜索时只显示含匹配项的类别及匹配定义；无匹配则全部隐藏。清空搜索恢复全部非空类别，不恢复原本为空的类别。
- 类别标题计数始终是定义总数，不随搜索匹配数变化。树中不显示 New XXX 伪元素，不为入口分配 EntityId。当前条目因删除或搜索隐藏后清除失效当前项，后续菜单、双击和拖放不得继续使用旧 EntityId。
- `EntityId` 只在同一 Document 生命周期内稳定。收到 `documentReset` 时，Model 面板必须清空旧树节点及 EntityId/Macro/Assertion 索引，再按新 Document 重建；不能用新 Document 的 `find(id)` 判断旧缓存是否仍有效，因为新文档可能复用相同数字。分类计数和子项必须始终来自同一当前 Document，连续打开两个 QDS 不得残留前一文档的名称或可选择条目。
- 普通改名、删除、undo/redo 和复制/粘贴不重建整个面板，但每次都须按 ChangeNotification 保持 Model 面板与 Scene 一致：改名更新显示文本和排序，删除同时移除面板条目和图元，undo/redo 恢复或再次移除同一 ID，粘贴添加新 ID 且其历史操作不留下失效条目。验收须连续组合这些操作，不只检查 Controller 数据或单个菜单入口。

### 1.2 统一 New 子菜单

面板空白和类别右键提供同一个 **New** 子菜单，只包含 Stock、Variable、Lookup、Data、Macro、Assertion，不再有 Macro/Assertions 分类专属 New 项。实际定义条目右键只提供该条目的 Show/Edit/Delete 等操作，不重复加入 New。

- Stock、Variable：在当前 View 中心创建定义和投影，随后打开统一公式编辑器。
- Lookup、Data：沿用现有创建流程，在当前 View 创建并打开对应编辑器。
- Macro、Assertion：只创建 Document 定义，不创建任何 View 投影。
- Flow、Connector 不出现在 New 中，只能使用工具栏/画布端点连接工具。Flow 空白端的 Cloud 自动创建属于该绘图工具语义，不属于面板添加操作。
- 全局 Lock 禁止全部 New。需要 View 投影的创建在活动层隐藏或锁定时禁止。编辑器 Cancel 撤销整个创建，不留下空定义；OK 的创建与首次编辑为一个 undo 组，失败不留下部分定义或投影。

### 1.3 定位、编辑与删除

- 已投影 Stock/Variable/Flow/Lookup/Data 双击选择并居中画布元素。已投影但在隐藏层时不取消隐藏；状态栏说明所在层，不执行伪定位。
- 未投影 Stock/Variable/Lookup/Data 双击按 1.4 的 RequiredOnly 规则执行 Add to Current View；未投影 Flow 双击按 1.5 执行 Show in Current View。Macro、Assertion 双击只打开各自编辑器，不执行 Add to Current View。
- 任何实际定义都通过相同的 Edit... 菜单打开对应编辑器。Macro 按完整签名删除，Assertion 按 nameKey 删除。
- Delete from Model 经确认后通过 DocumentController 的既有全局级联删除与 ChangeSet 提交；Remove from Current View 只移除投影及既有存在级联。局部 Layer Locked 不阻断 Model 面板的全局语义编辑和全局删除，全局 Lock 仍禁止编辑。
- 所有编辑器使用模态 QDialog，不新增 Dock，不建立第二套可写模型或长命编辑副本。OK 通过 DocumentController 写回，Cancel 不修改 Document。

### 1.4 节点拖放与 Add to Current View

只有 Stock、Variable、Lookup、Data 条目允许拖放。拖动携带 EntityId 的自定义 MIME 引用，不复制定义、不改名、不生成新模型元素；Flow、Macro、Assertion、分类节点不可拖动，不支持多选拖动、拖到 View 标签或跨 View 拖动。

拖放与双击 Add to Current View 统一采用 **RequiredOnly**：只添加请求的单个节点，不自动加入任何 Flow、Connector、Stock 或 Cloud，不递归展开依赖。Use Existing 占位关联也只建立既有定义投影，不自动补 Connector；显式绘制 Connector 的既有共享定义复用规则不变。

| 场景 | 规则 |
| --- | --- |
| 当前 View 未投影，活动层可见且未锁定 | 在落点/确定性的视口中心位置添加到活动层，一次 undo。 |
| 当前 View 已投影且可见 | 拖放完全无效果，不移动、不选中、不产生修订或 undo；双击按 1.3 定位选择。 |
| 当前 View 已投影但在隐藏层 | 拖放仍不添加，不取消隐藏；双击按 1.3 提示所在层。 |
| 当前 View 已投影且所在层锁定 | 拖放仍不添加；该操作不是编辑既有投影。 |
| 活动层隐藏或锁定 | 新投影拒绝，不自动切换、显示或解锁层，并给出原因。 |
| 活动层可见、未锁定但不可选 | 允许创建，不强制自动选中新元素。 |
| 全局 Lock | 新投影拒绝；已有投影的定位仍允许。 |
| 拖到画布外、其它面板或 View 标签 | 取消，不切换 View。 |
| 外部/伪造 MIME、多个 ID、非允许类型或失效 ID | 拒绝落下，不根据载荷创建其它类型。 |
| 拖动期间切换活动 View、活动 Layer、Document reset 或开始 Live/Interactive | 取消本次拖动，不落到新 View/Layer/Document。 |
| 拖动期间源定义被删除、原投影状态变化或全局 Lock 开启 | 落下时重新查验，失效则无效果。 |
| Esc | 取消拖动，无模型修改。 |

### 1.5 Flow Show in Current View

Flow 不支持节点式拖放。未投影 Flow 的右键 Show in Current View 只添加 Flow 及缺失的 Cloud 端点，不自动加入 Stock、Connector 或其它依赖。已投影 Flow 的 Show 禁用；可见时双击定位，隐藏时不通过 Show 取消隐藏。

Stock 端点必须已经在当前 View 投影且可见；可见但所在层锁定时允许只读使用，不移动或修改。Stock 未投影或位于隐藏层时整体拒绝，不留下任何 Cloud/Flow 部分结果。Cloud 端点只要已经投影即满足条件，无论所在层是否可见或锁定；保持其位置、层和显隐状态。Cloud 未投影时自动为同一个 Cloud 定义创建投影，无需提示。

| Flow 类型与端点状态 | 规则 |
| --- | --- |
| Stock/Cloud 均已满足上述条件 | 只添加 Flow。 |
| Stock 可见，Cloud 缺失 | 自动添加 Cloud，再添加 Flow。 |
| 两端均为 Cloud，任一或均缺失 | 自动添加缺失 Cloud，再添加 Flow。 |
| Stock 未投影或隐藏，Cloud 同时缺失 | 整体拒绝，不先留下 Cloud。 |
| Cloud 已投影但隐藏或锁定 | 直接使用，不提示、不取消隐藏、不修改层。 |
| 活动层隐藏或锁定且需要新增 Cloud/Flow | 整体拒绝。 |
| 全局 Lock | 禁止新的 Show；已有投影定位仍允许。 |

新增 Cloud/Flow 使用当前可见且未锁定的活动层。已有 Stock 作为锚点，将缺失 Cloud 放在 Flow 外侧；两个 Cloud 均缺失时以当前视口中心进行左右非重叠布局。候选位置按固定网格顺序从首选外侧位置向左右及下方递增搜索，避免与已有投影重叠，不移动已有元素。所有位置按当前网格吸附，Route 自动计算，完成后选择 Flow 并确保可见。整组一次原子提交、一个 undo 组；失败全部回滚。以后单独 Remove from View Flow 不连带删除端点。

### 1.6 共享 View/Layer 边界与验收

- 新投影只进入当前活动 View，不改变其它 View，不经过剪贴板，不推进 simulation/compilation revision。View 私有对象不在 Model 面板拖放范围内。
- Move to Layer 继续只移动实际选中的投影，不联动端点或 Connector；目标隐藏层允许显式移入，源/目标 Locked 按既有规则拒绝。
- Copy to Layer 继续只服务 Chart/画布 Slider 面板的私有克隆，目标层必须可见且未锁定。
- Remove from Current View 的存在级联、Locked Layer 拒绝和最后 Connector 投影清理保持既有规则；添加操作不反向推导出删除规则。
- Duplicate View 只复制实际存在的投影，不补被刻意省略的 Connector。
- Add to View（原 Copy to View）的多选、Cloud 例外和提示规则以 [views.md](views.md) 为唯一权威，本文不另建平行实现。

测试必须按 1.2–1.5 的每个操作逐项覆盖全部目标状态，而非只测一个成功路径：类别空/非空与搜索、六类 New 的 OK/Cancel/Lock/undo、四类节点的已存在/隐藏/锁定/目标层/取消场景、Flow 的 Stock×Cloud 端点矩阵、全局/Layer Lock、失败原子性、无自动 Connector、QDS 往返和 undo/redo。类别菜单还断言 New 子菜单恰好六种类型且无 Flow/Connector，搜索/删除后的失效当前项不能继续操作。六类 New 分别组合全局 Lock、活动层可见/隐藏/Locked、编辑器 OK/Cancel；四类节点分别组合目标投影可见/隐藏/Locked/缺失、活动层三种状态和全局 Lock，并保留 Esc、画布外、伪造 MIME、源删除、View/Layer 切换及 Document reset 的独立取消场景。Flow Show 按 views.md 的四种拓扑和端点状态执行完整笛卡尔矩阵，再组合全局 Lock 与活动层三种状态；拥挤画布验证 Cloud 候选布局不重叠且不移动旧元素。数据驱动 Controller/Plan 测试覆盖全矩阵，真实 GUI 对每个 New、双击、拖放、Show 入口验证可观察行为。

另对 Move to Layer、Copy to Layer、Remove from Current View、Duplicate View、Use Existing 和显式 Connector 绘制执行对照回归：Move 仍可显式移入隐藏层且不联动端点，Remove 的存在级联不变，Duplicate 不补 Connector，Use Existing 不补 Connector，显式绘制仍复用共享定义与极性规则。

profile 输出请求数、实际新增投影数、Connector 新增数（除显式选中 Connector 的 Add to View 外必须为 0）、通知数、undo 组数和 checksum，防止隐式扩张回归。Add to View 的全选择/提示矩阵及 ProjectionAdditionPlan 统一预检边界见 [views.md](views.md)，不在本文另建一套测试语义。

### 1.7 统一定义编辑器与类型切换（已实现）

- FormulaEditorDialog、LookupEditorDialog、DataEditorDialog 合并为单一 ModelElementEditorDialog，删除旧平行对话框和入口；Macro Editor 保持独立。
- 普通分类不再保留类别专属 New；统一 New 子菜单见 1.2。实际元素右键只提供统一 Edit 入口，不提供直接修改 Document 的 Type 子菜单；MainWindow、画布和面板均打开同一 ModelElementEditorDialog。
- 通用 Name 与 Type 位于全部 Tab 之上，而不是某个 Tab 内。选择 Aux/Data/Lookup 后立即切换整个编辑区域，分别显示公式、Data 来源或 Lookup 点表。公式页初始请求尺寸为 600×360，实际尺寸取该请求与当前布局可用最小尺寸的较大者；EquationEditor 的 minimumSizeHint 高度为 96，仍可随对话框扩大。隐藏页不抬高初始最小尺寸，切换后以“当前页 minimumSizeHint + 固定余量”为推荐尺寸自动扩大但不自动缩小；固定余量由整个对话框 `layout()->minimumSize() - m_editors->minimumSizeHint()` 得出，兼顾 Ignored 页面且不得使用尚未完成布局的 QStackedWidget 实际占位尺寸。Stock/Flow 复用该对话框的公式编辑能力，但不得转换为其它类型，不提供这些目标选项。
- Aux 与派生 Data 互转保留同一用户公式；其它方向先判断原有公式、Raw 序列、文件来源或 Lookup 点表能否在目标类型中继续表达。能保留的内容必须保留，Document 不保存未提交或隐藏的第二份可写定义。
- 对话框可保留本次会话各页的临时内容，以便 Cancel 或切换回来；只有 OK 才提交。需要丢弃原有内容时明确询问“切换并丢弃”或取消，取消确认则保持对话框且不修改 Document。无内容损失不提示，同类型为 no-op。
- 类型切换通过一个原子 Controller 命令提交；保留 EntityId、名称、公式引用和已有视图投影。undo/redo 完整恢复切换前类型及被丢弃内容。Lock 或运行中 Type 只读，普通编辑禁止。
- Document 增加同 ID 的原子定义替换能力，复用 restore 的校验和对象工厂，但不在已有 ID 上套用 restore。先完整构建并校验目标 ElementSnapshot，再一次替换 unique_ptr、同步 named/invokable 索引和 Formula；失败保持原对象不变。不得用两个独立 remove/create 命令模拟切换，以免触发级联删除、产生中间空状态和丢失历史内容。
- Controller 的 ChangeRecord 保存切换前后完整 ElementSnapshot；类型不同时走上述原子替换，仍产生 updated/diagramUpdated 和 Structural 编译修订。现有 AST、DataCompiler、Evaluator 和 QDS 格式不需要平行重写，下一次编译按新类型工作。

## 2. SeriesTable 通用表格

Lookup 点表和 Data Raw 表共用 SeriesTable，不各自实现一套编辑逻辑。

### 2.1 Excel 风格交互

- 表格不需要 Add 按钮。最后一个空行可直接输入，出现内容后自动补充尾部空行。
- 根据编辑视口高度预填充空行，向下滚动时继续增加；当前行为最后一行时按 Down 新增并移动到下一行，因此可持续向下，不受初始行数限制。
- 单元格区域和行号区使用同一个右键菜单，提供 Insert row、Delete rows、Copy、Paste；行号区右键先选中该行。菜单以非模态 `popup()` 显示，关闭后由 Qt 释放，不通过模态 `exec()` 阻塞调用方。Insert 在当前行前插入；Delete rows 删除所有包含选中单元格的行，完成后当前格位于原删除区域第一行，若已越界则使用最后一行。Delete/Backspace 清空区域内容，不等价于删除整行。
- 支持单元格区域和扩展多选。Copy 将选中范围按 TAB 分隔放入系统剪贴板，字段中的 TAB、换行、回车和双引号使用标准双引号转义，可直接粘贴到 Excel。
- Paste 从当前单元格写入完整区域，必要时增加行；列数超出固定表格、引号未闭合等错误不得写入部分区域。支持从 Excel 复制的 TAB 区域及带引号 CSV 文本。
- 系统剪贴板的平台 COM 权限失败属于环境问题，不重试或伪造成功；可控单元测试仍覆盖文本内容和表格区域变化。

### 2.2 内容行状态

- 每一行维护一个“是否有任何非空单元格”的布尔标记，并维护 `lastFilledRow`，表示最后一个内容行的位置，而不是当前选中行或最后自动空行。
- 读入/setRows、普通填写/清空、Insert、Delete rows 和 Paste 必须同步更新行标记与 lastFilledRow。插入会移动后续标记，删除会移除对应标记；清空或删除最后内容行时只借助已有行标记向前定位。
- `rows()`、模型提取和保存直接截取到 lastFilledRow，不遍历所有视口/滚动预填空行逐格寻找内容末尾。自动增加纯空行不改变 lastFilledRow。
- 内容行中间的完整空行保留，尾部空行全部视为交互占位，不属于模型数据或保存内容。
- 预览等固定数据表可关闭自动增长；关闭后不自动补行、不用 Down 扩展，也不能通过粘贴或右键修改。

### 2.3 文件读写

- Save/Load 提供 TAB/TSV 和 CSV，统一使用 UTF-8 和共享分隔文本 Reader；Save 按扩展名选择分隔符并处理引号、换行。
- Load 先完整解析并校验列数，成功后才替换表格；文件不存在、无权限、格式错误或列过多时保留原内容。
- Reader 不负责 Lookup/Data 数值语义。Lookup 的 X 单调性和 Data 的时间/NA 校验仍由各自 Core 类型负责。
- 与外部 Data 的共享 Reader 边界见 [外部数据与 GET DATA 协议设计](external-data.md)，禁止在 UI 再维护 `QString::split()` 式平行 CSV 解析。

## 3. Lookup Editor

- Alternative ComboBox 选择当前草稿表，Add.../Rename... 用名称对话框添加或改名并保留稳定 choiceKey，Remove 禁止删除默认项或最后一项；非参数显示 Default choice，参数显示 Current choice。Default/Current choice 位于 Kind 下方独立一行，与 Alternative、Kind 和点表左缘一致。
- Kind 和 X/Y 点表编辑当前备选表，表格使用 SeriesTable 全部交互；切换备选表前必须校验当前点表。
- Save/Load 只保存或载入当前备选表的两列点数据。文件操作本身不修改 Document，OK 才提交当前表格。
- 数字单元格必须有限且可解析；LookupDefinition::create 继续负责点数、X 单调性和其它权威校验。
- 名称通过 Document::canRename 校验。全部备选表增删改和选择都是局部草稿，OK 时整个 ElementSnapshot 通过一条原子编辑提交；错误时保持对话框且 Document 不变，Cancel 丢弃全部草稿。
- 切换到非 Lookup 类型时，无论旧模型使用单表导入表示还是多备选表表示，都必须提示会丢弃 Lookup 内容。详细规则见 [Lookup 参数与备选表 UI 设计](lookup-parameter-ui.md)。

## 4. Data Editor

### 4.1 来源与提交

Data Editor 使用 Derived equation、Raw series、File 三个互斥来源页，以及独立的名称和 Interpolation 设置：

- Derived equation 编辑普通派生 Data 公式，提供统一高亮和补全。
- Raw series 编辑时间/值序列并提供 Save/Load；原始值支持有限数值和 `:NA:`。
- File 编辑文件路径、分隔符、时间行/列和首个数据单元格，用户公式显示为 `GET DIRECT DATA(...)`，内部 nameKey 公式由 Formula 统一转换生成。
- OK 只提交当前来源页，不能把其它页的临时内容一并写入。派生/文件公式与 Raw 互斥，沿用 validDataDefinition。
- Document::setDataDefinition 原子更新 equation、interpolationMode 和 rawSeries，Controller 用一条 ChangeRecord 撤销/重做，避免先写公式时被旧 Raw 拒绝或先写 Raw 时被旧公式拒绝。
- Raw 首版只编辑无维度标量。数组 Raw 不在表格中修改，派生/文件来源仍可编辑；禁止把数组值展平成标量。

### 4.2 文件参数与表格预览

- 路径保留用户输入和相对路径，不因预览改写为绝对路径；实际编译加载遵循外部数据的模型目录规则。
- Delimiter 提供 Automatic、TAB、Comma、Semicolon。Automatic 与编译 Reader 一致：默认 TAB，`.csv` 默认逗号；不让预览的启发式猜测与编译读取产生不同列。
- Time row or column 和 First data cell 保留 DIRECT 协议字符串，不由 UI 猜测工作表或 Excel 语义。
- Browse 选择文件后刷新；Refresh preview 显式重读，切换分隔符也刷新。OK 前要求可读文件及非空时间轴/首单元格。
- 预览是只读表格，不是 QPlainTextEdit。最多读取 256 KiB、解析前 64 条记录，超出时在独立状态标签说明截断；错误也显示在状态标签，不把错误文本伪装成数据行。
- 预览使用共享 Reader 和 SeriesTable 的固定数据模式，不自动增长、不允许编辑/粘贴，列标题可使用 A、B、C…；文件表头本身仍作为文件内容显示，不擅自提升为语义表头。
- 预览只用于查看，不把文件内容复制进 rawSeries，也不在打开对话框时修改 Document。

## 5. Macro Editor

- 编辑器只包含 Declaration 和 Equations 两个主要文本区，不显示 `:MACRO:` / `:END OF MACRO:` 包装。
- Declaration 编辑宏名称、参数、参数默认公式和输出签名，例如 `Scale(x = 2)`；支持多输出和签名重载。
- Equations 是多行文本区，每行一个 `target = formula`，支持行号、用户源文本高亮、补全和 Enter 换行；弹窗可见时 Tab/Enter 仍优先确认补全。
- 解析时在适配边界临时补齐宏包装，并为每条逐行方程补 MDL `~~|` 记录终止符，复用 MDL 宏结构解析及共享 Formula 转换，不维护第二套签名/方程解析器。包装和记录终止符均不出现在编辑文本中。
- 保留 MacroDefinitionData 的多方程、多输出、默认参数和重载语义。编辑器持有原 MacroSignature；名称或签名变化是替换原签名，不是新增副本。
- Document 提供签名级 removeMacro/updateMacro。Model 名称冲突、保留名称、重复目标、主方程缺失、非法默认参数和重载冲突继续由 Core 校验；错误保持对话框且 Document 不变。
- DocumentController 的 Macro 命令保存 before/after MacroDefinitionData。新增撤销删除新签名，编辑撤销/重做双向替换；普通编辑和 undo/redo 推进 modelDefinitionRevision/planRevision 并发送 documentChanged。
- 不为宏建立平行 AST、名称索引或 ChangeSet 元素类型；宏继续使用 MacroDefinitionData 和 Document 索引。

## 6. 验证与性能

- 七个类别按实际定义数显隐，Arrow/Cloud/Comment 不出现；Flow 可搜索定位，未使用 Lookup/Macro/Assertion 仍显示，Macro 重载可区分。
- 分类/元素右键、取消新建、实际删除、级联和 undo/redo 均有测试；不再查找 New XXX 伪元素。
- SeriesTable 覆盖直接追加、Down、视口/滚动增长、行标记、lastFilledRow、内部/尾部空行、Insert、单元格/行号区右键、区域 Delete rows 后当前行、清空、复制粘贴、TAB/CSV 往返、非法文件和失败不覆盖。原生右键菜单是独立测试函数，offscreen 明确跳过，真实 Windows Release 必须执行；不为 offscreen 修改生产菜单结构。
- Lookup/Data 文件按钮只改变临时表格，OK/Cancel、数值错误、undo/redo 和 QDS 适用往返均验证；数组 Raw 不被表格改写。
- Data 文件页验证参数恢复、用户公式、表格预览、64 行/256 KiB 截断、分隔符、只读和文件错误。
- Macro 验证 Declaration/Body、多行、行号、默认值、多输出、非法文本、名称/签名修改、Cancel 和 undo/redo。
- 重复创建真实对话框和表格操作的 profile 记录分配、末尾定位及校验路径；使用现有 profile-editor 固定场景，前台运行 Release profile，再执行 Release 后 Debug 全量回归。

# Model 定义入口与独立编辑器

## 1. 面板分类与入口

Model 面板以是否属于可模拟定义为收录标准，按 Stocks、Variables、Flows、Lookups、Data、Macros 固定顺序列出，全部类别在实际元素数为 0 时也显示。Lookup、Macro 等即使未被公式引用也必须列出，不执行使用情况过滤。Cloud 由 Flow 工具自动创建和维护；Connector、Comment 对模拟没有影响，因此三者均不进入面板。后续新增类型按该语义判断，不以当前示例名单作为永久白名单。

- 组内按 displayName 本地化排序，使用 nameKey、EntityId 或 Macro 签名保证稳定次序；名称搜索只过滤实际定义，不匹配 Comment 正文或未收录类型。
- Stock/Variable/Flow 双击选择并居中画布元素；Lookup/Data 双击打开独立编辑器。
- Macro 按 nameKey、参数个数和输出签名列出，双击打开 Macro Editor；不同参数/输出个数的重载是不同条目，不按显示名称合并。
- 分类右键菜单提供且只提供对应的 New Lookup/New Data/New Macro 等入口；实际元素右键提供 Delete。树中不显示 New XXX 伪元素，不为入口分配 EntityId。
- Delete 通过 DocumentController 的既有级联删除与 ChangeSet 提交；Lookup/Data 删除其模型定义，Macro 按完整签名删除。取消新建对话框不留下空定义，undo/redo 恢复原分类、签名和画布。
- 所有编辑器使用模态 QDialog，不新增 Dock，不建立第二套可写模型或长命编辑副本。OK 通过 DocumentController 写回，Cancel 不修改 Document。

## 2. SeriesTable 通用表格

Lookup 点表和 Data Raw 表共用 SeriesTable，不各自实现一套编辑逻辑。

### 2.1 Excel 风格交互

- 表格不需要 Add 按钮。最后一个空行可直接输入，出现内容后自动补充尾部空行。
- 根据编辑视口高度预填充空行，向下滚动时继续增加；当前行为最后一行时按 Down 新增并移动到下一行，因此可持续向下，不受初始行数限制。
- 右键提供 Insert row、Delete rows、Copy、Paste。Insert 在当前行前插入；Delete rows 删除所有包含选中单元格的行。Delete/Backspace 清空区域内容，不等价于删除整行。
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

- 编辑名称、Continuous/Extrapolate/Discrete 类型和 X/Y 点表；表格使用 SeriesTable 全部交互。
- 提供 Save/Load 按钮，保存或载入两列点数据。文件操作本身不修改 Document，OK 才提交当前表格。
- 数字单元格必须有限且可解析；LookupDefinition::create 继续负责点数、X 单调性和其它权威校验。
- 名称通过 Document::canRename 校验。OK 时 rename 与 setLookup 在同一个 undo 宏中提交；错误时保持对话框且 Document 不变，Cancel 不写回文件载入后的临时表格。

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
- DocumentController 的 Macro 命令保存 before/after MacroDefinitionData。新增撤销删除新签名，编辑撤销/重做双向替换；普通编辑和 undo/redo 推进 simulationRevision/compilationRevision 并发送 documentChanged。
- 不为宏建立平行 AST、名称索引或 ChangeSet 元素类型；宏继续使用 MacroDefinitionData 和 Document 索引。

## 6. 验证与性能

- 六个类别为空仍显示，Arrow/Cloud/Comment 不出现；Flow 可搜索定位，未使用 Lookup/Macro 仍显示，Macro 重载可区分。
- 分类/元素右键、取消新建、实际删除、级联和 undo/redo 均有测试；不再查找 New XXX 伪元素。
- SeriesTable 覆盖直接追加、Down、视口/滚动增长、行标记、lastFilledRow、内部/尾部空行、Insert、区域 Delete rows、清空、复制粘贴、TAB/CSV 往返、非法文件和失败不覆盖。
- Lookup/Data 文件按钮只改变临时表格，OK/Cancel、数值错误、undo/redo 和 QDS 适用往返均验证；数组 Raw 不被表格改写。
- Data 文件页验证参数恢复、用户公式、表格预览、64 行/256 KiB 截断、分隔符、只读和文件错误。
- Macro 验证 Declaration/Body、多行、行号、默认值、多输出、非法文本、名称/签名修改、Cancel 和 undo/redo。
- 重复创建真实对话框和表格操作的 profile 记录分配、末尾定位及校验路径；使用现有 profile-editor 固定场景，前台运行 Release profile，再执行 Release 后 Debug 全量回归。

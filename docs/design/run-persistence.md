# Run 持久化、RunCatalog 与模态管理器设计

状态：已定稿；本阶段已实现并完成 Release/Debug 全量回归，待用户审核。用户已确认单文件 `.qdsrun`、顶部 QToolButton 和独立 Load Runs 对话框。关联：[交互式模拟设计](live-simulation.md)、[可视化工作区、Run 管理与多 View 设计](visualization-workspace.md)、[参数扫描、分布计算与优化设计](parameter-experiments.md) §1.4。本文把本阶段限定为 Run 文件、RunCatalog、Manage Runs 和现有结果界面的数据源迁移。

## 1. 定位与本阶段范围

Vensim 语义：每个命名 Run 一个文件，Run 完成即写盘，跨会话保留并可重新加载对比。普通命名 Run 与后续交互快照共用本设计，不为快照建立第二套持久化通道。

本阶段包括：

- `src/io` 的单文件 `.qdsrun` 读写与目录扫描；
- SimulationController 拥有的唯一 RunCatalog；
- Simulation → Manage Runs... 的模态管理器；
- Simulation Settings 的 Results 页与 Workspace 目录配置；
- 现有 Graph/Table/Causes Strip/Compare Parameters 改用 Loaded 条目作为输入。

本阶段不做：逐 Chart visibleRunIds、画布 Chart、画布 Slider 面板、Live Run、参数实验 Case 落盘、Run 版本历史、回收站、加密/压缩，以及 Results/Constants Dock 删除。现有 Datasets 勾选在本阶段只表示 Loaded；现有 Graph 继续显示其 Loaded 输入，不新增“全局 Chart Visible”第三状态。后续逐 Chart 图例阶段再拆分每个 Chart 的可见性。

## 2. 文件格式与目录

- 每个命名 Run 一个 `.qdsrun` 文件，采用**未压缩 ZIP 容器**，恰好包含 `metadata.xml` 和 `series.csv`。普通 CSV 导出是后续独立功能，本阶段不再把裸 CSV 当完整历史 Run。
- `metadata.xml` 保存格式版本、SimulationSettings、原 modelDefinitionRevision（外部文件仅作 provenance）、状态、endTime/issues、变量 displayName/nameKey/unit/kind/Literal、Causes、完整 Literal Values、Lookup Model Parameters 的有序选择记录、Interactive Snapshot 的有序编辑日志和数组 dimensions/shape/列映射。Lookup 选择使用 `<lookup-choices><choice lookup="nameKey" lookup-name="displayName" key="choiceKey" name="choiceDisplayName"/></lookup-choices>`；旧文件缺少该节表示没有记录，不推测选择。重复 Lookup nameKey、空身份或空显示名拒绝读取。RunId 不写盘；显示名由目录文件名持有，加载/改名时通过不可变元数据副本绑定当前名称。
- `series.csv` 为 UTF-8 宽表，首列 `Time`。标量每变量一列；数组每逻辑元素一列，表头为 `nameKey[1-based-indices]`，实际恢复严格使用 metadata 列映射而不猜测 nameKey 语法。double 使用 17 位有效数字，NA 使用 `:NA:`。I/O 通过受控 Core 值 DTO/工厂恢复不可变 SimulationRun，不访问 StateSlot 内部布局，不重新编译模型或修改数值。
- 文件仍是历史结果而非完整可重现实验：首版不内嵌模型 Document，也不内嵌外部原始 Data、文件内容、ODBC 结果集或完整派生 DataSeries。`series.csv` 只保存已经输出的历史样本；即使其中包含某个 Data 变量的输出，也不是外部数据源归档。来源公式等轻量元数据只作 provenance，不保证文件、数据库或其它外部来源在重新运行时返回相同内容。加载后按 §3 标记 External/Unknown。
- 默认目录为 `<model-file-base>.runs/`；自定义目录在 Simulation Settings → Results 设置，保存于 `qds::io::Workspace`，不进入 Document undo、SimulationSettings 数值语义或 XMILE。QDS 始终显式保存 `run-directory-mode`（default/custom）和 `run-directory`（默认模式为空字符串），读取旧文件缺省时采用默认目录；保存不比较默认值。
- 默认目录且文档未保存时，Run 仅保留内存。保存文档后补写内存 Run；自定义目录按明确配置工作，相对路径以已保存模型目录为基准。
- Run 显示名 trim 后非空，并在目录内大小写不敏感唯一。文件名使用可逆 UTF-8 百分号转义，`%`、路径分隔符、Windows 保留字符和末尾空格/点必须转义；不得用简单替换造成 `a/b` 与 `a\b` 碰撞。目录内大小写不敏感文件冲突必须拒绝。
- 写文件使用同目录临时文件和原子提交；目录按需创建。扫描只接受普通 `.qdsrun` 文件，不跟随子目录或快捷方式。

## 3. RunCatalog 唯一权威

SimulationController 持有有序 `RunCatalogEntry` 集合，删除平行 `m_runs/m_loadedRuns` 权威。现有结果组件只接收由 Loaded 条目生成的只读快照，不反向拥有目录。

```text
RunCatalogEntry
  RunId                  会话身份，稳定且不复用
  presentation           非持久颜色和线型，创建/发现时分配且现有组合不重复
  displayName            当前目录显示名
  filePath               无文件 Run 为空
  Loaded                 是否已读入会话
  loadFailed             上一次显式载入是否失败；文件内容变化时允许重试
  run                    仅 Loaded 时持有 shared_ptr<const SimulationRun>
  revisionStatus         Current / Outdated / Unknown
  diagnostic             损坏、缺失、外部变化或文件操作失败
  contentHash            当前 Loaded 数据或 Discovered 文件的内容身份，用于显式 Refresh 对照
```

- Discovered、Loaded 都获得 RunId；加载不改 RunId。跨会话重新扫描允许分配新 RunId。
- `presentation` 是 Run 会话身份的固有展示属性，由 SimulationController 在普通 Run 完成、快照创建和目录发现时立即分配，不由 MainWindow 或图表按显示顺序补充分配。前 32 个预设颜色用于实线，第二组 32 个复用这些颜色但用于虚线，共 64 种组合；超过后继续生成新颜色，任何现有 `(color,lineStyle)` 组合不得重复。改名、Load/Unload/Reload、Refresh 和 View 切换保持不变；覆盖的新 RunId 重新分配，Delete 移除。Live 使用独立固定展示，不占命名 Run 分配序列。
- presentation 不写入 `.qdsrun`、QDS、Core SimulationRun 或 undo，也不随目录文件持久化；跨会话重新发现时按新会话分配。所有结果图和 Canvas Chart 只通过 SimulationController 查询，不保留第二份 Run→颜色/线型目录。
- 新完成的本会话 Run 保存模型定义 `modelDefinitionRevision`，后续按 DocumentController 的同一修订判断 Current/Outdated；纯 Model Parameters 数值变化不产生模型定义修订，因此不会使旧 Run 过期。非参数 Literal 数值变化推进定义修订并使旧 Run 过期，即使 planRevision 不变、缓存 Plan 可以复用也一样。
- `.qdsrun` 虽保存原 modelDefinitionRevision，也不据此伪造跨会话一致性。外部文件加载后 `revisionStatus=Unknown`，界面明确显示 External/Unknown，不冒充 Current，也不声称一定是旧结果。
- Unload 释放 `run` 数据，保留 RunId、文件名、显示名和诊断；Reload 复用 RunId。
- Delete 或同名覆盖产生的新 RunId 不复用旧 ID。Run 改名保持 RunId。
- `hasRunName` 和运行覆盖检查同时考虑 Discovered、Loaded 与内存条目。

## 4. 完成、覆盖与失败原子性

- 普通命名 Run 成功后自动 Loaded。无文件或文件写入成功后才注册新目录项。
- 同名覆盖使用新 RunId。先成功写入新文件，再一次替换目录中的旧同名条目；失败时旧文件、旧 RunId 和旧目录项保持不变。
- 覆盖写盘失败时，新结果仍可作为 `lastRun`/完成通知的只读结果观察，但不创建第二个同名目录项；发出明确错误，用户可修正目录后重新运行。不得删除旧结果来掩盖失败。
- 未保存文档的内存 Run 在保存后补写；单个补写失败保留其内存 Loaded 条目和诊断，其它 Run 可继续补写。
- 文件错误不使已加载的其它 Run 失效，也不改变 Worker 的数值完成状态。文件操作在 GUI 线程同步完成，不修改现有 Worker 生命周期或取消协议。

## 5. 打开、Refresh 与加载

- 打开/替换/reset 文档先清空旧 RunCatalog，再按新文档 Results 配置扫描。打开时只发现，不自动加载。
- 扫描 DTO 只包含路径、建议显示名、contentHash 和可读诊断，不建立第二个可写 Run 目录。
- Refresh 以规范化绝对路径对账：已有路径保留 RunId 与 Loaded 数据；新路径创建 Discovered 条目；仅 Discovered 且已消失的路径移除；Loaded 文件消失时保留条目并标记 Missing。
- contentHash 变化时保留当前 Loaded 旧数据和 RunId，标记 External change，要求显式 Reload，不在 Refresh 中静默替换结果。Loaded 条目在 Reload 成功前保留原内容身份，连续 Refresh 不得清除该标记；若外部文件恢复为原内容则可清除。Discovered 条目跟踪最新扫描 hash。扫描本身只读文件字节，不解析为 Loaded Run。
- 加载时按 nameKey 对齐列；当前模型不存在的列忽略，缺失变量不阻塞其它变量。结构损坏、Time/数值非法或空表头使该条目加载失败并显示原因，其它条目仍可加载。
- Reload 失败保留原 Loaded 数据和 External change 诊断，不先把旧数据清空。

## 6. RunManagerDialog

Simulation → Manage Runs... 打开模态对话框；后续 Chart 图例按钮复用同一入口。本阶段不增加常驻 Run Dock。

顶部使用统一 QToolBar，所有操作均为带图标和 tooltip 的 QToolButton，不混用底部 QPushButton：`Load... / Unload / Reload / Rename... / Delete... / Refresh / Results Folder... / Close`。Close 也位于顶部；底部只保留逐条操作结果和错误摘要，不设置 Apply/Save 事务，所有操作立即生效。

目录在工具栏下方只读显示。主列表没有 Loaded 复选框，使用只读 `Residency = Loaded / Not loaded` 列避免把驻留状态与操作选择混为一谈。主列表使用 ExtendedSelection，支持 Ctrl+A 和 Shift/Ctrl 多选，列为名称、Residency、Current/Outdated/Unknown、文件状态和路径；多选只用于 Unload/Reload/Delete，Rename 仅单选。

- **Load...**：打开独立的模态 Load Runs 对话框，不依赖主列表选择。该对话框只列 Not Loaded 条目，提供目录、过滤、全选/全不选和“本次载入”复选框；这里的勾选只表示待载入对象，不表示当前驻留状态。已确认载入失败的条目禁用勾选并显示原因，外部内容变化后允许重试；Load/Cancel 明确提交或放弃本次选择。
- **Unload / Reload**：作用于主列表全部选中条目；逐条执行，单行失败不影响其它行。Reload 重读文件并复用 RunId，失败保留该行原 Loaded 数据。
- **Rename...**：仅单选可用，显示名和文件名一起修改。文件已确认不存在时允许只改会话名并保留 Missing 诊断；其它文件失败保留原名、原路径和 RunId。
- **Delete...**：支持主列表多选，确认框显示条目数和完整路径列表。各文件独立删除，只有删除成功或已确认不存在的条目才从会话移除；失败条目保留，底部摘要明确成功/失败数量，不伪装成跨文件整体原子操作。无文件 Run 只移除内存项。
- **Refresh**：按 §5 显式对账，不自动监听外部进程。
- **Results Folder...**：直接打开同一个 SettingsDialog 的 Results 页，不在管理器复制第二套目录控件。应用新目录后保留旧目录中已 Loaded 条目及其原绝对路径，再扫描新目录；新发现和后续写入使用新目录。取消设置不改变目录或 RunCatalog。
- **Close**：只关闭对话框，不撤销已经完成的操作。

按钮按选择启用：Unload/Reload/Delete 至少需要适用的主列表选中项，Rename 仅单选；Load... 的确认按钮至少需要一个可载入勾选项。Rename/Delete 不进入模型 undo/redo。Dialog 不拥有 SimulationRun、Chart、Scene 或 Worker，不直接修改现有结果组件；所有变更经 SimulationController 完成并通知。

## 7. MainWindow 与现有结果界面集成

- 新文件、打开文件、保存路径变化和 reset 都通过统一 SimulationController 文档会话入口更新 RunCatalog，不在 MainWindow 另存第二份目录。
- 现有 `runs()/isRunLoaded()` 调用迁移到目录查询；Loaded 快照只包含当前有 `run` 数据的条目。
- 现有 Datasets 勾选只调用 Load/Unload。Graph/Table/Causes Strip/Compare Parameters 不读取 Discovered，不自行维护文件路径。
- Run 改名只刷新显示文字；删除/覆盖使使用旧 RunId 的选择失效。当前结果组件仍可在文档 reset 时清空，后续逐 Chart 阶段再实现按 RunId 的细粒度更新。
- Manage Runs 文件失败通过条目标记、`errorOccurred` 和对话框状态共同呈现，不使用无上下文的全局错误替代逐条诊断。

## 8. 测试与 profile

- I/O：`.qdsrun` 全字段往返、17 位精度、标量/数组/NA/空序列、metadata 与列映射、坏 ZIP/XML/CSV、Unicode/保留字符文件名、名称碰撞、目录创建和部分 nameKey 匹配。
- Catalog：完成写盘、覆盖新 RunId、覆盖失败保护旧项、未保存文档补写、Load/Unload/Reload、External/Unknown、Refresh 新增/缺失/外部修改、失败原子性和 reset。
- 管理器：模态行为、顶部 QToolButton、只读 Residency、主列表多选、独立 Load Runs 过滤/勾选/取消、批量 Unload/Reload/Delete 的逐条失败、目录设置页直达、切换目录保留旧 Loaded、重命名/删除确认、文件缺失、损坏条目不阻塞其它 Run、现有结果组件只接收 Loaded。
- 回归：Worker 完成/取消/失败、Plan 复用、Sensitivity/Experiment 不受目录操作影响；不改 Run 数值语义。
- Profile：200 个 Run 文件的扫描/hash/列表、单文件加载与写盘、Refresh 外部变化；记录字节数、文件数、分配和分阶段耗时，不把 inclusive 子阶段相加。
- 完成后先 Release 后 Debug 全量回归并自审停止；未经后续授权不进入逐 Chart 图例或画布 Chart。

## 9. 从 Run 应用 Model Parameters（已实现）

非 Interactive 的普通 Run 也应能作为 Model Parameters 的来源。入口位于分析结果界面的 Run 列表右键菜单，名称为 **Apply Model Parameters from Run**，统一使用 Model Parameters 术语，不使用 Initial Inputs、Literal Values 或 Replay 代替。RunManagerDialog 继续只负责驻留、文件和目录管理，不重复提供 Apply 动作，也不新增 Source Run Combo。

本功能只复用来源 Run 中与当前 Model Parameters 匹配的可调参数值，**不恢复完整实验基准，也不以复现来源 Run 为目的**；来源结果已经计算并保留，可继续用于比较。

### 9.1 用户语义

- 将选中 Run 记录的 Model Parameters 应用到当前 Document，便于从已有结果建立新的普通 Run 或 What-if 基准。
- 覆盖无维度 Literal Variable 的公式值、数值 Stock 初值、数值 Literal Flow 和 Lookup Model Parameter 的 Current choice，沿用统一批量写入路径。
- 不修改 Interactive 当前值、External Shock Timeline、仿真设置、随机种子或来源 Run。
- 应用后仍停留在当前模型编辑状态，不自动开始 Run；新结果由用户显式运行。
- 整个应用是一个原子 Document 编辑、一个 undo/redo 步骤和一次 ChangeNotification；不得逐项发送通知导致 Live 重复启动。来源 Run 与其曲线、日志和元数据保持不可变。

### 9.2 校验与边界

Run 当前保存执行与追溯所需的完整 `literalValues` 和 Lookup 选择记录，但不保存来源文档的 Model Parameter 角色；角色由当前 Document 持有。本操作以**当前 Document 显式声明的 Model Parameters**为过滤条件，从来源 Run 的完整 Literal Values 中取匹配值，不恢复或猜测来源参数角色。

- 入口仅对单个已 Loaded 且 Current 的 Run 可用；Discovered/未载入条目没有已解析的完整 Literal Values。右键某一行时以该行 Run 为目标，不要求预先选择，也不受其它行的选择状态影响。
- Current 只表示来源 Run 的 modelDefinitionRevision 与当前 Document 的 definitionRevision 一致；纯 Model Parameters 数值差异不影响 Current。非参数 Literal 数值和 Model Parameter 角色变化都会推进定义修订并禁止 Apply。Outdated 或 External/Unknown 一律禁止，不做逐项兼容性推断。Compare Parameters 使用同一定义一致性门禁，详见 simulation-ui.md §4.3。
- 数值只应用“当前 Model Parameters ∩ 来源 Run 中具有相同 nameKey/inputKind 的记录值”；Lookup 按 nameKey 取稳定 choiceKey，并验证它仍存在于当前集合。当前未被声明为 Model Parameter 的固定 Literal 定义保持原值，即使来源 Run 记录了它。
- 当前 Model Parameter 在来源 Run 中没有匹配值/选择记录时保持不变；来源中的其它 Literal Values 不应用到当前非参数目标。已记录但当前不存在的 Lookup choiceKey 使整个 Apply 失败，不写入部分数值。
- 不自动切换任何目标的 Model Parameter 角色，也不要求来源 Run 额外保存该角色。
- 全部值已经相同时不创建 undo 命令，并显示无实际变化；应用成功时报告实际修改数量，未匹配项目保持不变。
- 参数范围、公式 Literal 约束和修订通知复用现有 Model Parameters 规则，不建立第二套公式写入逻辑。
- Worker/Live/Interactive 活动或 Document 其它锁定状态下遵循现有编辑禁止规则。
- 模型定义变化使来源 Run 成为 Outdated 并禁止 Apply；不再允许向变化后的模型写入旧参数。外部文件重载后仍为 External/Unknown，也不允许 Apply。
- 不做细粒度兼容性、公式签名或单位推断；简单门禁就是 Current。纯 Model Parameters 数值变化不推进 modelDefinitionRevision，因此不会把来源 Run 错误变成 Outdated。
- Apply 本身只修改 Model Parameter 数值和 Current choice，modelDefinitionRevision 保持不变；来源 Run 与其它同定义 Run 继续保持 Current，并通过 evaluationRequired 正常刷新 Live。

### 9.3 验证预留

测试至少覆盖三类数值 Model Parameters 与 Lookup 选择、普通 Current Run、External/Unknown 禁止、未记录项目不变、来源额外 Literal Values 与当前非参数目标不变、无匹配/空差异无命令、原子 undo/redo、来源 Run 不变及不自动运行。GUI 验证 Run results 的 Run 列表右键入口、Loaded/Discovered、Current/Outdated/Unknown 和锁定状态；RunManagerDialog 不设置平行 Apply 入口。

Profile 复用 RunCatalog 场景，分别测量全值应用与全值相同的 no-op，记录实际参数数、Document 编辑命令数和修订次数，审查是否逐项重复扫描 Document 或重复编译。实现必须在独立功能分支完成测试、profile、Release 后 Debug 全量回归和自审，不自动提交或合并。

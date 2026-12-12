# 可视化工作区、Run 管理与多 View 设计

状态：已定稿，分阶段实施中。Layer、完整多 View 核心、View 标签管理、单活动 Scene、QDS version 2、逐 View Workspace、RunCatalog/模态 Run 管理器、画布 Chart 与 Flow Run 图例、Run results 非模态对话框和 6A/6B 实时仿真均已实现并完成双构建回归，详细规则见 [持久 Slider Group 画布面板设计](slider-groups.md)。

## 1. 目标与基本原则

可视化不再以不断增加常驻 Dock 为主，而按状态寿命和用户任务采用以下组织方式：

- 少量全局资源浏览器使用常驻 Dock；
- 集中管理任务使用模态对话框；
- 只读分析和临时结果使用非模态对话框；
- 需要保留、排版和反复交互的 Chart 与 Slider Group 使用持久化画布对象；
- 多 View 组织模型结构、交互实验和结果分析等不同构图，共享同一模型与 Run 会话。

唯一权威原则：

- Document 只有一份模型语义；View 不是模型副本。
- SimulationController 的 RunCatalog 只有一份 Run 会话目录；Chart 不拥有或复制 Run。
- 每个 View 拥有自己的投影、布局、View 私有对象和用户 Layer。
- QGraphicsScene 只是 View 的可交互投影，不是第二份可写 Document。
- 不用全局 Datasets 勾选状态同时解释“数据已加载”和“所有图中的可见性”。

## 2. 主窗口信息架构

### 2.1 常驻 Dock

目标只保留三个可常驻 Dock：

1. **Model**：全局模型定义浏览、定位和语义编辑入口。
2. **Layer**：活动 View 的用户 Layer 管理。
3. **Model Check**：结构、公式、单位、编译和运行诊断的统一呈现。

“常驻”表示可以停靠并通过 View → Panels 恢复，不表示强制始终可见。三个 Dock 仍可隐藏、浮动和保存窗口布局，不新增 Run results、Constants、Datasets 或 View 管理 Dock。

现有其它能力的目标去向：

| 现有能力 | 目标承载 |
| --- | --- |
| Run results / Datasets | 模态 RunManagerDialog；各分析对话框自己的 Run 控件；Chart 自己的图例 |
| Graph | 非模态分析结果对话框；持久化 Chart 是另一种独立画布对象 |
| Table、Causes Strip、Runs Compare | 非模态分析对话框，沿用各自现有 Run 控件 |
| Constants | 可持久化 Slider Group；单变量 Slider 和公式编辑器继续存在 |
| 编译及模型诊断 | Model Check Dock |
| Loop、因果树/链、参数扫描、分布计算 | 非模态分析对话框；需要时操作对应 View 的 AssistLayer |

迁移完成后删除 Run results 和 Constants Dock，不保留第二套等价面板或兼容入口。

### 2.2 模态与非模态边界

- RunManagerDialog 是模态管理器：加载/卸载、重命名、删除和刷新期间不操作画布；关闭后各 Chart 按新的 RunCatalog 更新。
- Simulation Settings、模型定义编辑器和 View 名称编辑继续使用模态对话框。
- Loop、因果分析和参数扫描结果使用非模态对话框，以便与画布联动；Monte Carlo 分布计算按专项设计使用模态对话框，打开期间保留结果，关闭时释放。现有 Graph、Table、Causes Strip、Runs Compare 已直接迁移为同一个非模态 RunResultsDialog 的标签页，保留各自 Run 控件；Graph 分析对话框和持久画布 Chart 是并存的两类结果承载，不得用创建 Chart 取代打开 Graph。
- 对话框不拥有 Document、Run、Scene 或 QGraphicsItem；只持有控制器弱引用和不可变结果共享指针。

## 3. Document、View 与投影

### 3.1 目标组成

```text
Document
├─ Model / Dimensions / Macros / SimulationSettings   全局唯一语义
├─ 全局 EntityId 与对象所有权
└─ 有序 ViewDefinition 集合
   └─ ViewDefinition { ViewId, name }
      ├─ ViewDefinition
      │  ├─ 模型 / Cloud / Connector 的共享定义投影及逐 View 布局
      │  ├─ Comment / LoopIdentifier 等 View 私有对象
      │  └─ Chart / Slider Group 定义
      └─ 有序用户 Layer 集合

SimulationController（文档会话，不进入 Document undo）
└─ RunCatalog / Live Run / Worker / Plan 缓存
```

`ViewId`、`LayerId` 与 `EntityId` 是不同身份空间。ViewId 和 LayerId 在 Document 内稳定且唯一；名称、标签顺序和 Layer 叠放顺序都不是身份。复制 View 分配新的 ViewId、LayerId 和 View 私有对象 EntityId，不复制共享模型实体。

多 View 已把单一 ViewDefinition 泛化为 Document 有序集合；Layer 始终属于各自 View，不经过 Document 全局 Layer 中间模型。

### 3.2 共享实体与独立投影

Stock、Variable、Flow、Data、Lookup、被 Flow 用作端点的 Cloud，以及 Connector 都保持 Document 级身份。一个模型实体或 Connector 可出现在零个或多个 View 中；同一 View 内同一定义至多一个投影。投影以 `(ViewId, EntityId)` 定位，不创建新的语义 EntityId。

每个投影独立保存：

- 位置、逐 View Route 和显示字体；
- 所属 LayerId；
- 由 Layer 派生的 Visible、Selectable 和当前 View 编辑门禁。

模型名称、公式、单位、FlowEndpoints 和 Literal 值仍只有一份。Connector 的 from/to、Polarity 和 Delay 同样属于共享定义；Route 和 Layer 属于逐 View 投影。任一 View 修改共享语义，其它 View 同步；移动、隐藏、锁定或删除一个投影不影响其它 View。

Connector 最后一个投影被移除时删除定义，避免留下无法管理的悬空标注；只要其它 View 仍有投影，定义就保留。模型实体和 Cloud 即使没有投影也仍由 Document/Model 管理。

### 3.3 View 私有对象

Comment、LoopIdentifier、Chart 和 Slider Group 属于唯一 View。复制或 Duplicate View 时分配新 EntityId，后续编辑不跨 View 自动同步。Connector 不属于这一类：它使用共享定义和逐 View 投影，Duplicate View 只复制投影与布局，不复制 from/to、Polarity 或 Delay 定义。

- Loop Identifier 的连续显示序号以所属 View 的同类型组为范围；Duplicate View 可复制显示序号，但新 View 内增删只重排该 View，不影响其它 View。
- Chart 保存显示配置，不保存 Run 数据副本。
- Slider Group 保存控件、布局和 Literal 绑定；它修改的 Literal 值属于共享模型，因此其它 View 的投影和 Chart 会观察同一值变化。

删除 View 只删除其中的投影和 View 私有对象，不删除模型实体、全局 Layer 以外的资源或 Run。真正删除模型实体时，Document 在一个原子 ChangeSet 中级联删除全部 View 的相关投影和连接。

## 4. View 管理与切换

### 4.1 中央标签页

主窗口中央使用 View 标签栏加当前 DiagramView，不使用 View Dock，也不以多个 QGraphicsView 共用同一 QGraphicsScene 冒充多 View。

- 每个标签显示 View 名称，点击切换活动 View；标签栏末尾 `+` 创建 View。真实 View 标签可通过拖拽调整持久顺序，`+` 始终恢复在末尾且不能成为排序对象；`tabMoved` 只调用 DocumentController::moveView，undo/redo 后标签顺序同步。标签不显示内联关闭按钮，双击标签最大化/恢复画布区，双击空白处和 `+` 不执行操作；Rename 只通过菜单/右键。
- 最大化画布只隐藏进入该状态前记录的 Dock 和工具栏，并保留标签栏、菜单栏与状态栏；恢复时还原各控件原先显隐，包括原本隐藏的 Dock。该状态不修改 Document、逐 View 视口或 Undo，也不是操作系统全屏。状态栏已有 Tab Bar 后不重复显示当前 View 名称或切换控件。
- 不设置独立 View 工具栏；标签栏、标签右键和 View 菜单共享管理动作，Chart 与 Slider Group 创建都使用绘图工具栏，Slider Group 按钮紧跟 Canvas Chart。
- `Ctrl+Tab` / `Ctrl+Shift+Tab` 按持久顺序切换下一个/上一个 View。
- 每个 View 保存自己的 zoom、中心点和滚动信息；切换时恢复自己的视口。
- 选择、悬停、工具预览和 AssistLayer 内容按 View/Scene 分离；切回时不把另一 View 的选择或高亮投射过来。
- 首版只在同一主窗口内切换，不做独立顶层窗口、拖拽拆分或 MDI。

### 4.2 管理操作

View 菜单和标签栏右键菜单共享同一组 QAction：

- **New View**：创建空 View 和一个 Default Layer；使用不冲突的 ViewN 名称。
- **Duplicate View**：复制投影、布局、用户 Layer 和 View 私有对象；共享模型实体与 Run，不创建新模型变量。同时在 MainWindow Workspace 中复制源 View 的 zoom、中心点和滚动位置，并在首次激活副本时恢复；New View 不复制视口，选择集合不复制。
- **Rename View**：只改显示名，ViewId 不变。
- **Delete View**：只从 View 菜单或标签右键发起；无论 View 是否为空都必须先经用户确认，最后一个 View 的所有删除入口均禁用。删除不影响模型语义和 Run，撤销仍恢复完整 View。名称明确为 Delete，不再使用容易误解为隐藏/关闭会话的 Close。
- **Move Left / Move Right**：不再提供菜单项；持久排序统一通过真实 View 标签拖拽完成。

New、Duplicate、Rename、Close 和排序都是 DocumentController 命令，支持 undo/redo。活动 View 切换、视口和选择不是模型编辑，不产生撤销项。活动 ViewId 与各 View 视口保存于 QDS Workspace。

### 4.3 投影的添加、删除与关联

Model 面板始终列出全局模型定义，并针对活动 View 提供：

- 画布和 Edit 菜单的 **Copy to View** 子菜单列出其它 View，对当前完整选择执行一次原子投影复制且不切换活动 View。ModelElement/Cloud/Connector 复用共享定义和原 EntityId，复制源投影的位置、Route 和字体；Comment/LoopIdentifier 是 View 私有对象，在目标 View 克隆新 EntityId，Loop 序号按目标组追加。所有新投影使用目标 View 当前活动 Layer，该 Layer 必须 Visible 且未 Locked；失败不留下部分复制。已在目标 View 的共享投影保持不变，并按 Add to Current View 规则自动补入新投影两端之间已有 Connector。操作不经过剪贴板，不产生新模型变量，不推进仿真/编译修订。

- **Add to Current View**：只为当前 View 建立投影，放在当前视口中心附近的确定性位置；其它 View 不自动加入。添加 Flow 时在同一命令中补齐其端点投影。
- 加入模型实体后，检查 Document 中已有的共享 Connector 定义：只要另一端也已在当前 View 投影，就自动补入该 Connector 投影。添加 Flow 及其端点时对全部新投影执行同一检查。只投影已有定义，不根据公式依赖创建新 Connector；自动投影使用当前活动 Layer 和本 View 默认 Route。
- **Remove from Current View**：只移除当前 View 的投影，并原子移除该 View 内因此缺少端点的 Flow/Connector 投影，不删除模型语义。Connector 定义在其它 View 仍有投影时保留；最后一个投影移除时删除定义。
- 投影存在级联不受 Layer 边界影响；但局部操作若会移除其它 Locked Layer 中的 Connector 投影，则整个操作拒绝并提示解锁。隐藏 Layer 只改变绘制，不执行存在级联。

画布 Delete/Backspace 默认打开删除方式对话框，安全默认项为 **Remove from Current View**，另提供 **Delete from Model...** 和 Cancel。局部删除只移除当前 View 投影并可撤销；全局删除明确影响所有 View，删除全局模型实体及关联 Connector。对话框提供“记住此选择并不再询问”，保存到应用级 `editing/canvasDeleteAction`：`ask`（默认）、`remove-from-view` 或 `delete-from-model`。记住全局删除后后续按键可直接全局删除，设置页必须清楚显示该风险并可恢复 Ask；该偏好不作用于 Cut、Model 面板或显式 Delete from Model 菜单。

Settings 的 Editing 页提供 `When pressing Delete on the canvas` 三项选择：Ask every time / Always remove from View / Always delete from Model。Cancel 对话框不写偏好。即使移除最后一个模型投影也默认保留 Model 定义；View 私有对象没有独立模型定义，局部删除即删除其所属对象。全局 Lock model 禁止全部删除，局部 Layer Locked 阻止局部删除；经确认或已保存的全局模型删除不受局部锁阻断。

新建或加入投影只影响当前 View；模型名称、公式、单位等共享编辑同步所有已有投影。Duplicate View 复制当时实际存在的投影，不因为两端存在而补入被刻意省略的 Connector。

在当前 View 绘制同向已有 Connector 时复用共享定义：缺少投影则补入，绘图工具指定的极性不同则原子更新共享 Polarity，所有 View 同步；Delay 保留，普通 Connector 工具也会显式清为无极性。反向连接是不同定义。自动 Add to Current View 不改变 Polarity。

刚创建且尚未编辑公式或连接的空占位元素改名时，若 nameKey 对应的模型实体已存在但不在当前 View，显示 **Use Existing / Cancel** 关联确认：Use Existing 删除占位定义，在原位置和 Layer 建立已有实体投影并自动补 Connector；Cancel 保留占位和原名称。若同名实体已在当前 View，或改名对象不是干净的新占位，则按普通重复名称拒绝，不静默合并模型实体。

剪贴板统一采用模型实体语义，不设置隐藏 Paste 模式：Ctrl+C 只捕获模型定义；Ctrl+X 先捕获相同定义，再经确认执行 Delete from Model；Ctrl+V 始终创建新模型实体和新 EntityId，并在当前 View 建立投影。Cut 确认取消时 Document 与原剪贴板均不变；Cut 的全局删除不受 Del/Backspace 删除偏好影响。Copy to View 不经过剪贴板，按上述共享投影/私有克隆规则处理。Copy/Paste、Cut/Paste 和 Copy to View 分别覆盖模型克隆、模型移动和跨 View 投影复用，不使用“局部删除 + 模型复制”。

Edit 菜单把 **Remove from View** 与 **Delete from Model...** 并列为整组选择命令；后者确认后全局级联所有 View。画布右击已选中项时保留现有多选，右击未选中项才替换选择；多选菜单的 Copy to View、Move to Layer、Remove from View 和 Delete from Model 均作用于完整选择。

## 5. View 局部 Layer

每个 View 拥有独立、有序的用户 Layer 集合和 Default Layer。一个投影或 View 私有对象在所属 View 中恰好属于一个 Layer；同一模型实体在不同 View 的投影可以属于不同 Layer。

- Visible、Selectable、Locked 和叠放顺序均为 View 局部状态。
- 真实选择条件仍为 `Visible && Selectable`。
- **Layer Locked 只禁止通过所属 View 编辑锁定投影和 View 私有对象**，包括移动、删除、重连、Route 修改以及从该投影发起的名称/公式编辑。
- Model 面板的全局语义编辑不受某个 View 的 Layer Locked 影响；全局 **Lock model** 继续负责整个 Document 的编辑锁定及运行期限制。
- Model 面板执行全局删除时不被个别 View 的 Layer Locked 阻断，所有 View 的级联在同一个命令中完成。
- Layer Dock 随活动 View 切换，并明确显示所属 View 名称；不显示 AssistLayer，也不暴露 Selectable 控件，后者仅由内部接口维护。
- Duplicate View 复制 Layer 名称、属性、顺序和投影归属，但分配新的 LayerId。
- 删除非空 Layer 时由用户选择 **Move objects to Default Layer**（默认）或 **Remove objects from this View**；空 Layer 可直接删除。前者只改归属，后者执行当前 View 的投影删除和存在级联，但不提升为模型删除。两种选择与 Layer 删除都在同一个原子 undo 命令中；Default Layer 不可删除。

不采用 Document 全局共享 Layer，也不采用“全局默认值 + 每 View 覆盖”的混合状态。Scene 的 AssistLayer 继续位于所属 View 的用户 Layer 之上，不进入 Document、管理器、真实选择或持久化。

## 6. RunCatalog 与模态 Run 管理器

### 6.1 三个状态必须分离

1. **Discovered**：伴生目录中已发现但尚未读入的 Run 文件。
2. **Loaded**：Run 已进入当前文档会话，可出现在 Chart 图例和分析选择器中。
3. **Visible in this Chart**：某个 Run 在特定 Chart 中可见；由该 Chart 独立维护。

Loaded 不再隐式表示所有结果视图全局可见。现有 `m_loadedRuns` 的全局显示语义随迁移删除，不在 Chart 中反写 RunCatalog 的全局可见布尔。

RunCatalog 是文档会话内 Run 条目的唯一权威。每个条目以会话 RunId 标识，保存当前显示名、文件路径、加载状态、不可变 `shared_ptr<const SimulationRun>`（仅 Loaded）、诊断和过期状态。RunId 在文档会话内稳定；改名不改变 RunId，覆盖同名 Run 仍产生新 RunId。磁盘扫描 DTO 不另建一套可写 Run 目录。

### 6.2 RunManagerDialog

Simulation → **Manage Runs...** 和 Chart 图例区的 Manage Runs 按钮打开同一个模态 RunManagerDialog。列表包含 Discovered 与 Loaded 条目：

- 主列表以只读 Residency 表示 Loaded / Not loaded，独立 Load Runs 对话框的勾选只选择本次载入对象；任何勾选都不控制特定 Chart 的可见状态。
- **Rename...** 同时修改目录显示名和对应文件名；RunId、结果内容、颜色和已有 Chart 可见状态不变。
- **Delete...** 经确认后删除磁盘文件并移除会话条目；未落盘 Run 只移除会话条目。所有 Chart 移除对应 RunId。
- **Refresh** 重新扫描目录；外部新增、移动或损坏文件逐条显示，不阻塞其它条目。
- 不提供“在所有图中显示”开关，不替 Chart 决定图例状态。

重命名和删除不进模型 undo/redo。文件操作失败时保留原会话条目和名称；只有文件操作成功或文件已确认不存在时才提交对应会话变更。RunManagerDialog 不直接修改 SimulationRun，也不保存 Chart 指针。

### 6.3 加载、覆盖和会话边界

- 新完成的普通命名 Run 和交互快照自动 Loaded。
- 打开文档时只发现并列出外部 Run，不自动加载。
- 首次 Loaded 时，所有已有 Chart 默认把该 RunId 加入自己的可见集合；之后用户可在每张图中独立修改。
- Unload 只从图例和分析数据源中暂时移除，保留会话 RunId 和各 Chart 的可见选择；重新 Loaded 时恢复。
- Delete 或同名覆盖产生的新 RunId 不复用旧选择。
- 文档替换/reset 清空整个 RunCatalog 和所有 Chart 的会话 Run 引用。

## 7. Chart 画布对象与逐图图例

详细对象模型、会话状态、创建/删除、锁定、空状态、生命周期、测试和 profile 见 [画布 Chart 与 Flow Run 图例设计](canvas-charts.md)。本节只保留工作区级不变量：

- Chart 是 View 私有的持久 ViewElement，参与 EntityId、Layer、选择、移动、尺寸、复制、删除、undo/redo 和 QDS。Core 只保存不依赖 Qt Charts 的 ChartDefinition；不保存 QChart、QWidget、QGraphicsItem、Run 指针或结果矩阵。
- Chart 绑定使用 Run 查询的单个可空 nameKey；Graph 和 Causes Strip 共用该绑定。模型改名通过同一 Document 命令更新绑定，模型删除后保留无法解析的历史绑定，不静默改绑同名新变量。
- 每张 Chart 的应用会话保存 visibleRunIds 和首次载入记录，寿命超过活动 Scene；这些选择和临时缩放不写入 QDS。RunPresentation 由 SimulationController 的 RunCatalogEntry 持有，同样不持久化。
- 图例列出 Loaded 且含当前可绘制绑定的 Run。首次 Loaded 默认加入各 Chart 可见集合；Unload 保留选择，重新 Loaded 恢复；Delete 或同名覆盖的新 RunId 不继承旧选择。
- 图例使用独立 Flow Layout，而非 Qt Charts 默认 QLegend。每项含勾选框、颜色块和名称，按可用宽度自动换行；图例区最多约三行，超出后只显示竖向滚动条。勾选只修改本 Chart，不反写 Loaded 或影响其它结果视图。
- RunPresentation 按 RunId 在同一会话内跨 Run results 与 Chart 一致，32 个预设颜色先用于实线、再以虚线形成第二组 32 个组合，超过后继续生成不冲突颜色；改名只刷新文字。tooltip 列出全部 Scalar Literal 输入并突出与当前 Document 不同的值。
- 图例区只显示 Run 条目，不含 Runs/Manage Runs header；模态管理器继续从 Simulation 菜单打开。所有 Run 隐藏时保留 Chart 和条目并显示明确空状态，不自动重新勾选。
- 独立 Canvas Chart 主入口在活动 View 创建 Chart；Graph 主入口继续打开分析结果界面。普通 Run 成功继续自动显示当前 Graph 结果，但不自动创建 Chart。Graph、Table、Causes Strip 和 Runs Compare 暂按现有结构保留，后续迁移为非模态对话框，不新增画布 Chart 式图例。
- TimeSeriesChartWidget 继续隔离官方 Qt Charts；Scene 通过受控 Item/代理承载 Graph 或 Causes Strip。标题属于 ChartItem 外框并可拖动，右键统一管理变量、类型和 Layer。Layer Locked 禁止持久对象编辑；全局 Lock model 禁止几何和模型编辑，但允许 Chart Settings 与 Run 勾选、图例滚动、曲线交互等分析操作。
- Live 作为图例独立临时项固定置首，与已勾选命名 Run 同时显示；命名序列先添加、Live 最后添加并覆盖其它曲线。参数实验 Case 仍由其结果对话框管理，只有显式提升后才成为普通命名 Run。

## 8. Slider Group 与交互模拟

Slider Group 是持久化 ViewElement，不是 Constants Dock 的替代品副本，而是 Literal 输入的另一种编辑投影：

- 保存有序 Literal EntityId 绑定、位置和尺寸；组成员可来自用户选择或“全部 Scalar Literal”。每个 View 可创建任意多个面板，同一 Literal 可重复出现在同 View 的不同面板和不同 View 中，所有控件通过 DocumentController 修改同一个模型值。
- 面板无标题，采用“变量名＋当前值”与单独 Slider 的两行紧凑布局；外边距 4px、行距 2px，无横向或纵向滚动条，内容按边界裁剪，用户通过八向手柄调整大小。只有 Slider 改值，变量名、数值、边框和空白都用于拖动面板。
- 删除 Literal 时移除各组绑定并保留组对象；跨 View/文档复制只保留能合法重映射的绑定，不留悬空 EntityId。右键复用公共菜单，自己的设置对话框通过勾选列表决定显示变量。
- 全局 Lock model 时仍允许合法 Literal Slider 为下一次/实时 Run 改值，但禁止几何和成员配置；所属 Layer Locked 时该组全部不可编辑。
- 单变量 Slider、输入变量颜色和未选中数值显示继续遵循交互式模拟设计。

交互会话、latest-wins、会话种子和快照仍由 SimulationController 统一拥有。全部 View 的 Chart 观察同一个 Live Run；非活动 View 不在后台重复执行 Worker或重绘，激活时再刷新。Table 等分析对话框可以显示同一 Live Run，但不另建实时会话。

实施拆分为 6A/6B：6A 先以现有单变量 Slider 完成实时会话、临时曲线、输入显示和快照，保留 Constants；6B 再实现持久 Slider Group 并移除 Constants。详细边界以 [交互式模拟设计](live-simulation.md) §1.1 为准。

## 9. 分析对话框与 View 联动

- Loop/Sketch 分析针对打开时的 ViewId；公式图仍来自全局模型，Sketch 图只读取该 View 的 Connector。
- AssistLayer 内容由对应 Scene 持有；切换 View、Source/Scope、模型编辑、文档替换或关闭对话框时按现有规则清理，不销毁容器。
- 分析对话框不得保存长期 QGraphicsItem 裸指针；定位通过 ViewId + EntityId 重新查询。
- 被定位实体不在活动 View 时，优先切换到包含它的 View；不擅自复制投影或修改 Layer 显隐。
- Graph、Table、Causes Strip 和 Runs Compare 已直接迁移现有面板及其当前 Run 控件到同一个非模态 RunResultsDialog，不为它们新增画布 Chart 式 Flow 图例或 visibleRunIds，也不反写 RunCatalog。Graph 对话框与持久画布 Chart 并存，运行完成仍打开 Graph 当前结果，不自动创建 Chart。对话框关闭只隐藏，不销毁 SimulationResultsWidget；再次显示保留标签和控件状态。
- 删除某 View 时，绑定该 View 的分析投影和对话框状态必须失效或关闭，不能保留旧 Scene 指针。

## 10. 持久化、撤销和互操作

### 10.1 QDS

QDS 完整保存有序 View、ViewId/名称、逐 View ViewDefinition、用户 Layer、投影归属、View 私有对象、Chart/Slider Group 定义，以及 Workspace 中的活动 View 和逐 View 视口。

旧单视图 QDS 在 I/O 边界一次性升级为一个 Default View；当前 hideLevel/exactLevel 的升级仍遵循 Layer 设计。运行时不得同时保留单 Diagram 与多 View 两套可写路径。

Run 文件仍位于伴生目录，不嵌入 QDS。RunCatalog、Loaded 状态、RunPresentation、逐 Chart RunId 可见集合和 Live Run 不进入 QDS。View/Chart 的持久配置与会话数据不得混合序列化。

### 10.2 MDL / XMILE

MDL/XMILE 的语义模型继续全局导入，当前单 Sketch/View 映射到一个 Default View。Chart、Slider Group、Layer 和额外 View 在格式没有等价表达时按明确警告丢弃；不得反写 hid 或伪造标准 XMILE 对象。多 View 的 MDL/XMILE 往返不是首版目标，需要单独评审格式映射。

### 10.3 撤销边界

进入 Document undo/redo：View CRUD/排序、投影添加/移除、Layer 操作、View 私有对象和 Chart/Slider Group 持久配置、Literal 值编辑。

不进入 Document undo/redo：活动 View 切换、视口、选择/悬停、Run 发现/加载/卸载/改名/删除、逐 Chart Run 显隐、Live Run、建立快照及分析对话框状态。

## 11. 生命周期与性能边界

- MainWindow 拥有活动 View 管理和各 Scene/View；DocumentController 拥有 Document 编辑命令；SimulationController 拥有文档级 RunCatalog 和 Worker。
- Scene 拥有本 View 的 QGraphicsItem、Chart/Slider 代理和 AssistLayer；ChartDefinition 与运行部件分离。
- RunCatalog 通知只携带 RunId/共享 const Run，不携带 Chart、Scene 或对话框裸指针。
- View 关闭先结束其画布交互、清理 AssistLayer 和代理订阅，再销毁 Scene；RunManagerDialog 不阻止安全的 Worker 收尾。
- 非活动 View 可延迟创建 Scene；已创建的非活动 Chart 只保留配置和必要数据引用，不持续重绘。
- Profile 必须覆盖：200 个 Run 的扫描/加载、10 张 Chart 的独立图例切换、单图更新是否触发其它图重建、500 元素 View 切换、Duplicate View、Slider 拖动期间非活动 View 更新，以及代理 Widget 数量和重复分配。

## 12. 验收边界

- 常驻 Panels 菜单最终只有 Model、Layer、Model Check；旧 Constants/Run results 路径删除。
- Run 加载与逐 Chart 可见完全独立；两个 Chart 可显示不同 Run 集合，改名同步而显隐不串扰，删除统一失效。
- View 新建、复制、改名、关闭、排序、快捷切换和最后 View 边界全部可撤销/验证。
- 同一模型实体在两个 View 中语义同步、布局/Layer/锁定独立；Duplicate View 不增加模型变量或 Run。
- View 私有对象编辑不跨 View 自动同步；Loop 序号只在所属 View 内重排。
- Layer Locked 与 Lock model 的范围不混淆；全局模型级联不被局部锁截断。
- Chart/Slider Group 完整覆盖增删改、复制粘贴、undo/redo、QDS 往返、缺失绑定和文档 reset。
- 多 View 的 Model Check 定位、Loop AssistLayer、关闭 View/文档和 Worker 销毁顺序无悬挂更新。
- 每个实施阶段完成正式 Qt Test、适用 profile、Release 后 Debug 全量回归和自审，再停止等待用户审核。

## 13. 非目标

首版不做任意 Widget 画布容器、通用仪表盘设计器、多顶层窗口/MDI、View 间自动同步 View 私有标注、跨会话逐 Chart RunId 选择恢复、实验 Case 隐式提升命名 Run、Python 嵌入式分析、全局 Layer 与 View 覆盖混合体系，或 MDL/XMILE 多 View 无损往返。

运行时 View Level 相关功能彻底废弃；MDL level/hid/exact 仅导入转换为 Layer，旧 QDS 隐藏字段仅一次性读取升级。任何 Document、I/O、Simulation、Analysis 修改均需用户在实施前明确授权，本设计本身不构成修改许可。

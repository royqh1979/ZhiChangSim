# 可视化工作区与多 View 重构计划

创建时间：2026-12-10 10:03:50 +0800

状态：已定稿，分阶段实施中。第一阶段 Layer/投影/删除/模型剪贴板已随 `2026-12-08-scene-layers-done` 完成；多 View 和 RunCatalog 已完成、合并并推送；画布 Chart 与 Flow Run 图例已实现并完成双构建验收。后续阶段未获实施授权。目标语义以 `docs/design/visualization-workspace.md` 为准。

## 1. 目标与问题证据

当前主窗口把 Model、Constants、Model validation、Run results 都组织为 Dock；SimulationResultsWidget 又集中持有 Datasets、Graph、Table、Causes Strip 和 Runs Compare。`SimulationController::m_loadedRuns` 同时决定结果是否加载和是否参与全部结果视图，导致：

- 特定分析结果长期占用主窗口，无法按构图组织；
- 无法让两张 Chart 独立选择 Run；
- Constants 与结果视图随 Dock 数量增长挤压画布；
- Document 只有一个 DiagramDefinition，无法让同一模型采用多套布局；
- 若直接复制 Document 实现多 View，会复制公式、Literal 和 Run，形成多权威；
- 若只让多个 QGraphicsView 共用 QGraphicsScene，则投影、布局、选择和 Layer 仍耦合，不是目标多 View。

目标是用分析对话框、持久 Chart/Slider Group、View 局部 Layer 和真正的多 View 建立单一、可持久化的工作区模型，并最终只保留 Model、Layer、Model Check 三个常驻 Dock。

## 2. 权威与依赖边界

- Document：唯一模型语义、全局 EntityId、多个 ViewDefinition；每个 View 拥有投影、布局、View 私有对象和用户 Layer。
- DocumentController：View、投影、Layer、画布对象及 Literal 编辑的唯一命令入口。
- SimulationController：唯一 RunCatalog、Live Run、Plan 缓存和 Worker；Loaded 与逐 Chart Visible 分离。
- RunManagerDialog：模态管理入口，不拥有 Run 或 Chart。
- Chart：拥有本会话的 visibleRunIds，不拥有 Run，不反写全局 Loaded。
- DiagramScene：所属 View 的 Item、代理 Widget 和 AssistLayer 所有者。
- Layer 重构是本计划前置依赖；其单视图实施必须直接把 Layer 放入当前 DiagramDefinition，禁止先实现 Document 全局 Layer。

## 3. 范围

- 模态 Run 管理器：发现、加载/卸载、改名、删除、刷新和错误状态。
- 每张 Chart 独立图例显隐、输入 tooltip、Run 改名同步和删除失效。
- 持久 Chart 与 Slider Group 画布对象及交互模拟联动。
- Table、Causes Strip、Runs Compare 的非模态局部 Run 选择。
- View 标签栏、New/Duplicate/Rename/Close/排序和键盘切换。
- 共享模型实体与逐 View 投影、View 私有对象、逐 View Layer 及 AssistLayer。
- QDS 多 View/画布对象持久化与旧单视图一次性升级。
- 最终删除 Constants、Run results Dock 和全局 Datasets 可见语义。

## 4. 非目标

- 不复制模型或 Run 来实现 View，不引入全局 Layer + View 覆盖。
- 不做多顶层窗口、MDI、任意 Widget 容器或通用仪表盘。
- 不改变 Core 积分、参数实验、随机流或 Run 数值语义。
- 首版不持久化逐 Chart 会话 RunId 选择，不为此外加 Run 元数据目录。
- 不承诺 MDL/XMILE 多 View、Layer、Chart 或 Slider Group 无损导出。
- 不顺带实现优化、分布计算统计、行为阈值或 Reality Check。

### 4.1 实施授权门禁

- 运行时 View Level 相关功能彻底废弃；MDL level/hid/exact 只转换为导入 View 的 Layer，旧 QDS 只在 I/O 边界一次性升级，不保留运行时或导出兼容层。
- 本计划及各阶段设计不构成代码修改授权。任何 Document、I/O、Simulation、Analysis 相关实现、接口、格式或语义修改，都必须在动手前取得用户明确同意；未经同意只能阅读、分析和提出方案。
- 每次实施严格限于用户当次批准的一个功能及其明确范围，不自动执行后续阶段。发现需要扩大范围或触及上述子系统时立即停止，报告原因、受影响位置和替代方案，由用户决定是否纳入；不得以局部补丁、平行模型或兼容层绕过授权。

本次多 View 授权：在 `feature/multi-view` 修改 Document/Diagram、DocumentController、QDS I/O、Scene/ModelPanel、Analysis 的 View 定位与 Sketch 来源及对应测试/profile。不得修改 Simulation 数值语义，不进入 RunCatalog、Chart、Slider Group 或交互模拟。

设计复审修正：不保留 `Document::diagram()` 或 Default View 便捷重载；真实投影状态命名为 ViewProjection，定义/逐 View 快照分别命名为 ElementSnapshot/ElementViewSnapshot，ChangeSet 分别记录语义、投影、Layer 和 View 变化。该方案在 `docs/design/views.md` 复审通过前不得写生产代码或测试。

实施边界复审：用户明确取消既有 Comment Junction/注释虚线 Connector 功能。Connector 端点统一限定为 ModelElement/Flow，Comment 与 LoopIdentifier 均不可连接，因而共享 Connector 不引用 View 私有对象；MDL/XMILE 的注释连线只在导入边界忽略，QDS version 2 不保存此类定义。该决定同步到 SFD、CLD 和互操作设计，不引入 View 私有 Connector 平行类型。

## 5. 分阶段迁移

每个阶段都是独立功能和独立审核门禁；不得因本计划已评审就自动连续实施。每阶段按项目规则建立/使用明确分支，先定稿对应详细设计，再实现、测试和 profile。

1. **前置 Layer 垂直迁移**：已由 `2026-12-08-scene-layers-done` 完成，Layer 归属采用当前 DiagramDefinition/未来 ViewDefinition，Locked 为 View 局部；未实现多 View。
2. **多 View 核心垂直迁移**：把现有 DiagramDefinition 泛化为 Document 有序 ViewDefinition，建立投影键、View 私有对象归属、逐 View Layer/Route/字体和全局级联；不在中间状态保留单/多 View 双写。
3. **View 管理与 Scene 生命周期**：实现标签栏、管理动作、逐 View Workspace、Model 面板 Add/Remove projection、分析定位和非活动 Scene 更新策略。
4. **RunCatalog 与管理器**：统一 Discovered/Loaded 会话目录，实现模态 RunManagerDialog、文件操作及加载错误；解除 loaded 的全局图显隐含义。当前在 `feature/run-catalog` 实施已定稿的 RunFile/RunCatalog/管理器/Results 目录和现有结果界面的 Loaded 数据源迁移，格式为单文件 `.qdsrun`（未压缩 ZIP 内 metadata.xml + series.csv），不提前实现逐 Chart 图例或删除 Results Dock。
5. **画布 Chart 与逐图图例**：建立 Core ChartDefinition、Controller 命令、Scene 代理、QDS 往返和 Flow Run 图例；独立 Canvas Chart 动作在活动 View 创建 Chart，Graph 继续打开分析结果界面，普通 Run 继续自动打开当前结果。图例与画布对象作为同一功能实施，不先给现有结果面板增加 visibleRunIds。详细设计见 `docs/design/canvas-charts.md`。
6. **实时仿真（6A/6B）**：6A 复用现有单变量 Slider，完成 Live Run、latest-wins、会话种子、临时曲线、输入显示和快照，保留 Constants；6B 实现持久 Slider Group、布局/Layer/QDS/undo 并移除 Constants Dock。每阶段独立设计评审、实施和审核，不自动连续执行。
7. **分析对话框迁移**：现有 Graph、Table、Causes Strip、Runs Compare 面板及其当前 Run 控件直接迁移为非模态对话框，不新增画布 Chart 式图例或局部 visibleRunIds；Graph 不被画布 Chart 取代，最终 Panels 只保留 Model、Layer、Model Check。
8. **互操作与收尾**：旧 QDS 升级、MDL/XMILE 明确丢弃警告、全量翻译/NEWS/设计/profile 更新；只有明确授权才提交、合并或推送。

多 View 必须先于 Run/Chart：后续画布对象直接落入正确 View 归属，不先实现单视图临时持久化再迁移。若依赖关系要求再次调整顺序，先更新本计划及目标设计并重新评审。

## 6. 关键不变量

- 一个模型实体只有一份名称/公式/单位/Literal；投影以 `(ViewId, EntityId)` 定位。
- 同一 View 中同一模型实体或共享 Connector 定义至多一个投影；Comment/Loop/Chart/Slider Group 等 View 私有对象只属于一个 View。
- 每个 View 有独立 Default Layer；投影/View 私有对象恰好属于所属 View 的一个 Layer。删除 Layer 由用户选择移动 Default 或移除当前投影，不隐式提升为模型删除。
- Remove from View 与 Delete from Model 分离；Add to Current View 自动补入两端已存在的共享 Connector 投影，但不复制其它 View 布局或新建公式连接。
- Layer Locked 只限制所属 View 的发起路径；Lock model 才是全局编辑锁。
- Run Loaded、Chart Visible、Chart 变量配置是三种不同状态。
- Run 改名保持 RunId；删除移除所有 Chart 引用；覆盖同名 Run 使用新 RunId。
- Chart 不复制 Run 数据，Slider Group 不持有第二份 Literal 值。
- 删除 View 不删除模型/Run；删除模型实体原子级联全部 View。
- AssistLayer 不进入 View 的用户 Layer、Document、undo 或持久化。

## 7. 验收与 profile

- Qt Test 覆盖 Run 文件成功/失败、模态管理、逐 Chart 独立性、View CRUD/undo、共享语义与独立布局、投影级联、Layer 锁边界、QDS 往返、旧文件升级和不同销毁顺序。
- 现有合法 Run、图表、Constants、Loop 分析和文档场景必须迁移为等价断言，不得因旧 UI 删除而丢掉业务边界。
- Profile 使用 200 Run、10 Chart、500 元素和逐 View 代理对象场景，记录热点、调用次数、重建范围、Inactive View 重绘和分配，而不只记录总耗时。
- 每阶段先 Release 后 Debug 构建 `all-test-targets` 并运行完整 CTest；完成后自审并停止等待用户审核。

## 8. 审核重点

- View 局部 Layer Locked 与全局 Model/Lock model 的边界是否始终一致。
- Cloud/Flow 端点、Connector、Loop 序号和跨 View 删除是否保持 Document 不变量。
- RunCatalog 的 RunId、改名/覆盖/卸载/重载和 Chart visibleRunIds 是否无错位。
- 首版不跨会话恢复逐 Chart RunId 选择是否是可接受的明确限制。
- 代理 Chart/Slider 在非活动 View、文档 reset 和 View 删除时是否安全且无重复重绘。
- 迁移后是否完全删除旧 Dock、全局 Datasets 可见语义和单/多 View 平行路径。

## 9. 多 View 实施记录

- Document/Controller 已迁移为显式 ViewId、语义与投影分离及四类 ChangeRecord；删除 `diagram()`、Default View 便捷重载和混合布局 DTO。Core/App 覆盖连续 Duplicate 命名、非首行 Default Layer 复制、跨 View 删除和 undo/redo 通知方向。
- MainWindow 使用 QTabBar + 单活动 Scene，支持 New/Duplicate/Rename/Close/Move、Ctrl+Tab、逐 View 选择/视口和分析定位；LayerPanel/ModelPanel/LoopAnalysis 使用活动 ViewId。
- QDS version 2 统一保存全局语义、有序 views、逐 View Layer/投影/私有对象和 Workspace；version 1 仅在读取边界升级。多 View 往返、空 View、UID 重映射和非法引用测试位于 `TestViewFiles`。
- 用户决定取消 Comment Connector 后，端点统一限定为 ModelElement/Flow，LoopIdentifier 也不可连接；MDL/XMILE 与旧 QDS 展示连线在导入边界忽略，不引入私有 Connector 类型。
- `docs/profile/views.md` 固定 5 View、100 Variable、500 Connector、3000 投影。基线完整 QDS 打开为 29.619 ms / 22069 次分配，纯解析为 13.436 ms / 5585 次分配；据此发现 Reset 后 Active 通知重复重建 Scene。去除第二次重建后两轮为 22.924/23.594 ms、15854 次分配，通知和稳定校验和不变，纯 View 操作无额外编译或 Run。
- 最终验收：Release 与 Debug 的 `all-test-targets` 均构建成功，CTest 各 42/42 通过；显式开启 `QDS_ENABLE_XMILE_CORPUS_TESTS` 后 67 个 XMILE 文件全部通过。全部 Profile 目标可构建，`profile-views 3` 最终校验和与修订/Run 不变量有效。未提交、未合并、未进入 Run 管理。

## 10. View 标签与多选菜单复审跟进

- Tab 不再显示内联 Close；双击有效 Tab 最大化/恢复 Dock 和工具栏，空白与 `+` 双击无动作，Rename 仅菜单/右键。Status Bar 不重复 View 信息。所有 Close View 无论空否都必须确认，最后 View 的共享 QAction 禁用；关闭窗口先恢复原布局再持久化。
- View 菜单与 Tab 右键共享管理 QAction。Duplicate View 在 Active 切换前由 Controller 通知 source/copy，MainWindow 复制 zoom/center/scroll，选择不复制。
- 新增 Copy to View：共享模型/Cloud/Connector 复用定义并复制投影布局，Comment/Loop 在目标 View 私有克隆，使用目标活动 Layer，原子 undo 且失败回滚；不切换活动 View、不推进编译。重复复制已有共享投影不产生空命令。
- Edit 菜单并列 Remove from View / Delete from Model，Copy to View 动态列出目标 View。画布右击已选中项保留完整多选，右击未选中项才替换；多选菜单包含 Copy to View 和 Delete from Model，Move to Layer 同样作用于整组。
- 跟进验收：View 专项 14 项通过，Release 与 Debug CTest 各 42/42，中文翻译 485 条全部完成。`docs/profile/views.md` 保留三轮新场景数据及系统负载异常；Restore 高分配属于 Qt 控件恢复路径，无 Document/Active 通知，未做无证据优化。未自动提交。

## 11. RunCatalog 与模态管理器实施记录

- 实施分支为 `feature/run-catalog`。Core 通过 `SimulationRunData` / `SimulationRun::fromData()` 提供受控不可变恢复；I/O 新增共用 `ZipContainer` 和单文件 `.qdsrun`，QDS 原往返与损坏输入回归保持通过。
- SimulationController 只持有 `RunCatalogEntry`，统一内存/文件条目、Loaded 快照、Load/Unload/Reload、覆盖新 RunId、重命名/删除、目录切换和保存后补写。MainWindow 保存/打开经同一目录配置入口；Workspace 保存自定义 Results 目录。
- 模态 RunManagerDialog 使用顶部工具按钮、只读 Residency 和主列表多选；Load Runs 独立过滤/勾选，Results Folder 直接打开同一 SettingsDialog 的 Results 页。现有 Datasets 仅操作 Loaded，未实现逐 Chart Visible。
- 端到端测试覆盖已保存模型完成落盘、重开只发现不载入、显式 Load、未保存模型保存后补写和自定义目录往返。旧 UI 回归中的同名重开场景显式接受覆盖；内存 Run 的卸载场景先配置文件目录，不删除原结果断言。
- 自审修复：损坏数组映射/CSV 数值始终提供错误原因；非法编码文件名显示诊断；运行期间模型已修改时新条目不再误标 Current；Loaded 外部变化在连续 Refresh 后仍保留标记，直到显式 Reload 或文件恢复原内容。
- `docs/profile/run-catalog.md` 固定 200 Run、每个 1001 样本、1 标量与 1 个四元素数组。最终实现三轮写盘中位数 2402.069 ms，200 文件 SHA-256 扫描约 28 ms、目录对账约 32 ms、200 行列表中位数约 29.862 ms，单文件载入约 1.4 ms；通知、分配、字节和校验和完整记录。没有分离 self-time 证据，未实施写盘优化。
- 中文翻译包含 RunFile/ZipContainer 的实际运行时上下文，578 条全部完成，无 unfinished 项。最终 Release 与 Debug 的 `all-test-targets` 均构建成功，CTest 各 46/46 通过；Debug 首次未带 Qt PATH 的启动失败已由正确环境重跑覆盖。用户审核后提交 `340bd56 Add persistent run catalog and manager`，合并提交 `349416e` 已推送 `origin/master`，功能分支已删除。

## 12. 画布 Chart 与图例设计细化

- 用户澄清：只有持久画布 Chart 需要逐图 Run 图例；现有分析结果面板后续直接迁移为对话框，本阶段不给它们新增局部 visibleRunIds 或 Flow 图例。原计划中的“先给现有 TimeSeriesChartWidget 增加逐图选择”取消，合并到画布 Chart 垂直功能。
- 用户进一步纠正：Graph 分析结果对话框与持久画布 Chart 必须并存。Graph 入口及普通 Run 完成后的当前结果展示继续保留；只有独立 Canvas Chart 动作显式创建画布对象。此前把 Graph 改为创建 Chart、取消 Run 自动展示结果属于越权修改，本阶段恢复，不提前实施分析对话框迁移。
- 画布对象审核修订：标题归入 ChartItem 外框并可直接拖动，图例不再显示 Runs/Manage Runs header；允许空变量创建，右键提供单变量选择、Graph/Causes Strip 类型、Move to Layer、Copy to Layer 和 Delete。两种类型均为单变量多 Run，Causes Strip 显示目标及直接原因并共享时间轴。后续自定义 Graph 才是单 Run 多变量、最多两种单位的主/副 Y 轴及可选 X 变量，本期不实现。
- 同轮补充：Chart 右键必须嵌入并复用现有 Display properties/Layer/View/Delete/Lock 菜单，不建平行菜单；新增 Line/Line with Points/Points 绘制方式和数据点悬停数值。结果 Data 页复用只读 SeriesTable，保留多选与 TAB 复制。无保存布局时 Model/Layer 默认右上/右下。全部完成后统一执行 profile 与双构建验收，不中途重复全量。
- 界面复审：Canvas Chart 使用独立图标并移至绘图工具栏，分析 Graph 保留原图标；View 标签支持真实标签拖拽排序并固定 `+` 末尾，移除 Move Left/Right 菜单；Close View 全部更名 Delete View，确认和 undo 语义不变。
- 同轮追加：仅在单独选中 Chart 时于四角和四边中点显示八个 Visio 风格空心句柄，多选不显示或启用缩放；拖动时对侧边/角固定，尺寸与位置一次原子提交。所有可移动画布元素统一 OpenHand/ClosedHand/DragCopy 光标，八向缩放使用对应 Size 光标。
- 界面复审跟进：Chart 右键不显示 Formula editor，Chart Settings 在 Display properties 上方；标题下无分隔横线；空 Graph 保留默认 X/Y 轴；Chart Settings 变量输入无占位项，空白可提交，未知变量在 OK 时提示且不关闭对话框。Canvas/Graph 图标及工具栏归属通过。`profile-views 3` 校验和、3000 投影、500 Connector、修订和零 Run 不变，输出更名为 delete_view/delete_undo/delete_redo。最终 Release 与 Debug CTest 各 47/47，601 条翻译零 unfinished；本批修订未提交。
- 同轮 profile 证明单图设置发生 11 次重建且隐藏类型也刷新后，用户批准本轮限定修正：定义编辑只刷新目标 Chart，绘图只重建当前 Graph/Causes Strip 页面；不展开其它性能优化。
- 图例不使用 Qt Charts 默认 QLegend，而由独立 QScrollArea + Flow Layout 组成。每项含勾选框、Run 颜色块和显示名，随宽度自动换行；最多约三行，超出后只出现竖向滚动条，Manage Runs 固定在图例 header。
- ChartRunSession 以 `(ViewId, ChartId)` 保存 visibleRunIds 和 initializedRunIds，寿命超过单活动 Scene；首次 Loaded 默认勾选，Unload/Reload 保留用户选择，Delete/覆盖新 RunId 正确失效。上述状态不进 Document、undo 或 QDS。
- Chart 持久定义复用 View 私有对象、ElementSnapshot/ViewProjection、DocumentController 和 QDS version 2，不建立 Scene 私有旁路。Run 颜色按 RunId 在文档会话内统一分配，跨 Chart 一致且不受目录 prepend 影响。
- Locked 只限制移动、尺寸、删除和持久配置；Run 勾选、图例滚动、tooltip、Manage Runs 和曲线缩放/平移属于分析会话，不被 Locked 禁止。
- 设计阶段仅修改 `docs/design/canvas-charts.md`、工作区设计、架构索引和本计划，并提交 `60badb0 Design canvas charts and flow run legends`；用户随后明确授权在 `feature/canvas-charts` 实施，不自动进入 Slider Group 或分析对话框迁移。

## 13. 画布 Chart 与 Flow Run 图例实施记录

- Core 新增 `ElementKind::Chart`、`ChartDefinition::Data` 和受控 Document/Controller 命令；Chart 复用 View 私有对象、ElementSnapshot/ViewProjection、复制/删除/undo 和 QDS version 2。变量改名会在同一命令记录 Chart 绑定快照，撤销/重做不留下新 nameKey。
- TimeSeriesChartWidget 支持有序 nameKey；CanvasChartWidget 持有绘图和自定义图例，RunFlowLayout 只负责换行，ChartItem/QGraphicsProxyWidget 负责 Scene 几何与所有权。图例最多约三行并竖向滚动，Manage Runs 固定可见。
- MainWindow 按全局 Chart EntityId 保存 visibleRunIds/initializedRunIds 和统一 Run 颜色，Scene 重建后恢复；独立 Canvas Chart 动作创建活动 View Chart，Graph 继续打开分析结果界面，普通 Run 继续自动显示当前结果且不创建 Chart。Locked 下 Run 勾选和曲线交互仍可用。
- 正式 Qt Test 覆盖两图独立勾选、首次/重新 Loaded、改名/覆盖、View 切换、QDS 重开不恢复 RunId 选择、空状态、Locked、真实 View 尺寸句柄、Literal tooltip 和非法 Chart XML。新增 Chart 不重建旧图也有固定断言。
- 调试发现勾选框在 `setChecked()` 信号栈中被同步删除导致崩溃；改为布局移除后 `deleteLater()`，原场景保留。初始化重复创建一代无用图例的问题也已消除。
- `docs/profile/canvas-charts.md` 固定 10 Chart、200 Run、101 样本和 2000 勾选项。基线新增 10 图发生 110 次曲线重建；按 Document added 只初始化目标 Chart 并删除 Graph 重复刷新后固定为 10 次。最终五轮创建中位数 322.389 ms，单图勾选约 53.654 ms，Flow 重排约 9.370 ms；异常轮次和冷却条件完整保留。
- 初次 Release 验收时，既有 `editor-commands` 的两处剪贴板图像读取和 `editor-sensitivity-dialog` 的一处剪贴板文本读取因系统 `OpenClipboard` Access Denied 失败；未修改或跳过这些测试。系统剪贴板恢复后，最终 Release 与 Debug 的 `all-test-targets` 均构建成功，CTest 各 47/47 通过。
- 入口修正专项覆盖普通 Run 和 Graph 不创建 Chart、Graph 打开结果界面、独立 Canvas Chart 动作显式创建对象；同场景 profile 复测保持 10 次创建重建、单图 1 次勾选重建和 Flow 0 次曲线重建。Debug 全量还暴露既有多选菜单测试在临时菜单销毁后读取裸指针的问题，测试改为在 Show 事件中记录存在性和 enabled 值，不保存失效指针；最终双构建回归覆盖该修正。
- 审核修订已并入：Chart 持久定义改为单个可空 nameKey、Graph/Causes Strip 和三种 seriesStyle；Chart Settings 统一设置类型、可筛选变量和绘制方式，数据点支持悬停数值。外框标题可拖动，Graph 不重复绘制内部变量标题；内部代理右键进入同一个 Scene 菜单并复用 Display properties/Layer/View/Delete/Lock，Copy to Layer 使用新 ChartId 和原子 undo。
- 分析结果 Data 页使用只读 SeriesTable，时间并集和缺失值仍由 SimulationTableModel 统一计算；表格接管焦点下的 Ctrl+C，多选区域以 TAB/LF 复制。VariableComboBox 同时服务结果和 Chart Settings；无保存布局时 Model/Layer 默认右上/右下。
- 单图设置的 11 次重建经用户批准限定修正为 1 次，另一张图零重建；隐藏 Graph/Causes Strip 页面不随当前页重建。八向缩放复测中，resize_one 为 23.286 ms / 128942 次分配 / 1 次序列重建，undo 恢复原尺寸和位置；同一轮 Points/Causes Strip 设置仍各 1 次重建。最终 Release 与 Debug `all-test-targets` 和 CTest 各 47/47 通过，Release `zhichangsim` 主程序构建成功，603 条翻译零 unfinished。
- NEWS、设计和 profile 已同步；实现代码尚未提交、合并或推送，停止等待用户审核。

- 最终界面复审完成：Chart 不显示公式编辑器且设置位于显示属性上方，标题无分隔线，空 Graph 有默认 X/Y 轴，变量空白/合法/未知输入路径完整。仅单选显示八向空心句柄，多选禁用；对边/对角固定，尺寸与位置原子 undo，所有可移动图元的移动/复制/缩放光标通过专项断言。Chart 专项 12/12，最终 Release/Debug CTest 各 47/47，602 条翻译零 unfinished；本批修订未提交。

- 图表复审：Graph X 轴时间范围取 Run 设置并集或当前 Simulation Settings，不依赖变量样本；Proxy 右/下边距与左侧一致，图例下方多余空白收紧。任何被接受的正常关闭（包括 Discard）都删除异常恢复副本，Cancel/保存失败仍保留。
- 手柄命中自审修复：旧 `shape()` 仅含图本体，导致手柄朝外半边不响应；后续最终方案已由独立子手柄重构取代，不再采用选择相关 shape。

- 手柄命中问题经整体 Qt Scene 复审后，决定放弃选择相关 shape 和 pending/hover 回退，改为八个独立子 Item；目标、所有权和验收见 `docs/history/2026-12-11-chart-resize-handles-done.md`，参考 Qt Creator QML Designer 与 resizer-item 的 Controller/Handle 分工，但不引入第三方依赖。

- 时间/边距/会话复审验收：空 Graph X 轴使用当前 INITIAL/FINAL TIME，缺失变量时使用 Run 设置；Proxy 右/下边距与左侧一致。Cancel 关闭保留 recovery.qds，Discard 和无修改正常关闭均删除。专项通过，最终 Release/Debug CTest 各 47/47，602 条翻译零 unfinished；本批修订未提交。

- Chart 创建工具复审：按钮固定于 Loop 后，激活只显示半透明预览，点击画布才提交并可持续添加；Graph/QChart 背景使用不透明 Base。Remove from View 使用独立框内减号图标，Delete from Model 保留红色垃圾桶。

- 创建工具/背景/菜单验收：AddChart 预览、点击放置、连续添加、Select 退出及 Loop 后顺序通过；ChartItem/CanvasChartWidget/QChart plot area 均使用不透明 Base。Canvas 不进入 Simulation 菜单，菜单顺序和“敏感性分析”术语固定；Remove/Delete 图标不同。Chart 专项 13/13，Release/Debug CTest 各 47/47，603 条翻译零 unfinished；本批修订未提交。

- 用户明确继续分析对话框迁移：Run results Dock 直接改为一个非模态 RunResultsDialog，保留原 Graph/Data/Causes/Compare 标签和 Run 控件，不新增 Chart 图例；Panels 移除 Run results，关闭仅隐藏并保留状态。无“模型分析”面板。

- Run results 非模态迁移验收：同一 QDialog 复用 Graph/Data/Causes/Compare 和 Run 控件，关闭重开保留状态，运行自动显示，Panels 不含 Run results。原 Dock 布局场景改用 Constants；profile-recovery-layout 100 次中心误差 1.859、结果对话框始终可见。最终 Release/Debug CTest 各 47/47，603 条翻译零 unfinished；本批修订未提交。

- 画布 Chart、后续界面修订和非模态 Run results 已由用户批准提交、合并并推送；合并提交 `f528ce1`，master 工作区干净，`feature/canvas-charts` 已删除。下一项在 `feature/live-simulation` 启动，先评审 6A 设计，未写生产代码或测试。

- 用户确认功能命名为“实时仿真 / Live simulation”，不是交互工作区；6A 设计定稿并授权实施。内部统一 Live Run、liveSimulationAction、liveRunReady、setLiveSimulationEnabled，实时指 latest-wins 软实时，不承诺硬实时帧率。6B Slider Group 不在本批范围。

## 14. 实时仿真实施记录

- SimulationController 复用不可变 Plan、Literal 快照、QThread Worker、协作取消和 generation；新增 Live 任务类型、固定会话种子、临时 Live Run 与 SnapshotN 提升。显式任务可抢占 Live，Live 不进入 RunCatalog、不改 lastRun；快照通过既有 RunCatalog/qdsrun 路径保存，不改 Document 或撤销栈。
- MainWindow 新增 Live simulation/Take snapshot；Canvas Chart 每图独立 Live 勾选、固定区分色和虚线，非活动 View 没有持续重绘。TimeSeriesChartWidget 新增保留用户视图的更新入口，Causes Strip 结构不变时复用子图。Table 只在 Live 会话内临时使用 Live Run，关闭恢复命名 Run。
- VariableItem 将输入颜色和数值行纳入同一几何/命中/刷新路径；DocumentController 对进入、离开 Scalar Literal 及 Literal 值变化发送 diagramUpdated。专项发现初始空公式转 Literal 未刷新后，修正为双向转换覆盖，保留撤销/重做断言。
- `TestLiveSimulation` 12 项通过：会话/快照及 qdsrun 卸载重载、latest-wins、随机种子、显式任务隔离、编译失败恢复、显式取消后继续会话、运行中 reset/析构、真实 MainWindow/Table、双 Chart 独立显隐与视口、View 恢复、Literal 颜色和未选中 Slider 更新。既有 Canvas Chart 13 项通过，Literal 通知旧断言改为直接验证 Item 值。
- `profile-live-simulation 30 2000` 四轮完成，原始数据见 `docs/profile/live-simulation.md`。单图串行约 21.5–22.0 ms/次、P95 约 23.1–24.9 ms，无图 Controller 约 0.75–0.81 ms/次；每次只编译一次，串行每次只重建活动图一次，突发 30 次只发布/绘制最终一次。没有计数证据支持本阶段继续优化。
- 初版 profile 的计数回调引用已销毁局部状态，Release 突发阶段出现悬空写；栈定位后改为局部 QObject context，修正后四轮通过，未修改生产代码规避测量工具问题。
- 606 条中文翻译全部完成，无 unfinished。首次实现最终 Release 与 Debug 的 `all-test-targets` 均构建成功，CTest 各 48/48 通过；Release 首轮两处旧断言（Literal 矩形尺寸、Simulation 菜单顺序）已按定稿语义更新并复跑全量。
- 用户评审修正：Live 会话全程禁止解锁；已选 Literal 收到 updated 时必须重同步 Slider，覆盖选中期间首次设置 Range 的路径；全局 Lock 仍允许 Chart Settings 改变量/类型/样式，Layer Locked 不放开；Canvas Chart 创建始终空绑定，不再继承 Workbench 或当前选择。先更新 `live-simulation.md`、`canvas-charts.md`、`simulation-ui.md` 和工作区设计，再修改实现与测试。
- 评审修正复测：Live 专项 12 项和 Canvas Chart 14 项通过，新增选中期间首次 Range、Live 解锁拒绝、真实右键改绑和空图创建断言。Canvas profile 发现空 Live 状态导致改名/View 恢复每图 2 次重建，增加相同指针与可见状态短路后均降为 1 次，分配约减半；Live profile 仍保持串行每次 1 次、编译 1 次和突发只发布最终值。数据已写入对应 profile 文档。
- 评审修正最终 Release 与 Debug 的 `all-test-targets` 均构建成功，CTest 各 48/48 通过；606 条翻译零 unfinished，`git diff --check` 通过。仍未提交、合并或推送，不进入 6B，停止等待用户审核。
- 用户用 `R:/WFINV.mdl` 复测发现无显式 Range 的 Literal 均无 Slider。追溯确认 `13ff1a5` 将旧版临时默认范围改成 Range 显示门禁；本次恢复展示层默认范围，Document 仍不持久化默认值，并在一次拖动手势中固定范围。正式 WFINV 场景验证 productivity 为 0…2、inventory coverage 为 0…6，真实拖到最大值后仍无持久 Range。默认范围与 Live 专项通过，随后 Release/Debug 全量再次各 48/48；高负载 profile 的计数和 checksum 不变，原始耗时已保留。
- 用户复测 Run results 空白后，Graph/Data/Causes 统一改接当前 Live，关闭恢复命名 Run；左侧列表新增置顶、勾选且不可取消的临时 Live，不进入 Combo/RunCatalog，Compare 以 Live 为 newer、最新命名为 older。专项验证 Snapshot1=2、Live=4、Difference=2。Profile 发现隐藏结果对话框重复重建，增加精确 deferred 标记后单图串行由 30.204 降至 16.736 ms/次；普通命名 Run 不增加 show 刷新，tooltip 回归恢复。最终 Release/Debug 全量各 48/48，未提交。
- 6A 及后续 Range/RunPresentation 修正均已审核、合并并推送。用户明确授权开始 6B，并取消“每 View 至多一个 Slider Group”：同 View 可创建任意多个面板，同一 Literal 可跨面板重复。最终布局经逐行评审为无标题、无滚动条、4px 外边距和 2px 行距，每个变量只显示名称/当前值与一行 Slider；非 Slider 区域统一拖动面板。配置对话框用勾选列表决定显示变量，右键复用公共菜单。为避免复制 ChartItem 几何，6B 同时提取共享 CanvasWidgetItem；详细目标见 `docs/design/slider-groups.md` 和 `docs/history/2026-12-12-slider-groups-done.md`。
- 6B 已完成实现、专项测试和前台 profile：同 View 多面板、紧凑两行控件、勾选配置、QDS/undo/复制/级联、多实例同步、Layer/Lock 和 Constants Dock 删除均验证。最终 Release/Debug CTest 各 49/49，606 条翻译零 unfinished。用户已授权提交、合并和推送，本阶段完成。

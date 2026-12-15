# 多 View 核心与管理详细设计

状态：多 View 核心与 4.1 Add to View 集合/Cloud 例外改造已实现并完成测试与 profile，等待用户审核。总目标与交互见 [可视化工作区、Run 管理与多 View 设计](visualization-workspace.md)；授权范围见 [可视化工作区重构计划](../history/2026-12-10-visualization-workspace.md)。本版取消隐式 Default View 兼容入口，并重新划分语义对象与投影记录。

## 1. 当前问题与迁移原则

当前 `Document::diagram()` 返回唯一 DiagramDefinition，被布局、投影、Layer、I/O、Scene 和分析共同使用。多 View 下保留它并隐式指向 Default View，会让调用方依赖隐藏上下文，无法判断实际操作哪个 View，因此必须删除，而不是与 `view(ViewId)` 并存。

当前 ElementSnapshot 同时携带语义、位置、Route、字体、LayerId 和 projected，也无法无歧义表达“一个语义对象在多个 View 中的投影”。迁移时一并划分语义对象记录和投影记录，不通过默认 ViewId、额外布尔或重载保留旧模型。

## 2. 唯一权威模型

- `ViewId = quint64`，独立于 EntityId/LayerId；初始 View 的 ID 为 1，但所有调用仍必须显式传递。
- 现有 DiagramDefinition 重命名为 ViewDefinition；Document 持有有序 ViewDefinition 集合。公开查询只有 `views()` 和 `view(ViewId)`，没有 `diagram()`、`defaultView()` 或活动 View 隐式状态。
- Document 同时拥有全局语义对象、共享 Cloud/Connector 定义和 View 私有对象；ViewDefinition 只拥有投影、布局、Layer 和顺序元数据。
- 投影键为 `(ViewId, EntityId)`。模型实体、Cloud、Connector 可以有零个或多个投影；Comment/LoopIdentifier 等 View 私有对象恰有一个所属 View。Connector 端点只允许 ModelElement（包括 Flow），不允许 Comment/LoopIdentifier，因此共享 Connector 不依赖任何 View 私有对象。
- DocumentController 持有活动 ViewId；Document 不知道 UI 当前 View。活动 View 切换不修改语义、不推进 modelDefinitionRevision/planRevision。

## 3. 权威对象、投影状态与快照

Document 拥有的 ModelElement/ViewElement 是真实权威对象；ViewDefinition 拥有的 `ViewProjection` 是某元素在该 View 中的真实投影状态，也不是 QGraphicsItem。快照只是两者的值副本，不反向拥有 Document。

```cpp
struct ViewProjection {
    Vec2 position;
    Route route;
    FontStyle font;
    LayerId layerId = 0;
};

struct ElementViewSnapshot {
    ViewId viewId = 0;
    EntityId elementId = 0;
    ViewProjection projection;
};
```

`ElementSnapshot` 只保存真实元素的定义：kind、名称、公式、单位、Data/Lookup、FlowEndpoints、Connector from/to/Polarity/Delay、Comment 内容、Loop 类型/名称/序号等，不包含 ViewId 或布局。

`ElementViewSnapshot` 明确表示“一个元素在一个 View 中的投影快照”，通过组合 ViewProjection 复用同一布局结构。它不是 View 私有对象定义的快照：Comment/LoopIdentifier 的内容仍在 ElementSnapshot，其位置和 Layer 才在 ElementViewSnapshot。

- ViewProjection 必须具有有效 LayerId；ElementViewSnapshot 必须同时具有非零 ViewId、EntityId，不存在隐式 Default View。
- 模型实体/共享定义没有投影时，只存在真实 DocumentElement 对象及按需捕获的 ElementSnapshot，不存在 ViewProjection。
- ViewDefinition 提供 `isProjected(EntityId)`、`projection(EntityId)`（返回 const ViewProjection）和只读投影范围；`captureProjection(ViewId, EntityId)` 才生成 ElementViewSnapshot。

ChangeSet 使用不同记录表达不同事实：

```text
ElementChangeRecord        语义对象创建/删除、共享定义修改；before/after 为 ElementSnapshot
ElementViewChangeRecord   一个 (ViewId, EntityId) 投影的创建/删除/布局/Layer 变化；before/after 为 ElementViewSnapshot
LayerChangeRecord        所属 View 中一个 Layer 的定义/顺序变化
ViewChangeRecord         View 元数据、创建/复制/删除和顺序变化
```

- 语义 rename/equation/unit：一个 ElementChangeRecord，所有 View 的已有投影收到同一更新。
- 移动/Route/Layer 归属：只产生目标 ElementViewChangeRecord。
- Add/Remove projection：只增删目标 ElementViewChangeRecord；Remove 不修改 ElementSnapshot。撤销“补入已有 Connector 投影”时，如果该 Connector 在命令前已作为无投影共享定义存在，恢复这个定义而不是把它当新建对象级联删除。
- 新建带投影的模型对象：一个 ElementChangeRecord + 一个 ElementViewChangeRecord，原子提交。
- Delete from Model：一个语义删除记录及所有 View 的 ElementViewChangeRecord；undo 完整恢复。
- 每条记录都显式携带 ViewId（语义记录不需要时不伪造 ViewId），apply 不再猜测默认 View。

## 4. Document API 与操作语义

- 查询：`views()`、`view(ViewId)`、全局 `find(EntityId)`、语义 `capture(EntityId)` 返回 ElementSnapshot、`captureProjection(ViewId, EntityId)` 返回 ElementViewSnapshot。
- 创建：`createVariable(ViewId, kind, position)` 等显式目标 View；无投影语义对象只能通过受控语义构建/I/O 接口建立，不能用 ViewId 0 假装画布创建。
- 投影：普通编辑使用 `addProjection(ViewId, EntityId, const ViewProjection &)`；undo/I/O 通过受控 `applyProjection(const ElementViewSnapshot &)` 恢复完整身份。`removeProjection(ViewId, EntityId)` 和 `projectionCascade(ViewId, ids)` 同样显式指定 View。
- Add to View（原 Copy to View）：Controller 显式接收目标 ViewId 和完整选择；共享定义只新增目标投影，View 私有定义在目标克隆，全部使用目标活动 Layer 并复制源布局。一个 ChangeSet 原子提交，失败回滚；不切换活动 View、不修改剪贴板或编译修订。详细集合与 Cloud 例外见 4.1。
- 布局/Layer：全部接受显式 ViewId；不存在“省略 ViewId 即 Default”的重载。
- Connector 最后投影删除时移除共享 ElementSnapshot；其它 View 仍有投影时保留定义。ModelElement/Cloud 无投影仍保留语义。
- Delete from Model 按 EntityId 全局级联所有 View；Layer Locked 只限制所属 View 的局部发起路径。

### 4.1 Add to View 的选择集合与 Cloud 例外

**Add to View** 取代 **Copy to View**，避免把共享定义的新增投影误称为模型复制。用户可见语义为：ModelElement/Cloud/Connector 复用共享定义和原 EntityId；Comment/LoopIdentifier/Chart/画布 Slider 面板在目标 View 克隆新 EntityId。操作不切换活动 View，不经过剪贴板，不产生新模型变量，不推进 simulation/compilation revision。

默认集合严格等于用户在源 View 的完整选择，不自动加入 Connector、额外 Flow、Stock、公式依赖或其它未选元素。多选框遵循相交即选中：未选中的连接线就是不复制。唯一例外是选中 Flow 所需的 Cloud 端点，按以下规则自动补充；Stock 端点绝不自动补充。

空选择、目标 View 等于源 View、目标 ViewId 不存在或选择含失效 EntityId 时无效果/拒绝，不产生提示、记录或部分结果；目标菜单本身不列源 View。选择项必须实际投影于源 View，程序接口收到未投影 ID 同样拒绝，不静默丢弃。选择中的重复 ID 先去重。预检先跳过目标已存在的共享投影，再只为实际需要新增的关系校验端点：已存在的 Flow/Connector 即使位于隐藏层也不重新校验、不自动补 Cloud 或取消隐藏。全部共享项已存在且没有私有对象需要克隆时返回无变化成功，不增加 undo，也不要求目标活动层可创建。

所有新投影使用目标 View 当前活动 Layer，该层必须 Visible 且未 Locked。源投影可见性、Selectable 或 Locked 不阻止只读复制。目标中已存在的共享投影保持原位置、Route、字体、Layer 和显隐状态，不重复添加或取消隐藏；View 私有对象仍按显式复制请求创建新副本。需要新增投影而目标活动 Layer 隐藏/锁定时整个操作拒绝。确认框打开期间 Document、目标活动 Layer 或相关投影发生变化时，接受确认必须重新执行完整预检；失效则拒绝且不修改任何状态。

非 Cloud 端点必须满足以下之一，否则整个 Add to View 在预检阶段拒绝：

1. 端点尚未在目标 View 投影，但包含在同一完整选择中，会在同一命令内先添加到可见且未锁定的目标活动层；
2. 端点已在目标 View 投影且可见。可见但 Locked 允许只读使用，不移动或修改。

端点已在目标 View 时必须先按第 2 项判定；同一选择包含该端点不会把已有隐藏投影变成可用端点。非 Cloud 端点已投影但隐藏不算满足关系条件。Flow 与 Connector 都遵循该规则；不跳过失败关系后复制其余元素，而是预检一次列出所有缺失/隐藏端点并整体回滚。

Cloud 端点规则：

- Cloud 已包含在选择中：作为显式选择复制，无需额外提示。
- Cloud 未选择但已在目标 View 投影：无论可见、隐藏或 Locked 都直接满足条件，保持原状态，不提示、不取消隐藏。
- Cloud 未投影：自动复用同一个 Cloud 定义建立投影，不新建 Cloud 语义对象。Add to View 优先复制源 View 中该 Cloud 的位置、字体和 Layer 之外的布局信息，Layer 仍取目标活动层。
- Cloud 自动补充失败或任一其它必需条件失败：整个操作回滚，不留下 Cloud 或其它部分结果。

是否提示取决于用户是否显式选择了 Flow 的非 Cloud 端点：

| 选择情况 | 缺失且未选的 Cloud |
| --- | --- |
| 只选择 Flow；其非 Cloud 端点已在目标 View | 自动加入，无需提示。 |
| 同时选择 Flow 和其非 Cloud 端点 | 执行前提示用户确认额外 Cloud。 |
| Cloud 也已选择或目标已有投影 | 无额外提示。 |
| 选择中包含无关节点，但未选择该 Flow 的非 Cloud 端点 | 仍按“只选择 Flow”处理，不提示。 |
| 多条 Flow 混合上述情况 | 每条 Flow 独立判断；至少一条需要确认时只显示一个合并确认框，列出本次全部自动 Cloud。 |

确认后所有选中对象和自动 Cloud 一次原子提交，一个 undo 组；Cancel 不修改 Document。确认框只在实际存在需要确认的自动 Cloud 时出现，不对普通 Add to View 增加固定确认。Cloud 自动补充不递归引入任何 Connector 或其它元素。

几何与顺序：共享定义复制源投影的位置、Route 和字体；私有对象保持既有目标克隆规则。执行按节点/Cloud、Flow、Connector 的顺序建立投影，选择中的重复项去重。目标已有投影只作为端点使用，不改布局。失败回滚与成功 undo 只撤销本命令产生的记录，不删除命令前已有定义。混合选择中的私有对象同样参与原子性：任何必需关系失败时不得留下私有克隆。

实现使用一个无副作用的 ProjectionAdditionPlan 预检值对象统一表达请求 ID、目标已有项、实际新增项、自动 Cloud、诊断和是否需要确认。Model 面板拖放、Flow Show 与 Add to View 分别提供单节点/Show/完整选择输入及布局来源，但不得各自维护一套端点与集合扩张条件。预检通过且用户确认后才建立 ChangeSet；应用时再次校验并整体回滚，不在遍历中临时决定额外元素。

测试必须覆盖完整操作矩阵：节点单选/多选、共享/私有混合选择、空/重复/非法选择、目标已存在可见/隐藏/Locked、源隐藏/Locked、目标活动层三种状态、Flow 的 Stock×Cloud 端点矩阵、仅 Flow 与 Flow+Stock 的提示差异、多 Flow 合并提示、Connector 端点已选/目标可见/隐藏/缺失、私有对象克隆、Cancel、确认期间状态变化、失败原子性、undo/redo 和无自动 Connector。每个成功场景断言最终投影 ID 集合严格等于“选择缺失部分 + 允许的 Cloud”，每个失败场景断言 Document、所有 View、undo 计数和修订完全不变。

全矩阵用数据驱动测试在 Controller/ProjectionAdditionPlan 层执行，真实 GUI 测试覆盖每个菜单/拖放入口及提示控件，不用慢速像素操作替代语义矩阵。Flow 拓扑按 Stock→Stock、Stock→Cloud、Cloud→Stock、Cloud→Cloud 分组；每个 Stock 端点覆盖可见未锁定、可见 Locked、隐藏、缺失，每个 Cloud 端点覆盖可见、隐藏、Locked、缺失，逐拓扑执行完整笛卡尔矩阵。Add to View 再与仅 Flow、Flow+非 Cloud 端点、Cloud 显式选择三种选择模式组合，并对需要提示的场景分别验证 Accept/Cancel。Connector 两端分别覆盖同选、目标可见未锁定、目标可见 Locked、目标隐藏、目标缺失的完整组合。另保留节点多选、私有对象混合和多 Flow 提示聚合的独立高风险场景。

## 5. View CRUD 与 undo

- New View：新 ViewId、唯一非空名称、一个独立 Default Layer，无投影。
- Duplicate View：新 ViewId/LayerId；模型、Cloud、Connector 只复制 ElementViewSnapshot，Comment/LoopIdentifier 等 View 私有对象创建新 ElementSnapshot 和 ElementViewSnapshot。共享语义不复制。Controller 在切换活动 View 前发出 source/copy ViewId 通知，MainWindow 同步复制源 Workspace 的 zoom/center/scroll；选择集合不复制。
- Rename View：只改名称，ViewId 不变；名称 trim 后非空并在 Document 内大小写不敏感唯一。
- Delete View：最后一个 View 不可删除；删除其中投影和 View 私有对象，不删除全局模型或 Run。
- Tab 拖拽排序：只改持久 View 顺序，复用 DocumentController::moveView；不再提供 Move Left/Right 菜单项。
- ViewChangeRecord 使用 ViewSnapshot 值快照记录单个 View 的元数据、Layer、投影和恢复该 View 所需的定义；其中包括 View 私有对象，以及因最后投影随 Delete View 删除而必须在 undo 时恢复的 Connector 定义。ViewSnapshot 不复制 Model、Run 或 SimulationSettings，不进入 Scene 长期状态。
- 所有 View CRUD 经 DocumentController 原子命令，支持 undo/redo。

## 6. 主窗口与 Scene 生命周期

- 中央 QTabBar + 一个 DiagramView/DiagramScene；不增加 View Dock 或独立 View 工具栏。标签末尾 `+` 新建，不显示内联 Close；双击有效标签最大化/恢复画布，双击空白和 `+` 无动作。真实 View 标签可拖拽排序，`+` 始终末尾；View 菜单与右键共享 New/Duplicate/Rename/Delete QAction，Rename 不绑定双击，不提供 Move Left/Right 菜单项。
- Ctrl+Tab/Ctrl+Shift+Tab 与标签/菜单共享 Controller 切换入口；所有 View Delete 都必须先经用户确认，最后一个 View 的所有 Delete 入口均禁用。画布最大化只保存并恢复 Dock/工具栏显隐，保留标签栏，不进入 Document/Undo；状态栏不重复 View 信息。
- 首版只保留一个活动 Scene。切换前保存旧 View 的 zoom/center/scroll 和选择；Controller 切换活动 ViewId 后 Scene 清理旧投影/AssistLayer，按目标 View 重建，再恢复目标视口和合法选择。
- 非活动 View 没有 Scene 后台重绘；分析高亮、拖动/连接预览和 Slider 在切换前清理。Worker 继续使用不可变 Plan，不依赖 Scene。documentReset 已由 Scene 完整重建时，后续 activeViewChanged 只恢复目标选择与视口，不重复重建。
- LayerPanel、ModelPanel、画布 Action 和公式定位都显式读取活动 ViewId，其它 View 不自动增加投影。右击已选中图元保留完整多选；只有右击未选中图元才替换选择。

## 7. QDS 与 Workspace

- QDS 使用统一 `<views>` 集合；`<model>` 只保存全局语义，每个 `<view>` 保存 ViewId/name、Layer、ElementViewSnapshot 和 View 私有对象。Connector 只能引用全局 ModelElement/Flow，不嵌套在 View 私有对象中。Default View 与其它 View 没有不同结构。
- 文件内 uid 读取时重新映射 EntityId/ViewId/LayerId；重复 ID、非法引用、空 View 集合、缺失初始 View、跨 View 私有对象错归均拒绝。
- 旧单视图 QDS 只在 I/O 读取边界一次性升级；运行时不保留 `diagram()` 或单/多 View 双写。
- Workspace 保存 activeViewId 和逐 View zoom/center/scroll；旧单视口在 I/O 边界升级。
- MDL/XMILE 当前导入时在 I/O 局部显式创建初始 View；导出使用活动 View，额外 View/Layer 私有语义按明确警告丢弃，不反写 hid。

## 8. 分析与仿真边界

- 公式依赖、因果树/链、单位和仿真读取唯一全局 Model，不需要 ViewId。
- Sketch Loop 分析、图面选择和定位显式接受 ViewId；切换 View 清理旧 AssistLayer。
- 图-方程一致性基于共享 Connector 定义，不逐 View 复制诊断；定位优先活动 View 中已有投影，否则选择有序 View 中第一个投影，不擅自新增。
- 不修改 SimulationRunner、Plan、Worker 或 Run 数值语义；序列化副本包含全部 View，但 Plan 只编译全局 Model。

## 9. 必须删除的旧路径

- `Document::diagram()`、任何 Default View 便捷重载，以及旧 ElementData 混合布局后所需的 projected 布尔。
- 旧 ElementData 中 position/route/font/layerId 与语义混合的 DTO 布局，统一迁移为 ElementSnapshot + ViewProjection/ElementViewSnapshot。
- Scene/Controller/Analysis 通过隐式 Default View 工作的调用点；I/O 中 Default View 与其它 View 两种写结构。
- 迁移后不保留单/多 View 双写、隐式 ViewId 或运行时兼容层。

## 10. 验收与 profile

- Core：显式 ViewId、View CRUD/undo、独立 Layer/Route/字体、语义同步、多 View Connector 投影/最后定义清理、全局删除恢复。
- Controller/Scene：活动 View 切换、Add/Remove projection、Add to View 严格选择集合与 Cloud 例外、无自动 Connector、占位关联、逐 View 选择/视口、LayerPanel 刷新和 Assist 清理。
- I/O：多 View QDS 逐字段往返、旧 QDS 升级、非法引用、Workspace 逐 View 恢复。
- Analysis：Sketch 按显式 ViewId，定位正确 View；公式/单位/仿真不受纯 View 切换影响。
- Profile：至少 5 个 View、总计 500 投影和 500 Connector，测量切换重建、Duplicate、Delete/undo、Workspace 恢复；记录图元数、通知数、分配和是否产生额外编译/Run。当前可重复命令、3000 投影负载和重复 Reset 修复结果见 [多 View profile](../profile/views.md)。
- 设计复审通过后才写测试和生产代码；完成后先 Release 后 Debug 全量回归，自审并停止，不自动进入 Run 管理。

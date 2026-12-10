# Loop 分析结果高亮与真实选择详细设计

状态：已定稿。渲染容器统一方案见 [Layer 核心模型、面板与分析投影设计](layers.md)。统一并取代 [Loop 分析详细设计](loop-analysis.md) §9 第 5–9 项的分散候选。功能只改变分析结果与画布的交互，不改变回路、极性、Connector、Layer 或持久化语义。

## 1. 交互协议

结果树顶层是回路，子项是边，不设置变量节点。

| 操作 | 回路顶层 | 边子项 |
| --- | --- | --- |
| 普通单击 | 只改变列表当前行 | 只改变列表当前行 |
| 双击 | 临时高亮完整回路 | 临时高亮该边及两端节点 |
| 右键 | `Select Loop in Canvas` | `Select Link in Canvas` |

- **高亮不等于选择**：高亮使用分析专用覆盖层，保留用户原有 QGraphicsItem 选择；新的高亮替换旧高亮。
- **真实选择只包含真实、当前可见的图元**，用于后续画布操作，不包含分析投影或不可见 Item，不自动改变 Layer Visible/Selectable。
- 普通结果行切换不自动修改画布。Source、Scope、Refresh 或结果列表重建时清除旧高亮，避免显示过期回路。

## 2. 临时高亮覆盖层

- 覆盖层由 DiagramScene 拥有，使用独立 QGraphicsItem，不赋予 Document EntityId，不加入 `m_items`，不可选择、不可编辑、无右键菜单，也不参与命中、框选、空间索引、路由避障或 PNG 文档导出。
- 可见真实节点/连接只增加分析色轮廓，不修改原 Item 的选中样式、hidden 属性或公式。
- 当前不可见但存在画布投影的节点/连接，以其现有几何显示分析专用虚线覆盖层；Layer 属性和真实 Item 可见性保持不变。
- Equations 中缺少真实 Connector 的因果边，按 source/target 节点中心与 `boundaryPointToward()` 裁剪，绘制带方向的分析专用虚线箭头。不得创建 Connector、Route 或 undo 记录，不参与 Check Model、QDS/XMILE/MDL、复制粘贴或后续选择。
- 没有画布投影的节点无法画出的部分只计入提示，不凭空推断位置。
- 高亮颜色统一进入 DiagramPalette，实线/虚线同时区分“真实可见”和“隐藏/缺失投影”，不能只靠颜色区分。

## 3. 真实选择规则

### 3.1 整条回路

`Select Loop in Canvas`：

- 清空现有真实选择，然后选中路径中真实且当前可见的 Variable/Stock/Flow 图元，以及各直接链接上真实且当前可见的 Connector/Flow。
- 同一元素去重；不选择分析专用缺失连接、隐藏 Item 或没有画布投影的 ModelElement。
- 至少一个真实元素可选时执行并 `fitSelection()`；一个都没有时不清空用户原选择，并提示原因。
- 提示实际选中数量，以及因隐藏或缺少投影而未选中的数量，不自动反隐藏。

### 3.2 单条边

`Select Link in Canvas`：

- 目标是一组：真实边 + 两端真实节点。只有边及两端节点都真实且当前可见时菜单项才启用。
- 缺失连接、任一端点隐藏或缺少投影、边被隐藏时菜单项禁用，并在结果区说明原因；不得只选源变量来冒充完整链接选择。
- 执行时清空原选择，选中该边和两端节点并适应其联合区域。

## 4. 对话框与 Scene 职责

- LoopAnalysisDialog 持有 `QPointer<DocumentController>` 和只读 `QPointer<DiagramScene>`。Scene 只用于查询真实 Item/可见性和发出交互请求，Controller 销毁、Scene 销毁或文档替换后相关动作安全禁用。
- Dialog 负责结果行、右键菜单、菜单项可用性和状态提示；MainWindow 负责将请求转发给 Scene/View，不把 Document 编辑逻辑放进 Dialog。
- DiagramScene 新增封闭的高亮覆盖层管理入口：设置当前回路/链接、清除高亮、返回高亮计数；真实选择仍使用现有 `item(id)`、`isVisible()` 和选择 API。
- MainWindow 在文档替换、关闭对话框、Scene 销毁和结果刷新时清除覆盖层。普通模型编辑若尚未 Refresh，保留结果快照但清除高亮，避免过期投影；不得用旧结果自动重建。
- 文档的 Layer 属性、对象 Layer 归属或位置改变时，真实选择菜单可用性重新计算；高亮是否保留到下一次 Refresh 必须按上一条清除规则处理。

## 5. 生命周期与边界

- 高亮不是 Document 状态，不进撤销栈、会话恢复或文件，不影响 dirty。
- 缺失连接只服务当前分析，不代表用户实际连线；后续若手动创建 Connector，必须先 Refresh 再按真实图元处理。
- 隐藏元素只在覆盖层中显示，不进入真实选择；真正的反隐藏必须由独立、显式操作提供，不在本功能实现。
- 不改变 Loop Identifier、显示序号、Layer、现有选择工具、复制/移动/删除命令或 Sketch/Equations 数据源。

## 6. 测试与 profile

- 结果树：普通单击无副作用；顶层/边双击分别产生完整回路和单边高亮；右键菜单文本与启用条件正确。
- 高亮：保留原选择、真实/缺失/隐藏投影、方向、替换和清理；不进入 `selectedElementIds()`、`m_items`、Document、undo 或 Check Model。
- 真实选择：整环去重、单边=边+两端节点、缺失/隐藏禁用、空选择保护、fitSelection 和数量提示。
- 生命周期：Refresh、Source/Scope 切换、Layer 属性/归属修改、普通编辑、文档替换、关闭对话框及不同销毁顺序均无悬挂覆盖层。
- Profile：500 元素回路与 500 条分析边，测量高亮创建/替换/清理和真实选择，记录图元数、缺失投影数与重复分配；不重复构建回路或修改 Document。
- 完成后先 Release 后 Debug 全量回归，同步 NEWS、相关设计和 profile 索引。

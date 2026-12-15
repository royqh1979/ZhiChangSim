# CLD Connector 标注详细设计

状态：已定稿。功能定位与语义边界见 [模型分析与验证工具设计](model-analysis.md) §3；本文档是 CLD 功能"Connector 极性与 Delay 记号"的可实施设计。Loop Identifier 是独立功能，不在本文范围。多 View 目标中 Connector 使用共享定义与逐 View 投影：from/to、Polarity、Delay 共享，Route/Layer 局部；重画同向已有 Connector 会更新共享 Polarity 并保留 Delay，详见 [可视化工作区、Run 管理与多 View 设计](visualization-workspace.md)。

## 1. 范围

- Connector 增加两个正交标注属性：**polarity**（无/+/−）和 **delay**（无/有）。
- 创建：Arrow 工具改为下拉组（Connector / Connector+ / Connector−），创建命令携带 polarity；Delay 创建时不标。
- 编辑：Connector 右键菜单增加 Polarity 子菜单（+/−/无）和 Delay checkable 项。
- 渲染：ArrowItem 绘制极性符号和 Delay 双线记号。
- 持久化：QDS 保存两个属性；XMILE 映射 polarity。

不做：Delay 记号的创建期设置、Loop Identifier、图-方程一致性检查、标注与 DELAY 函数计算的交叉校验（后者是一致性检查功能的候选规则）。

## 2. Core 变化

- `Connector`（core/Diagram.h）新增只读访问器 `polarity()` / `hasDelayMark()`，私有 setter 由 Document 持有（沿用现有 friend 模式）。
- 新增枚举 `ConnectorPolarity { None, Positive, Negative }`；delay 用 bool。
- `ElementSnapshot`（core/Document.h:20）增加 `ConnectorPolarity polarity` 与 `bool delayMark` 字段并纳入 `operator==`；`capture()`/restore 自动覆盖，撤销/重做、复制粘贴不增加新代码路径。
- `Document` 新增 `bool setConnectorAnnotations(EntityId, ConnectorPolarity, bool delayMark)`：校验目标是普通因果 Connector；Comment/LoopIdentifier 不能作为 Connector 端点，值不变返回 false。
- `DocumentController` 新增同签名命令入口，沿用 capture before → mutate → capture after → pushChanges 模式；`createConnector(from, to, polarity = None)` 在创建命令内直接带极性，保证"创建+标注"一步撤销。
- 变更分类：`polarity`/`delayMark` 属于画布渲染状态，加入 `diagramUpdated` 权威分类（同步更新 sfd-item-architecture.md §6.2 的分类清单）。

## 3. 持久化

- QDS `document.xml`：`<connector>` 元素增加 `polarity`（`+`/`−`，缺省为无）和 `delay`（`true`，缺省为无）属性。开发阶段不保留旧文件兼容层；读取未知值报错。
- XMILE：`<connector>` 的 `polarity` 属性按规范映射（导出 +/−，导入识别，缺失即无）。Delay 记号在 XMILE 无对应表示：导出丢弃（在文档中记录该限制），导入不涉及。
- MDL：Arrow 记录第 7 个字段（`parts[6]`）按 ASCII 映射：`+`/`S`/`s` 为正，`−`/`O`/`0` 为负，其余为无标注；参考模型中的 `43/45/83/79/48` 均覆盖。Delay 的 MDL 位含义本功能不猜测、不映射，也不产生额外 warning；它只在原生 QDS 中完整保留。

## 4. 渲染

- `ArrowItem::paint()`：极性符号（`+`/`−` 文本）绘制在箭头头部附近的固定偏移处；Delay 记号为两条跨越路径的短平行线，绘制在路径中点。
- 符号颜色新增 `DiagramPalette` 常量，不集中到既有文字色；选中/命中状态不改变标注绘制。
- 标注参与 boundingRect/路径缓存失效：annotations 变化经 `diagramUpdated` 触发 Item 刷新，缓存路径不受影响（标注不依附于裁剪后路径的具体参数，按可见路径端点/中点现取）。

## 5. 交互

- **工具栏下拉组**：现有 `addToolAction` 的单一 Arrow action 替换为 QToolButton（MenuButtonPopup）+ 三个 checkable QAction（Connector/Connector+/Connector−）组成的互斥组；按钮默认 action 跟随最近选择，绘图元素不进入 Edit 菜单。DiagramScene 的 Tool 枚举保持 `Connect`，创建极性作为 Scene 的创建参数（`setCreationPolarity`），成功创建后保持当前工具与极性，可连续创建。
- **右键菜单**：`DiagramScene::contextMenuEvent` 对 ArrowItem 增加 Polarity 子菜单（三个 checkable 项，当前项勾选）和 Delay checkable 项；锁定编辑时禁用（标注是文档编辑，遵守 lock 语义）。
- Esc/右键取消当前连线并直接回到 Select，切换工具取消连线并进入新工具；极性选择不影响端点合法性和橡皮线预览。

## 6. 测试与 profile

- Core：标注读写、undo/redo、复制粘贴、非法 Comment/LoopIdentifier 端点拒绝、QDS 往返、非法值拒绝。
- IO：XMILE 导入导出 polarity；MDL `+/-`、`S/s`、`O/0` 极性映射；Delay 的 QDS 往返及 XMILE 丢弃边界。
- App：下拉组选择改变后续创建的极性、创建后保持工具、右键子菜单/checkable 修改并经 undo 恢复、锁定禁用、`diagramUpdated` 触发重绘（极性符号随命令出现/消失）、菜单勾选状态与文档一致。
- profile：纯视图增量，沿用 [Icons profile](../profile/icons.md) 类负载——构造含大量已标注 Connector（500 条）的文档，测量打开、全量重绘与标注切换的耗时，Release 前台运行并记录结论；完成后 Release 后 Debug 全量回归。

## 7. 文档同步

实现时同步：`model-analysis.md` §3 状态行、`sfd-editor.md` 工具栏条目、`sfd-item-architecture.md` §6.2 变更分类清单、`NEWS.md` 当前版本节。

# CLD Loop Identifier 详细设计

状态：已定稿。功能定位与不变量见 [模型分析与验证工具设计](model-analysis.md) §3；本文档覆盖 Loop Identifier 视图元素及 MDL 导入。Connector 极性/Delay、图-方程一致性检查和自动 Loop 分析均不在本功能范围。多 View 目标中 LoopIdentifier 改为 View 私有对象，序号的“同组”解释为所属 View 内同类型组，Duplicate View 复制序号但后续各 View 独立重排；见 [可视化工作区、Run 管理与多 View 设计](visualization-workspace.md)（待评审）。当前单视图实现的同组范围等同于整个 Document。

## 1. 范围与语义

- 新增与 Comment/Cloud 同级的纯视图元素 `LoopIdentifier`，不参与名称解析、依赖图或仿真。
- 类型为普通环标记 `L`、正反馈环 `R`、负反馈环 `B`；方向为顺时针或逆时针；用户名称可空、可多行。
- 弧形箭头中央显示类型字母加显示序号（如 `B1`），名称显示在图标下方。元素可选择、移动、删除、复制粘贴、设置 Layer 归属和字体。
- 显示序号按类型分组，从 1 开始连续编号，随元素持久化；EntityId 始终是唯一身份，序号不得用于引用。
- 新建在所属类型末尾编号；删除和修改类型后同组重排不断号。重排与引发它的操作属于同一个撤销命令，撤销/重做整体恢复。

## 2. Core 与撤销边界

- `ElementKind` 新增 `LoopIdentifier`；`LoopIdentifier` 保存 `LoopKind`、`LoopDirection`、`name` 和正整数 `serial`。
- `ElementData` 增加对应字段并纳入相等比较、`capture()`、`apply()`/`restore()` 和 `diagramChanged()`，使现有布局、Layer 归属、字体与通知路径复用同一权威数据。
- `Document::createLoopIdentifier()` 分配同组最大序号加一；`setLoopIdentifier()` 修改类型、方向或名称，并在类型变化时重排原组和新组；`remove()` 后重排原组。
- `apply()`/`restore()` 应用单条历史快照，不对其他元素隐式重排。DocumentController 在创建以外的 Loop 编辑/删除前捕获可能受影响的同组元素，操作后按实际差异生成修改记录；因此历史回放不会因应用顺序产生暂时重号或额外副作用。
- 复制粘贴通过 `createLoopIdentifier()` 进入目标文档，保留类型、方向和名称，重新分配目标组序号；不得把源序号覆盖到新元素。
- QDS 读取恢复持久化序号；文件中的同组序号必须恰好为 `1..N`，否则拒绝文档。XMILE 1.0/1.1 没有对应视图元素，导出时丢弃，不伪造为变量或 Comment。

## 3. MDL 导入映射

Vensim 将 Loop Identifier 存在 type 12 sketch 记录中，不能把所有 type 12 都当 Comment。解析器保留该记录的 shape 字段，并按以下已用参考模型验证的映射导入：

| MDL 字段 | 值 | 含义 |
| --- | --- | --- |
| shape | `4` | 顺时针环 |
| shape | `5` | 逆时针环 |
| name/image | `0` | 无中央符号，导入为 L |
| name/image | `1` | 负号，导入为 B |
| name/image | `2` | 正号，导入为 R |
| name/image | `3` | 平衡符号，导入为 B |

- 仅 shape `4/5` 且 image `0..3` 的 type 12 记录走 Loop Identifier；其余记录维持 Comment、Cloud 或 I/O 对象的既有分支。
- MDL 不保存本应用的持久化显示序号和用户名称：按 MDL object id 升序创建，同组依次从 1 编号，名称为空。`R:/WFINV.mdl` 的 `12,20,3,...,4,0,...` 必须得到一个位于对应坐标的 `B1`，且不得再产生空 Comment。
- shape/image 组合无法识别时不猜测为 Loop，维持原 Comment 导入路径并保留既有 warning 行为。
- MDL 的 width/height、颜色和图像样式本版不进入 Core；使用应用统一的 Loop 图形尺寸与配色。位置及 hid/exact 按 MDL 导入规则转换为 Layer 归属。

## 4. 渲染与交互

- 复用 `ViewObjectItem` 作为 Cloud、Comment、Loop Identifier 的共同 Item，不新增平行 Item 体系。按 Core 类型绘制弧形箭头、中央序号和下方名称；弧路径显式从弧起点开始，不绘制圆心到弧的径向连线，弧线普通/选中宽度分别为 2.2/2.8。选择态使用现有轮廓反馈，名称参与 `boundingRect()`、`shape()` 和标签区域计算。
- 绘图工具栏增加 Loop 下拉组：默认普通环标记，下拉选择 R/B；按钮默认 action 跟随最近选择，点击画布放置，成功后保持当前工具。编辑菜单不增加绘图元素项。
- 右键菜单提供类型子菜单（L/R/B）和方向子菜单（顺时针/逆时针），当前项勾选；锁定编辑时禁用。
- 双击或属性对话框编辑用户名称，中央显示序号不可直接编辑。名称编辑只修改名称，不触发重排。
- 新增 loop、loop-reinforcing、loop-balancing SVG 图标并登记资源与翻译；界面文本使用英文源字符串。

## 5. 测试与 profile

- Core：三类创建及分组编号、方向/名称/类型编辑、删除与改型后的连续重排、非法数据、capture/apply/restore、复制粘贴重编号。
- Controller：创建/编辑/删除及复制粘贴的 undo/redo，重点断言同组多个元素的序号和 EntityId 均整体恢复，通知覆盖被重排元素。
- IO：QDS 全字段往返和坏序号拒绝；MDL 的 L/R/B、两个方向、多个同组元素、`WFINV` 回归记录、普通 Comment/Cloud 不受影响。按项目规则开启 `QDS_ENABLE_XMILE_CORPUS_TESTS` 跑完整 XMILE 语料；MDL 参考样本显式验证。
- App：工具组创建、右键类型/方向、名称编辑、锁定禁用、移动/删除/复制、Layer 归属和重排后的实际 Item 文本；测试不依赖屏幕 DPI。
- Profile：沿用 icons profile 的 Release 前台负载，构造 500 个 Loop Identifier，测量文档创建、Item 同步和整组重排，记录耗时、调用次数及是否存在重复遍历；无热点证据不做额外优化。
- 完成后先 Release 后 Debug 构建 `all-test-targets` 并运行完整 `ctest --output-on-failure`，同步 NEWS 和相关设计索引。

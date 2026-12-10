# Layer 核心模型、面板与分析投影设计

状态：已实现并验收。本文是当前目标与实现语义；迁移步骤与验收记录见 [Layer 重构计划](../history/2026-12-08-scene-layers-done.md)。多 View、Chart/Slider Group 与 Run 呈现见 [可视化工作区、Run 管理与多 View 设计](visualization-workspace.md)，不在本阶段实施。

## 1. 目标与现状问题

以 View 局部 Layer 替代运行时 View Level / hideLevel / exactLevel，统一用户投影和 View 私有对象的显隐、选择与编辑约束，并让 Loop 等分析投影复用同一 Scene 绘制与叠放机制。

当前问题是：View Level 同时混合元素属性与全局过滤；Analysis 高亮又使用独立的临时图元列表。目标不是给旧体系再加字段，而是建立唯一 Layer 权威并删除旧运行时模型。

多 View 下 Layer 不负责区分不同工作台；View 负责独立构图，Layer 负责同一构图内的叠放、成组显隐、选择和编辑保护。因此不采用 Document 全局共享 Layer，也不采用“全局默认值 + View 覆盖”的混合模型。

## 2. 权威模型与身份

### 2.1 View / Diagram 拥有 Layer

```cpp
using LayerId = quint64;
struct LayerData {
    LayerId id = 0;
    QString name;
    bool visible = true;
    bool selectable = true;
    bool locked = false;
};
```

- `LayerId` 在 Document 内稳定且唯一，独立于 EntityId 和 ViewId；名称和叠放顺序都不是身份。Layer 名称去除首尾空白后必须非空，并在所属 View 内按大小写不敏感规则唯一；Default 改名也遵循同一约束。
- 每个 ViewDefinition 持有自己的有序 Layer 集合，顺序即该 View 的用户叠放顺序；重排只改变顺序，不改 ID。
- 当前单视图 Layer 迁移先把集合放入现有 DiagramDefinition，视为一个隐式 Default View；多 View 阶段再泛化为 ViewDefinition 集合，不先建立 Document 全局 Layer。
- 每个模型/Cloud 投影或 View 私有对象在所属 View 中恰好属于一个 Layer。同一模型实体在不同 View 的投影可以归入不同 Layer，不引入一个投影多 Layer 归属。
- 每个 View 自动存在一个 Default Layer，ID 在该 View 内固定，默认名为 `Default`，visible/selectable=true、locked=false。Default Layer 不可删除，可以改名和调整属性/顺序。
- 新建投影或 View 私有对象默认归入该 View 的当前活动 Layer；没有活动 Layer 时归入 Default。活动 Layer 必须 Visible 且未 Locked 才允许从画布创建，Selectable=false 不阻止创建；不满足时拒绝创建并提示用户选择其它 Layer，不静默改投 Default。复制粘贴、Duplicate View、跨文档粘贴和撤销/重做通过既有 ElementData/Controller 通道携带并重新校验 LayerId。
- 对象通过画布 `Move to Layer` 子菜单改归属；源对象 Locked 或目标 Layer Locked 时拒绝，目标隐藏不阻止显式移动。移动后按目标 Layer 的 Visible/Selectable 重新计算真实选择。

删除非 Default Layer 时由用户选择：默认把对象移动到该 View 的 Default Layer，或从当前 View 移除对象。后者只执行投影删除和必要的 Connector 存在级联，不删除模型语义、其它 View 的投影或 Run；不把提升为 Delete from Model 混作普通 Layer 删除选项。所选对象处理与 Layer 删除是一个原子 undo 命令。

### 2.2 三个 View 局部属性

- **Visible**：投影是否参与所属 View 的绘制；Visible=false 时不允许通过该画布或分析结果加入真实选择。
- **Selectable**：内部选择门禁，默认 true；真实选择条件仍为 `Visible && Selectable`。该属性保留在 Core、QDS 和 Controller 内部接口中，供导入、分析和其它内部投影使用，但不在 Layer 面板显示或提供用户切换入口。普通用户 Layer 创建和 MDL/旧 QDS 隐藏映射均保持 Selectable=true，Visible=false 本身已足以禁止显示和选择，反隐藏后无需不可见的额外状态修复。
- **Locked**：是否禁止通过所属 View 修改锁定投影或 View 私有对象。锁定不影响选中、定位或只读查看；Layer 自身的改名、排序、显隐和 Selectable 设置独立处理。

真实选择的统一条件是 `Visible && Selectable`，不得再判断 Temporary、Locked 或分析用途。RoutedItem 的整组选择要求边和两端节点在所属 View 中都满足该条件。

## 3. Layer 操作与锁边界

- 新增 Layer 分配新 LayerId，默认位于所属 View 的用户叠放顺序顶部。
- 改名、显隐、Selectable、Locked 和上下移动均通过 DocumentController 命令，支持 undo/redo。ChangeSet 使用独立 LayerChangeRecord 表达 Layer 身份、前后值和前后顺序；元素 LayerId 继续使用 ElementData，删除 Layer 与对象重归属合入同一 ChangeSet，不把 Layer 伪装成 EntityId 对象。
- 修改 Layer 顺序只影响所属 View 的绘制与命中，不影响公式依赖、仿真、路由语义或 Loop 分析图。
- 删除 Layer 支持 Move objects to Default Layer 或 Remove objects from this View 两种显式选择；Default 不允许删除。投影移除会级联移除当前 View 缺少端点的 Flow/Connector 投影，不受 Layer 边界影响；若波及其它 Locked Layer 的 Connector 投影则拒绝局部操作。隐藏 Layer 不执行存在级联。
- Locked 禁止从所属 View 移动、删除、重连、修改 Route，以及从锁定投影发起名称、公式、单位、注释或标注编辑。创建或删除其它 Layer 中独立对象不视为修改锁定对象；若操作会修改锁定对象的数据则必须拒绝。
- Model 面板的全局模型语义编辑不受某个 View 的 Layer Locked 影响；全局 Lock model 继续负责整个 Document 的编辑锁定和运行期限制。局部 Layer Locked 不得被解释为第二个全局模型锁。
- 任何已允许发起的全局模型删除（来自 Model 面板或未锁定画布投影）都不被其它 View 的 Locked 阻断，所有 View 的相关投影和连接在同一个 ChangeSet 中级联删除。
- 画布编辑统一经过带 ViewId 的 Controller/Scene Layer 门禁，不在各 Action 中重复解释 Locked；全局模型入口不伪造 ViewId 绕过真正的全局 Lock model。

## 4. Scene 渲染 Layer 与 AssistLayer

### 4.1 所有权

- ViewDefinition/DiagramDefinition 拥有用户 Layer 元数据及投影归属；对应 DiagramScene 拥有该 View 的全部渲染 Layer 和 QGraphicsItem。
- 统一渲染容器类型为 `SceneLayer`，不建立 `AnalysisLayer`/`TempLayer` 子类；辅助渲染实例命名为 `m_assistLayer`，可承载 Loop 高亮、辅助线和其它只读覆盖内容。
- 渲染 Layer 的寿命等于所属 Scene；分析内容的寿命等于当前请求/文档版本。不得让对话框拥有渲染 Layer 或保存长期裸图元指针。
- 不设置 `temporary` 字段，不在绘制、选择、编辑中增加 Temporary 分支。
- 多 View 中每个 Scene 只读取自己的 ViewId；非活动 Scene 不读写活动 View 的 Layer 或选择状态。

### 4.2 AssistLayer

- 每个 Scene 持有固定的 AssistLayer 渲染容器，内容可为空，置于该 View 的用户 Layer 之上。
- 该容器 Visible=true、Selectable=false，不参与用户 Layer 管理器、Document、undo、QDS、真实选择、路由避障或命中。
- Loop 高亮时替换内容；Refresh、Source/Scope 切换、模型编辑、文档替换、View 切换/删除或关闭对话框时按所属 View 清空内容，不销毁容器。
- 可见真实元素只绘制分析轮廓；隐藏元素和缺失连接使用分析专用虚线投影。隐藏元素不需要临时反隐藏，缺失连接仍不是 Document Connector。
- 将来其它分析可复用同类 Scene 容器；首版不引入 AssistLayerId/lease 框架，也不把分析容器显示在 Layer 面板中。

## 5. Layer 面板

- 使用三个常驻 Dock 之一的 Layer 面板，列出活动 View 的用户 Layer 叠放顺序，并明确标示所属 View；不显示 AssistLayer。
- 面板采用 Photoshop 风格紧凑列表，不使用表格、多列或表头。每行从左到右依次是直接常驻行内的 Visible、Locked 图标和 Layer 名称；图标固定在名称左侧，窄面板只裁切名称而始终保留状态入口，点击图标原位切换。Visible/Invisible、Locked/Unlocked 各使用两个不同图标，不只依赖颜色或按钮按下样式。Selectable 不显示在面板中，行内状态修改保留其内部值。Add、Delete、Rename、Move Up、Move Down 全部使用图标按钮，名称双击也可重命名。
- 面板 contents margins 和主布局间距均为 5px；行内部不添加表格单元格式留白，图标按钮保持紧凑命中区域。全部状态图标和管理按钮提供 tooltip，状态 tooltip 随 Visible/Selectable/Locked 当前值动态更新。
- 支持 Add、Delete、Rename、Visible、Selectable、Locked、Move Up/Move Down；列表允许 InternalMove 拖放排序。DnD 完成后的完整 LayerId 顺序通过 DocumentController 一次提交，一个拖拽只产生一个 undo 单元；列表不持有第二份权威顺序。
- 当前活动 Layer 决定活动 View 新建对象归属。默认选择该 View 的 Default；删除活动 Layer 后活动项切到 Default。
- 切换 View 后面板切换到新 View 的 Layer 集合，不保留一份跨 View 通用的选中 LayerId。
- 面板操作和画布/右键操作共享 DocumentController 命令，不维护第二份可写 Layer 状态。
- View Level 状态栏指示器及 View 菜单入口随旧模型移除，由 Layer 面板和对象 Layer 归属入口替代。

## 6. 持久化与导入迁移

### 6.1 QDS

- 当前单视图 QDS 在 diagram 所属区域保存 Layer 列表、各字段、顺序和对象 LayerId；多 View 阶段按 View 保存，不增加 Document 全局 Layer 列表。
- Default Layer 缺失、重复 ID、未知对象 LayerId、跨 View 错归或空集合均拒绝。
- 旧 QDS 的 hideLevel/exactLevel 只允许在 I/O 读取边界一次性升级到 Default View，升级后不再保留旧字段或双语义。

### 6.2 MDL

- MDL 的 View Level/level、hid 和 exact 仅在导入时转换为导入 View 的 Layer，不进入运行时。
- 按导入时 View Level 将 hid/exact 对象分配到导入 View 的对应 `Level N` Layer：普通 hid 的 Visible 为 `N <= importViewLevel`，exact 为 `N == importViewLevel`；Selectable 恒为 true，Visible=false 同时禁止显示和真实选择，反隐藏后自动恢复可选。未隐藏对象归入 Default。
- 只创建实际使用的 Level Layer，顺序按 N 稳定排列；映射后删除 View Level 全局状态。
- MDL/XMILE 没有统一 Layer 元数据时，导出只允许按已评审规则丢弃，不得反写出一套新的 hid 语义或维护第二套并行模型。

## 7. 必须删除的旧路径

- Document/Diagram 的 hideLevel、exactLevel、全局 View Level 及其 ElementData 字段和运行时读写入口。
- View 菜单和状态栏的 View Level 控件、Hide to Level / Only Appear on Level 菜单。
- Scene 的 elementVisible/hideLevel 专用逻辑与独立 Loop 高亮临时图元列表，统一迁移到渲染 Layer 容器。
- 不在 Core、Controller、Scene 或 I/O 保留运行时兼容层、Document 全局 Layer 或双写状态。

## 8. 测试与 profile

- Core：每个隐式/显式 View 的 Default Layer、CRUD、ID 稳定、重排、删除时移动 Default/移除投影两种选择、局部锁定门禁、复制粘贴、Duplicate View、undo/redo、QDS 完整往返和非法/跨 View LayerId。
- 投影与连接：Delete/Backspace 询问默认局部删除、局部/全局“记住选择”及恢复 Ask、Cancel 无副作用、Cut/Copy 共用模型实体剪贴板且 Cut 确认全局删除、Paste 始终克隆模型、Remove from View 保留模型、Delete from Model 全局级联、Connector 最后投影清理、跨 Layer 存在级联与 Locked 拒绝、Add to Current View 自动补已有 Connector、重画更新共享 Polarity、干净占位 Use Existing/Cancel。
- 导入：普通 hid、exact、View Level 边界、只创建使用层、旧 QDS 一次性升级；确认无运行时 View Level 或 Document 全局 Layer 残留。
- Scene：Visible/Selectable/Locked 独立语义、边和端点整组选择、z-order、Layer 删除后活动归属、View 切换和各种销毁顺序。
- LayerPanel：无表头紧凑图标行、5px 外边距/间距、Visible/Locked 双状态图标切换且 Selectable 不暴露、图标管理按钮、双击改名、真实 DnD 顺序与单次 undo/redo；Document 顺序始终是唯一权威。
- 锁边界：锁定 View 内禁止编辑；Model 面板全局语义编辑与全局 Lock model 按各自范围工作；全局删除不被局部锁截断。
- AssistLayer：高亮/选中分离、隐藏与缺失投影、PNG 排除、View/文档清理、无临时字段和二次释放。
- Profile：100 个 Layer、500 个对象和 500 条分析边，测量显隐切换、重排、真实选择、高亮替换/清理和 View 切换；记录命令数、图元数和重复分配，不重复构建回路或 Document。
- 完成后先 Release 后 Debug 全量回归，更新 NEWS、相关设计和 profile 索引。

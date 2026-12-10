# Layer 核心模型重构计划

创建时间：2026-12-08 14:46:53 +0800

状态：已完成并经用户验收。基础实现提交 `8345b07`，紧凑面板复审提交 `0e313ea`；Selectable 最终保留为 Core/QDS/Controller 内部属性，Layer 行只显示左置 Visible/Locked 图标和名称，MDL/旧 QDS 用户 Layer 默认 Selectable=true。最终 Release、Debug 全量回归均 39/39 通过，Layer/AssistLayer/紧凑面板 profile 通过，205 个按钮数稳定。

## 1. 目标

用 Layer 统一用户图元的显隐、Selectable、Locked 和叠放顺序，替代运行时 View Level；同时让 Loop 分析投影复用 Scene 渲染 Layer，消除独立临时图元体系。

## 2. 范围与权威边界

- 当前 DiagramDefinition（未来 ViewDefinition）：所属 View 的用户 Layer 唯一权威，保存 ID、名称、属性、顺序和投影/View 私有对象归属；Document 只做聚合和全局身份校验，不持有跨 View 共享 Layer。
- DocumentController：Layer 与对象编辑的唯一命令入口，负责 undo/redo、View 局部锁定门禁和全局 Lock model 边界。
- DiagramScene：所有渲染 Layer 和 QGraphicsItem 的唯一所有者，负责可见性、选择和 z-order。
- AssistLayer：Scene 长期持有的只读容器，只保存当前分析内容，不进入管理器、Document 或持久化；统一使用 `SceneLayer` 类型，不建立专门子类，实例命名为 `m_assistLayer`。
- View Level 仅保留为旧 QDS/MDL 的导入映射，不作为运行时状态。

目标细节以 `docs/design/layers.md` 为准。

## 3. 非目标

- 不支持元素多 Layer 归属、嵌套 Layer、Layer 组或按类型自动分层。
- 不引入 Temporary 字段、AssistLayerId/lease 框架或分析专用持久化。
- 不把 AssistLayer 放进管理器，不让锁定对象从所属 View 发起编辑，不自动反隐藏。
- 不实现多 View、Chart/Slider Group 或 Run 工作区；但 Layer 必须直接归入当前 DiagramDefinition，Locked 采用 View 局部语义，为后续多 View 保留正确归属。
- 不采用 Document 全局共享 Layer 或“全局默认值 + View 覆盖”的混合模型。
- 不承诺 MDL/XMILE 无损导出 Layer，不保留运行时旧接口或双写状态。
- 不顺带实现行为阈值、局部分析、常量折叠或从结果创建 Loop Identifier。

### 3.1 实施授权门禁

- 运行时 View Level 相关功能彻底废弃：不保留或新增 hideLevel/exactLevel 运行时字段、全局 View Level、Hide to Level / Only Appear on Level、状态栏控制或双写兼容层。
- MDL 的 level/hid/exact 仅在导入时转换为所属 View 的 Layer；旧 QDS 隐藏字段只在 I/O 读取边界一次性升级。转换完成后不进入运行时，也不反向导出 View Level。
- 本设计和计划不构成代码修改授权。任何 Document、I/O、Simulation、Analysis 相关实现、接口、格式或语义修改，都必须在动手前取得用户明确同意；未经同意只能阅读、分析和提出方案。
- 实施严格限于用户当次批准的功能、文件和语义边界。发现需要扩大范围、修改额外套件或触及上述子系统时立即停止，说明原因、受影响位置和替代方案，等待用户决定；不得以临时补丁、兼容层或“顺手改造”绕过授权。

本次第一阶段授权范围：Document/Diagram、DocumentController、QDS/MDL I/O、DiagramScene、Loop AssistLayer 投影及对应测试和 Layer profile。为落实已评审的 Layer 删除语义，本阶段同时建立单隐式 View 的投影成员关系、Delete/Backspace 删除方式与应用级偏好、统一模型实体 Cut/Copy/Paste、Remove from View / Delete from Model 分离、Model 面板 Add to Current View、已有 Connector 自动补投影/重画更新极性和干净占位关联确认；Connector 使用共享定义与逐 View 投影。明确不修改 Simulation 数值语义，不实现多 View 标签页、Chart、Slider Group、Run 管理器或其它可视化阶段。

## 4. 迁移步骤

1. **评审目标模型**：确认 View/Diagram 归属、Layer 属性、删除重归属、局部锁定与全局 Lock model 边界、MDL 映射和 AssistLayer 生命周期。
2. **Core 垂直迁移**：建立 LayerData/LayerId、当前 DiagramDefinition 有序集合、投影成员关系与对象归属，分离投影/模型删除并迁移 Connector 共享定义语义，迁移 Controller 命令、复制粘贴、undo/redo 和 QDS；删除旧字段，不保留双写或 Document 全局 Layer。
3. **Scene 与面板**：以 Scene 渲染 Layer 统一 Visible/Selectable/z-order，增加 Layer Dock 和编辑门禁，移除 View Level 菜单与状态栏入口。
4. **AssistLayer 迁移**：把 Loop 高亮覆盖层纳入 Scene 固定容器，保持真实选择条件、PNG 排除和文档重置清理。
5. **导入迁移**：实现旧 QDS 一次性升级和 MDL hid/exact 映射，验证没有运行时 View Level 残留。
6. **测试与 profile**：完成 Core/App/I/O 专项、500 元素 Layer/Analysis profile、Release 后 Debug 全量回归和自我审核。
7. **审核后收尾**：更新 NEWS、设计和 history；只有明确授权才提交、合并或推送。计划完成改 `-done`，放弃改 `-abandon` 并同步引用。

## 5. 不变量与验收边界

- 每个可显示对象恰好一个属于当前 View 的有效 LayerId；Default 不可删除，删除 Layer 按用户选择移动 Default 或移除当前投影，模型删除不混入 Layer 删除。
- Remove from View 只移除投影并按端点完整性级联，Delete from Model 经确认全局级联；Connector 共享定义、逐 View 投影，自动补入不复制定义。
- LayerId 不随改名或重排改变；真实选择只由 Visible && Selectable 决定，Layer Locked 只阻止从所属 View 发起编辑，Lock model 负责全局编辑锁。
- Scene 是全部渲染 Layer 和图元的唯一所有者，AssistLayer 内容可空且不会二次释放。
- 旧 View Level 在运行时无残留；QDS 保存完整 Layer，MDL 映射只在导入边界发生。
- 现有合法编辑、仿真、Loop 分析和文档场景不得因迁移被丢弃；旧 hide 测试转换为等价 Layer 场景并保留边界覆盖。

## 6. 审核重点

- Layer 删除、复制粘贴和跨文档 ID 归属是否始终一致。
- Locked 的修改范围与 Connector 跨 Layer 操作是否被统一门禁覆盖。
- Scene/Document 销毁顺序、分析内容清理和 QGraphicsItem 生命周期是否安全。
- 是否存在旧 View Level 字段、菜单、转换器或第二套可见性逻辑残留。

# 可视化工作区与多 View 重构计划

创建时间：2026-12-10 10:03:50 +0800

状态：已定稿，分阶段实施中。第一阶段 Layer/投影/删除/模型剪贴板已随 `2026-12-08-scene-layers-done` 完成；后续阶段未获实施授权。目标语义以 `docs/design/visualization-workspace.md` 为准。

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
- SimulationController：唯一 RunCatalog、Interactive Run、Plan 缓存和 Worker；Loaded 与逐 Chart Visible 分离。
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

## 5. 分阶段迁移

每个阶段都是独立功能和独立审核门禁；不得因本计划已评审就自动连续实施。每阶段按项目规则建立/使用明确分支，先定稿对应详细设计，再实现、测试和 profile。

1. **前置 Layer 垂直迁移**：已由 `2026-12-08-scene-layers-done` 完成，Layer 归属采用当前 DiagramDefinition/未来 ViewDefinition，Locked 为 View 局部；未实现多 View。
2. **RunCatalog 与管理器**：统一 Discovered/Loaded 会话目录，实现模态 RunManagerDialog、文件操作及加载错误；解除 loaded 的全局图显隐含义。
3. **逐 Chart 图例**：现有 TimeSeriesChartWidget 增加本图 Run 显隐、tooltip 和管理入口；Table/Causes/Compare 改用局部选择，不保留 Datasets 全局开关。
4. **Chart 画布对象**：建立 Core ChartDefinition、Controller 命令、Scene 代理和 QDS 往返；Graph 改为活动 View 创建 Chart，删除结果 Dock 的平行 Graph 路径。
5. **Slider Group 与交互工作区**：持久化分组 Literal 控件，接入统一 Interactive Run；移除 Constants Dock，保留单变量 Slider 与全局 Lock 规则。
6. **分析对话框迁移**：Table、Causes Strip、Runs Compare 成为非模态对话框；删除 Run results Dock，最终 Panels 只剩三个 Dock。
7. **多 View 核心垂直迁移**：把现有 DiagramDefinition 泛化为 Document 有序 ViewDefinition，建立投影键、View 私有对象归属、逐 View Layer/Route/字体和全局级联；不在中间状态保留单/多 View 双写。
8. **View 管理与 Scene 生命周期**：实现标签栏、管理动作、逐 View Workspace、Model 面板 Add/Remove projection、分析定位和非活动 Scene 更新策略。
9. **互操作与收尾**：旧 QDS 升级、MDL/XMILE 明确丢弃警告、全量翻译/NEWS/设计/profile 更新；只有明确授权才提交、合并或推送。

阶段 2–6 的单视图成果必须直接进入最终 View 模型，不建立另一套临时持久化格式。若依赖关系要求调整顺序，先更新本计划及目标设计并重新评审。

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

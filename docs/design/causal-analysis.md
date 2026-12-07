# 因果树、使用树与因果链详细设计

状态：已定稿。功能定位见 [模型分析与验证工具设计](model-analysis.md) §4。本功能只做只读结构分析，不运行仿真、不修改 Document、不做 Loop 极性推断或自动高亮整棵子图。

## 1. 用户价值与语义

- **Causes Tree**：从工作变量沿公式上游递归展开，回答“这个变量由什么决定”。
- **Uses Tree**：沿下游递归展开，回答“修改这个变量会影响什么”。
- **Causal Chain**：选择 source 和 target，沿 source→target 的有向依赖寻找一条最短路径，用 BFS；不存在路径时明确显示空结果，source==target 时路径只含自身。
- 使用 `analyzeDocument()` 的权威依赖图，包含宏展开引用；数组按变量级展示，不展开逐元素依赖。Connector 本身不是计算依赖，不能替代公式引用。
- 树保留不同路径上的重复变量；若下一节点已在当前祖先路径中，则显示 `(cycle)` 并停止该分支，避免无限递归。空模型、无上下游和无路径均为正常空状态，不产生错误诊断。

## 2. Core API 与算法

新增独立 QtCore 头 `core/CausalAnalysis.h`，不依赖 Widgets：

- `enum class CausalDirection { Causes, Uses }`。
- `CausalNode { EntityId id; bool cycle; QVector<CausalNode> children; }`，以值语义保存一棵树，不持有 Document/AST 指针。
- `CausalNode causalTree(const Document&, EntityId root, CausalDirection)`；无效 root 返回 id=0 的空节点。
- `QVector<EntityId> causalChain(const Document&, EntityId source, EntityId target)`。

每次调用只构造一次 AnalysisReport。Causes 使用既有 `references(root)` 上游；Uses 通过一次反转依赖边得到下游，不逐节点扫描全图。递归仅携带当前祖先 ID 集合；BFS 使用队列、已访问集合和前驱表，结果按 source→target 顺序返回。公开结果全部脱离本次 AnalysisReport 生命周期。

## 3. UI 与生命周期

- Model 菜单新增 Causes Tree、Uses Tree、Causal Chain。前两项仅在单选 ModelElement 时启用，Chain 在至少两个模型变量时启用；action 有稳定 objectName。
- 使用同一个非模态 `CausalAnalysisDialog` 的三页：Causes、Uses、Chain。树页显示 QTreeWidget；Chain 页提供 source/target 两个变量下拉框、只读路径列表和空路径提示。
- 树和路径节点保存 EntityId，双击清空画布选择并定位到对应元素；无效/已删除 ID 安全忽略。重复环节点文本附 `(cycle)`。
- 对话框结果是打开时快照；再次从菜单打开时重建并切换到对应页。文档整体替换时关闭旧对话框，普通编辑不自动展开或重排用户当前视图。
- Dialog 由 MainWindow 持有 QPointer、非模态显示，关闭即删除；Controller/Scene 任一先销毁都不保存核心对象指针到长期容器。

## 4. 测试与 profile

- Core：上游/下游顺序、重复路径、环截断、无效 ID、空上下游、最短链、无路径、自身路径、宏引用和数组变量级行为。
- App：三个菜单入口及启用条件、树节点文本和 cycle、Chain 端点切换与空路径、节点双击定位、文档替换关闭、对话框与 MainWindow 不同销毁顺序。
- Profile：500 变量分层依赖图，测量 Causes/Uses 树和 BFS 链，输出节点数、访问边数、路径长度和耗时，确认 Uses 只反转一次、BFS 不重复入队。
- 完成后先 Release 后 Debug 全量回归，同步 NEWS、model-analysis 状态和 profile 索引。

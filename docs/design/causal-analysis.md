# 因果树、使用树与因果链详细设计

状态：已定稿（图形交互修订）。功能定位见 [模型分析与验证工具设计](model-analysis.md) §4。本功能只做只读结构分析，不运行仿真、不修改 Document、不做 Loop 极性推断或自动高亮整棵子图。

## 1. 用户价值与语义

- **Causes/Uses 图**：在同一个对话框、同一张 QGraphicsScene 画布上显示工作变量的上下游，不使用 QTreeWidget 代替图形。Causes Tree 菜单默认 causesDepth=2、usesDepth=0；Uses Tree 菜单默认 causesDepth=0、usesDepth=2。用户可用两个 SpinBox 独立调整 0..16 层，0 表示该方向只显示根。
- **Causal Chain**：选择 source 和 target，沿 source→target 的有向依赖列出所有简单路径（当前路径内不重复变量），按节点数从短到长排序，同长度按变量显示名顺序稳定排列；不存在路径时明确显示空结果，source==target 时路径只含自身。单数 `causalChain()` 继续用 BFS 返回一条最短路径供既有调用；复数 `causalChains()` 用带回溯的 DFS 枚举，最多 32 个节点，防止病态图的指数爆炸。
- 使用 `analyzeDocument()` 的权威依赖图，包含宏展开引用；数组按变量级展示，不展开逐元素依赖。Connector 本身不是计算依赖，不能替代公式引用。
- 树保留不同路径上的重复变量；若下一节点已在当前祖先路径中，则显示 `(cycle)` 并停止该分支。空模型、无上下游和无路径均为正常空状态，不产生错误诊断。

## 2. Core API 与算法

独立 QtCore 头 `core/CausalAnalysis.h`，不依赖 Widgets：

- `enum class CausalDirection { Causes, Uses }`。
- `CausalNode { EntityId id; bool cycle; QVector<CausalNode> children; }`，以值语义保存一棵树，不持有 Document/AST 指针。
- `CausalNode causalTree(const Document&, EntityId root, CausalDirection, int maxDepth = -1)`；无效 root 返回 id=0。maxDepth<0 不限深度，0 只返回根，正数限制孩子层数，并在构建时截止，避免先展开再裁剪。
- `QVector<EntityId> causalChain(const Document&, EntityId source, EntityId target)`：一条最短路径。
- `QVector<QVector<EntityId>> causalChains(const Document&, EntityId source, EntityId target)`：全部简单路径。枚举时只携带当前路径集合和前缀，结果不含环，排序后返回；节点数超过 32 的路径不展开，UI 显示路径总数。

每次调用只构造一次 AnalysisReport。Causes 使用既有上游邻接；Uses 通过一次反转依赖边得到下游，不逐节点扫描全图。**Stock 使用动态结构而非初始值依赖**：初始值公式（例如 `Workforce=INTEG(...,target workforce)` 的 target workforce）不进入 Causal Chain/Causes/Uses；所有端点连接到 Stock 的 Flow 都补一条 `Flow → Stock` 动态因果边，使 `INTEG` 的净流量及其上游可见，Direction 反转后同时覆盖 Uses。这样与 Vensim 的运行期因果链一致。递归仅携带当前祖先 ID 集合；BFS 使用队列、已访问集合和前驱表，结果按 source→target 顺序返回。公开结果全部脱离本次 AnalysisReport 生命周期。

## 3. 图形布局与对话框

- Model 菜单保留 Causes Tree、Uses Tree、Causal Chain。前两项仅在单选 ModelElement 时启用，Chain 在至少两个模型变量时启用。两个树入口打开同一个 `CausalAnalysisDialog`，仅默认深度不同，不分别创建 Causes/Uses 树控件页。
- 使用两个独立非模态对话框，不以 Tab 合并：Causes/Uses 的 Graph 对话框顶部使用单行紧凑工具区（Fit 勾选框、图标 Copy/Save、Causes Tree: Depth、Uses Tree: Depth），下方为 `CausalGraphView/QGraphicsScene`；独立的 CausalChainDialog 在同一行提供 source/target 下拉框，另提供“显示多少条链”（默认 50）。下方为可展开的路径列表和空路径提示，每条顶层项是一条链，子项依次为变量。Graph 与 Chain 可以同时打开。`WFINV.mdl` 的 `productivity → Inventory` 是验收例子：应显示两条，分别为 `productivity → production → Inventory` 和 `productivity → target workforce → net hire rate → Workforce → production → Inventory`。
- 根位于 x=0，Causes 按负层级向左，Uses 按正层级向右；每层 x 间距固定。每棵子树按叶子累计高度布局。变量名不绘制外框，保留透明命中区域；Causes 边从上游指向父节点，Uses 边从父节点指向下游，箭头端点按名称区域裁剪，不穿过文字。重复变量保留为不同图元，环文本附 `(cycle)`。时间序列缩略图本期不实现。
- 节点保存 EntityId，双击清空画布选择并定位；Chain 节点同样处理。无效/已删除 ID 安全忽略。
- **缩放**：滚轮以当前视图为中心缩放，ScrollHandDrag 平移；初始默认 Fit to Window。Fit 按钮和启用 fit 状态后的 resize 使用 KeepAspectRatio 适应全图；用户手动滚轮缩放后退出自动 fit，普通 resize 不再改变其缩放倍率。
- **复制/保存**：Copy 将完整场景（含名称区，白底）复制为图像到剪贴板；Save PNG 通过文件对话框保存同一场景，提供可测试的直接路径保存入口。导出使用场景权威 bounds，不受当前视口缩放或滚动影响。
- 对话框结果为打开时快照；再次从菜单打开时重建。文档整体替换时关闭旧对话框，普通编辑不自动重排。对话框由 MainWindow 持有 QPointer、非模态显示，关闭即删除。

## 4. 测试与 profile

- Core：上游/下游顺序、重复路径、环截断、无效 ID、空上下游、最短链、无路径、自身路径、宏引用、数组变量级行为；maxDepth 为负、0、正数及超过实际深度。
- App：菜单启用条件、同一 Graph 页双向节点、默认 2/0 与 0/2、深度修改、布局位置、cycle、双击定位、Fit/手动缩放状态、剪贴板图像、PNG 保存、Chain 空路径、文档替换关闭及销毁顺序。
- Profile：500 变量分层依赖图，测量 Causes/Uses 树和 BFS 链；另测量限定深度的图形场景构建和 PNG 渲染，输出节点数、路径长度、图像尺寸和耗时，审查是否重复布局或重复生成路径。
- 完成后先 Release 后 Debug 全量回归，同步 NEWS、model-analysis 状态和 profile 索引。

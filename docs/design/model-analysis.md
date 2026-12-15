# 模型分析与验证工具设计（总纲）

状态：总纲待评审。各功能的详细设计在排期后单独评审、定稿再实现，本总纲只固定定位、共享基础设施、功能边界和实施顺序。

## 1. 定位

模型理解与验证功能族，与交互式仿真互补：分析回答"模型结构是什么、是否自洽"，交互仿真回答"模型行为如何随输入变化"。本族功能大多为纯结构分析，不需要运行仿真；分析结果全部是只读投影，不修改 Document。唯一的例外是 CLD 标注（第 3 节）——标注是模型内容而非分析结果，参与持久化和撤销。

## 2. 共享基础设施

- `DependencyGraph`（core/formula/Analysis.h）：公式分析已建立变量间依赖，`references(dependent)` 提供上游邻接；下游邻接由反转得到，不另建图。
- Plan 缓存的逐变量 causes（Causes Strip 已在使用）。
- 统一诊断通道：结构/公式检查的诊断入口已存在，formula-analysis.md 预留单位一致性检查复用同一通道；本族全部检查结果经该通道定位到变量和公式，不出统一失败框。
- 用户显式执行 Check Model 或 Units Check 时，无论是否有诊断都展开并前置诊断面板；零诊断时面板显示不可选择的完成项，状态栏同步显示对应检查结果，不能以空白列表表示成功，也不能复用“模拟编译失败”提示。后台 `refreshValidation()` 只刷新诊断内容，不主动展开面板或显示检查完成消息。
- 原则：分析只读；标注可写但只是标注（见第 3 节边界）；两者分离存储，互不覆盖。

## 3. CLD 绘图标注（纯视图，可最先实施）

状态：Connector 标注（极性 + Delay 记号）详细设计见 [CLD Connector 标注详细设计](cld-connector-annotations.md)，已实现；Loop Identifier 详细设计见 [CLD Loop Identifier 详细设计](cld-loop-identifiers.md)，已实现。

使应用可作为纯因果图（CLD）绘图工具使用。变量无方程已可绘制（诊断只在 Check/Run 产生），缺口是三样标注：

- **Connector 极性标注**：无 / + / −，可选 Delay 记号（`||`）。属性挂在 Connector（ViewElement）上，随 diagram 段持久化、可撤销；ArrowItem 在箭头附近渲染符号。
- **Loop Identifier 视图元素**：与 Comment/Cloud 同级的纯视图元素——环标记 L、正反馈环 R、负反馈环 B 三种类型，顺时针/逆时针方向；弧形箭头内显示类型字母加序号（如 `B1`），图标下方显示可选的用户命名（可空、可多行）；手工放置，随布局持久化，不参与计算。
- **序号持久化但不等于身份**：序号按类型分组编号（L1/L2…、R1…、B1…），作为 Loop Identifier 的持久化字段保存（连同类型、方向、名称、位置），重新打开文档时显示一致。序号**不等于 EntityId**：EntityId 是唯一身份，序号只是同类型内的显示编号；任何分析或引用功能不得使用序号指代元素。
- **不断号不变量**：同一类型组内序号恒为 1..N 无间断。增加、删除、修改类型时的重排是 Document 维护的不变量，与引发它的编辑合并为同一个撤销命令（例如删除 B1 后同组 B2/B3 变为 B1/B2，撤销一步即整体恢复）；复制粘贴和导入进入目标文档时按该文档的重排规则重新分配。

### 3.1 创建与编辑交互

- **连接工具下拉组**：绘图工具栏的 Arrow 工具改为下拉组，默认 Connector（无极性），下拉按钮选择 Connector+ / Connector−；选择后组按钮切换为当前工具（QToolButton 默认 action 语义），便于连续创建同类连接。创建命令携带极性，一次撤销完成"创建+极性"。
- **环标记工具下拉组**：同构设计——默认环标记，下拉选择正反馈环（R）/负反馈环（B）；点击放置，与 Comment 工具同一放置交互。
- **右键修改**：Connector 右键菜单增加 Polarity 子菜单（+ / − / 无，当前项勾选）；Loop Identifier 右键子菜单切换类型（环标记 / R / B）与方向（顺时针/逆时针），回路名经双击或属性对话框编辑。全部修改走 Document 命令、可撤销。
- 图标：新增 connector+、connector−、loop、loop-reinforcing、loop-balancing 等 SVG，沿用统一几何与配色规则并登记 icons.qrc。

语义边界（必须钉死）：

- 标注极性是建模者的**声明**；计算极性是 Loop 分析从公式 AST 推断的**推断**。两者分离存储，互不覆盖。
- 纯 CLD 模型（无方程）时标注是唯一来源；含方程模型中两者可交叉校验（第 7 节），不一致时给警告——不允许标注自动跟随计算，否则会丢失校验能力并引入双权威。
- Loop Identifier 永远由用户增删；Loop 分析结果只提供定位/高亮，不自动改动画布图标。

## 4. 因果树 / 使用树 / 因果链

状态：详细设计见 [因果树、使用树与因果链详细设计](causal-analysis.md)，已实现。

- Causes Tree：从选中变量沿 DependencyGraph 上游递归展开；Uses Tree：沿反转邻接下游展开；Causal Chain：两变量间在依赖图上的路径（BFS）。
- 纯结构分析，不运行仿真；数组元素的逐元素依赖首版按变量级展示。
- UI：Causes/Uses 共用双向图形画布，默认深度分别 2/0 与 0/2，支持缩放、Fit to Window、复制和 PNG 保存；Causal Chain 只读列表展示。节点可定位画布元素；与 Causes Strip 共享 causes 数据源，不复制依赖计算。

## 5. 图-方程一致性检查

状态：详细设计见 [图-方程一致性检查详细设计](diagram-equation-consistency.md)，已实现。

双向对照 DependencyGraph（方程权威）与 Connector 集合（图面标注）：

- 画了 Connector A→B 但 B 的公式未引用 A：**Warning**——用户明确画过，更可能是重构残留或画错。
- B 的公式引用了 A 但未画 Connector：**Note**——常是刻意省略（全局参数被大量引用、数组/宏引用），只提示不施压。
- Note 是低于 Warning 的新严重级别，需要扩展 `IssueSeverity` 增加 `Note`；展示排序 Note 排在 Warning/Error 之后。
- 只覆盖普通因果 Connector；排除 Flow 物料管线（Flow 端点本身是语义实体，不属于标注对照）。Comment/LoopIdentifier 不是 Connector 端点。
- **公式为空的变量不参与一致性检查**，两个方向都不报：CLD 模型中大量变量无公式，空公式既不产生"引用未连接"的 Note，也不使其入射 Connector 触发"连接未引用"的 Warning。
- 结果进入 Check Model 统一诊断通道，定位到具体变量对；不阻止运行，不进公式编辑器内联错误。按类/按变量对抑制留待后续，首版只列出。

## 6. 单位分析

状态：详细设计见 [单位分析详细设计](unit-analysis.md)，已实现。

- 现状：ModelElement 已有单位字段；Units Check（Ctrl+U）执行 `validateUnits()` 并复用诊断面板，不阻止 Run。
- 需要独立的量纲代数语义设计：乘除产生复合单位、加减/比较要求同单位、Stock 单位 = Flow 单位 × 时间单位、EXP/SIN 等函数参数无量纲、Lookup 输入/输出单位规则、单位表达式解析（如 `kg*m/s^2`）、时间单位取自仿真设置。
- 错误定位到变量、期望/实际单位和运算位置，复用统一诊断通道。

## 7. Loop 分析

状态：详细设计见 [Loop 分析详细设计](loop-analysis.md)，已实现。

- 回路枚举：经选中变量的回路或全部基本回路（Johnson 算法），在 DependencyGraph 上进行。
- 极性推断是设计重点：逐算符/逐内置函数的单调性规则表（如 `B=2*A` 正、`B=-A` 负、`B=A-C` 对 C 为负）；非单调或无法判定时显示"?"，不得猜测；经 Delay/SMOOTH 的回路处理规则需明确。
- 与 CLD 标注交叉校验：计算极性与用户标注不一致时警告；分析结果可选中并高亮涉及变量，不改动画布 Loop Identifier。
- 结果展示：回路列表（R/B 分类、途经变量）+ 画布高亮，只读。
- 无公式 CLD 的补充设计见 [无公式 CLD 的 Sketch 回路分析](cld-loop-analysis.md)，已实现；Equations 与 Sketch 为两个显式数据源，不合并拓扑。
- 结果高亮、真实选择、缺失连接与隐藏投影见 [Loop 分析结果高亮与真实选择](loop-result-interaction.md)，已实现。

## 8. Simulation Assertions（最后实施，独立子系统）

- 功能命名为 Simulation Assertions，不采用 Reality Check 作为产品功能名；详细总体设计见 [Simulation Assertions](simulation-assertions.md)。
- Boundary Check 和非画布 Conditional Assertion 在正常仿真中被动检查；违例直接中止当前 Run，不提供警告聚合模式。
- 主动输入检查只使用 Constant 与 Stock 初值的确定性 Cartesian 网格，复用普通 Runner 和 Case 隔离；不实现整套 Vensim RC Test Input 函数族。
- Vensim `:THE CONDITION:`/`:IMPLIES:` 兼容及动态 RC 函数是后续独立 I/O/语义议题，不进入当前实施范围。
- 主动反事实试验采用独立的结构化 [What-if / Scenario Analysis](scenario-analysis.md) 方向：以 Baseline Values、External Shock Timeline、Set/Hold/Release 和 Stock Shock 描述 Case 并保留响应曲线，不把 RC 公式语言带入当前 Assertions/Input Grid。

## 9. 实施顺序与门禁

```text
CLD 绘图标注 → 图-方程一致性检查 → 因果树/使用树/因果链 → 单位分析 → Loop 分析 → Simulation Assertions
```

- 顺序依据基础设施就绪度 × 建模闭环价值：标注层纯视图无语义风险；一致性检查只做集合对照，但需要先扩展 `IssueSeverity::Note`；树/链的图基础设施已就绪；单位的诊断通道已预留；Loop 需先评审极性规则；Simulation Assertions 是完整子系统。
- 每项独立分支、详细设计定稿后实现、测试全覆盖、按适用范围带 profile；遵守 feature-implementation-discipline 门禁。
- 各项完成后更新本总纲对应节的状态行。

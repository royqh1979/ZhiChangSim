# Loop 分析详细设计

状态：已定稿。功能定位见 [模型分析与验证工具设计](model-analysis.md) §7。本功能提供只读的基本回路枚举、因果极性推断和结果定位，不运行仿真、不修改 Document，也不自动生成或修改 Loop Identifier。

## 1. 用户价值与范围

- 回答“模型中有哪些反馈回路、每个回路是 Reinforcing、Balancing 还是无法确定”，并可只分析经过当前变量的回路。
- 结果列出回路经过的变量和逐链接极性。用户选择一条回路后，在画布上选中并定位涉及元素，便于回到实际模型检查公式。
- 对照 Connector 上用户声明的 +/- 与公式推断极性；明确不一致时给 Warning。推断为 Unknown 时不警告，避免把“无法判断”误当成一致或冲突。
- 公式依赖是拓扑和极性的权威；Connector 只提供用户声明，不能代替公式依赖。数组仍按变量级展示，不展开逐元素回路。

## 2. 因果图与 Stock/Flow 语义

- 复用 `analyzeDocument()` 的权威依赖图，包含宏展开引用；每次 Loop 分析只建立一次 AnalysisReport，不重新解析 Formula。
- CausalAnalysis 与 LoopAnalysis 共用内部因果图构建入口，统一邻接、去重和稳定排序，不复制第二套 Stock/Flow 拓扑规则。
- Stock 不使用初始值公式建立运行期回路。Flow 连接到 Stock 时补充动态链接：
  - `Flow → Stock` 且 Stock 是 `endpoints().to`：Positive，流入增加 Stock。
  - `Flow → Stock` 且 Stock 是 `endpoints().from`：Negative，流出减少 Stock。
  - Cloud 端点忽略；同一 Flow 连接多个 Stock 时逐端点处理。
- Stock 初值、Delay/SMOOTH 等只改变时间响应，不把 Positive 延迟链接变成 Negative，也不额外创建“无延迟”平行边。

## 3. 极性推断

### 3.1 类型与合并

```cpp
enum class LoopPolarity { Positive, Negative, Unknown };

struct LoopLink {
    EntityId source = 0;
    EntityId target = 0;
    LoopPolarity polarity = LoopPolarity::Unknown;
};
```

- Positive/Negative 表示局部单调作用方向，不声称全局线性或数值仿真结论；Unknown 涵盖非单调、依赖数值符号、条件分支、宏内部映射和本期未覆盖函数。
- 同一 source 在 target 公式中出现多次时，逐出现位置推断后合并：全部 Positive 才为 Positive，全部 Negative 才为 Negative，其余均为 Unknown。因此 `A-A` 不错误判成单一正链接。
- 回路由链接组成，逐链接保留极性；全部已知时按符号乘积得到 Reinforcing（负链接数为偶数）或 Balancing（负链接数为奇数）。任一 Unknown 则整个回路为 Unknown，结果仍显示，不丢弃。
- 数组变量或带 element equations 的普通公式链接首版为 Unknown；Stock/Flow 的固定流入/流出符号仍按上节处理。

### 3.2 首版可证明规则

| 公式场景 | 对被分析引用的极性 |
| --- | --- |
| 引用本身、一元 `+` | Positive |
| 一元 `-` | 翻转操作数极性 |
| `X+Y`、`X-Y` 左操作数 | 按子表达式极性 |
| `X-Y` 右操作数 | 翻转子表达式极性 |
| 乘法的任一操作数 | 另一操作数是非零数值字面量或无维度数值 Literal 变量时，取其符号；否则 Unknown |
| 除法左操作数 | 分母是非零数值字面量或无维度数值 Literal 变量时，取分母符号；否则 Unknown |
| 除法右操作数 | 分子是非零数值字面量或无维度数值 Literal 变量时，取分子符号的反向；否则 Unknown |
| `POWER(X,1)` | Positive；其它指数首版 Unknown |
| `MIN/MAX`、`SUM/MEAN/MEDIAN` 的输入 | Positive |
| `EXP/LN/LOG10/SQRT/ARCTAN/TANH` 的输入 | Positive |
| `ARCCOS` 的输入 | Negative |
| DELAY1/3/N/P、SMOOTH/3/N 的第一个输入 | Positive；其它参数 Unknown |

- 数值字面量允许一元正负号，必须非零；也可复用 Document 的 `isScalarLiteralVariable()` 与 Formula 的 `numericLiteralValue()` 读取无维度数值 Literal 变量的正负号，例如正常数调整时间。零系数不猜成 R/B，归为 Unknown。不得为判断符号另建一套通用表达式求值器，也不把非常量变量或常量表达式折叠纳入本期。
- 比较、逻辑、条件分支、ABS、三角周期函数、MODULO、XIDZ/ZIDZ、STDV、任意 Lookup、宏调用、随机函数及未列出函数均为 Unknown。后续扩展必须有可证明规则，不能只按函数名猜测。
- 极性遍历直接读取 ModelElement 已持有的 Formula AST。对一个 dependent 的一次遍历同时生成所有直接 source 的极性映射；Loop 分析和 Connector 校验共用该入口，不能逐 Connector 重扫 AST，也不能在 AnalysisBuilder::finish() 中递归调用 analyzeDocument()。

## 4. Core API 与基本回路枚举

独立 QtCore 头 `core/LoopAnalysis.h`，公开值对象，不保存 Document、Formula 或 AnalysisReport 指针：

```cpp
struct ModelLoop {
    QVector<EntityId> path;             // 首尾不重复
    QVector<LoopLink> links;            // 含最后一个节点到第一个节点的闭合链接
    LoopPolarity polarity = LoopPolarity::Unknown;
};

struct LoopAnalysisResult {
    QVector<ModelLoop> loops;
    int enumeratedLoops = 0;             // 本次实际检查的基本回路数
    bool truncated = false;
};

QHash<EntityId, LoopPolarity> inferCausalPolarities(const Document &document, EntityId dependent);
LoopAnalysisResult analyzeLoops(const Document &document, EntityId selected = 0, int resultLimit = 50);
```

- `selected=0` 分析全部基本回路；有效 selected 只返回 path 包含该变量的回路，无效 selected 返回空结果。resultLimit 必须大于 0，UI 限定 1..200，默认 50。
- 使用 Johnson 算法枚举 elementary circuits：除闭合首尾外不重复节点，同一回路不因起点或遍历顺序不同而重复。自引用产生单节点回路。每轮先以 Tarjan O(V+E) 计算 SCC，只在节点数大于 1 或单节点带自环的分量中搜索，避免无环区域的逐起点无效遍历。
- 算法内部以 EntityId 提供全序和规范化起点，邻接按显示名、EntityId 稳定排序；输出顺序确定，但不承诺全局按长度排序。
- 结果上限用于限制病态图的指数级输出。实现按需检查到第 resultLimit+1 个匹配回路即停止，只保存前 resultLimit 个并设 truncated。
- selected 模式先取 downstream 可达集合与 upstream 前驱集合的交集，再在同一 SCC/Johnson 实现中过滤，不另写一套 DFS 回路算法。交集外的图不参与 selected 回路，因此不再产生无意义检查。
- `enumeratedLoops` 记录停止前实际检查数，便于 UI 和 profile 区分“没有回路”“少于上限”和“被截断”；SCC/子图剪枝后该工作量计数允许减少，但返回回路内容、顺序和 truncated 不变。返回结果全部脱离本次分析上下文生命周期。

## 5. Connector 极性交叉校验

- 在既有图-方程一致性检查中增加 `connector-polarity-mismatch`，严重级别 Warning，定位到 target，文本给出 source、target、声明极性和推断极性。
- 仅当 Connector 声明 + 或 −，且公式直接推断为已知相反符号时报告；无声明、Unknown、空公式、Comment 虚线和 Flow 不报告。Delay 记号不改变极性。
- 宏展开造成的间接引用若没有源公式级可证明映射，保持 Unknown，不据此警告。
- 校验复用同一 target 的极性映射和既有诊断排序，不增加第二次 analyzeDocument()，不自动改写 Connector。

## 6. 对话框与画布联动

- Model 菜单在 Causal Chain 后增加 Loop Analysis。只要有模型变量即可打开；打开时的单选变量作为初始 scope，否则默认 All variables。
- 使用独立非模态 `LoopAnalysisDialog`，不与 Causal Chain 强行合并 Tab。顶部为 Scope（All variables/当前变量）、Number of loops to show（1..200，默认 50）和 Refresh，下方为结果树和空状态/截断提示。
- 顶层项显示 Reinforcing、Balancing 或 Unknown 及完整闭合路径；子项依次显示各链接的 source → target 和 +/-/?。计算结果不使用 R1/B1/L1 等持久化序号，不与手工 Loop Identifier 的编号或 EntityId 混淆。
- 双击变量节点定位单个元素；双击回路顶层项清空画布选择、选中回路中实际存在图元的全部元素并适应其联合可见区域。选择只改变 Scene/View，不修改 Document、隐藏层级或用户 Loop Identifier。
- 对话框结果为最近一次计算快照；Scope、数量变化或点击 Refresh 时针对当前 Document 重算，普通编辑不在高频路径自动枚举回路。文档整体替换时关闭旧对话框。MainWindow 持有 QPointer，关闭即删除，重复打开先关闭旧对话框。

## 7. 非目标

- 不根据仿真曲线猜测极性，不进行符号微分、数值求解、回路增益或特征值分析。
- 不展开数组逐元素回路，不推断宏内部参数到输出的单调映射，不分析任意 Lookup 的单调区间。
- 不自动生成、重排或删除 Loop Identifier，不把分析结果持久化到 QDS/XMILE/MDL。
- 不实现 Reality Check、回路抑制、自定义忽略规则或跨 Run 对比。

## 8. 测试与 profile

- Core：空图、无环、自环、单正/单负回路、多个基本回路去重、selected、无效 ID、结果上限和 truncated；Stock 流入为正、流出为负、初值依赖排除、Delay 正链接。
- 极性：加减、负号、乘除正负常量、零系数、重复引用冲突、常见函数、Unknown 边界、数组保守处理；WFINV.mdl 至少验证中央 Balancing 回路及完整逐链接符号。
- Connector：正/负声明一致、相反 Warning、Unknown/无声明/空公式豁免；确保不重复分析、不改变既有 Warning/Note 和 Run 行为。
- App：菜单启用、scope、数量上限、R/B/? 展示、逐链接文本、空状态和截断提示、单变量与整组定位、文档替换关闭及销毁顺序。
- Profile：500 变量、混合代数/Stock/Flow 和多个 R/B/? 回路的固定图，记录 AnalysisReport 构建、完整 Loop 分析、极性映射、枚举回路数、返回数和 checksum；核对每次分析一次 AnalysisReport、每个 dependent AST 最多一次极性遍历，审查重复邻接构建、路径复制和无效结果分配。另测结果上限截断，确认不会在病态图上无界生成。
- 完成后先 Release 后 Debug 全量回归，同步 NEWS、model-analysis 状态和 profile 索引。

## 9. 后续候选（未评审，不属于本期承诺）

1. **Loop Identifier 与元素关联**：允许用户把画布上的手工环标记与一组有序元素关联，点击标记时选中或突出显示这些元素。关联 ID、撤销/重做、删除后的清理、QDS 持久化和 MDL/XMILE 无标准映射时的边界需单独设计；显示序号仍不等于 EntityId。
2. **从分析结果手动创建环标记**：在选中的计算回路结果上提供显式创建入口，由用户确认类型、方向、名称和位置后一次撤销命令创建。计算极性只作为初始建议，创建后不随公式自动改写；元素关联沿用上一候选的统一表示。
3. **完整常量表达式符号推导**：当前已支持直接数值字面量和无维度数值 Literal 变量，尚未覆盖常量子表达式。后续可评估在现有 Formula AST/求值体系中复用无副作用常量折叠，处理正负号、零和定义域；不得另建通用平行求值器，随机、状态、外部数据和未知函数不得当成常量。
4. **回路枚举性能优化**：以 `docs/profile/loop-analysis.md` 的 500 元素固定负载和 checksum 为基线，优先评估 SCC 剪枝、selected 的上下游子图收缩，以及减少哈希查询和路径复制。优化必须保持回路集合、极性、顺序约定、截断和错误行为可核对，属于独立性能任务。
5. **结果联动包含箭头**：Loop 分析结果对话框中选中或双击整条回路时，除路径中的变量/Flow 图元外，还应选中相邻路径节点之间对应的 Connector 箭头，使反馈结构完整可见。只处理闭合路径上的直接链接，不扩大选中无关出边/入边；缺少画布投影的元素安全忽略，不改变隐藏层级或 Document。
6. **当前环临时高亮与缺失连接投影**：与第 5 项合并评审，可将“选中整条回路”改为“高亮当前回路”，保留用户原有画布选择。高亮覆盖层同时显示路径节点、已有 Connector/Flow 和公式推导出的缺失链接；缺失链接以明确区分的分析专用虚线绘制，只存在于 Scene/View 会话，不创建 Document Connector、不进撤销栈、不参与持久化或图-方程一致性检查，也不能被误认为用户实际连线。切换当前环、关闭对话框、文档替换或模型修改时清理/重建覆盖层；其路由、命中、右键菜单和隐藏层级边界需在实施前定稿。
7. **隐藏元素与显示层级**：选中或高亮当前环时，不得静默选中用户不可见的真实 Item，也不自动改变全局 View Level 或元素 hidden/exact-level 属性。默认以分析专用覆盖样式显示被当前层级隐藏的环节点和链接，并在结果区提示隐藏数量，使用户能看到完整回路且明确区分真实可见图元。若后续提供“在画布中显示此环”的真正反隐藏操作，必须由用户显式触发，并单独设计其撤销、精确层级和持久化语义。
8. **高亮与选中是独立操作**：结果树顶层的双击用于临时高亮当前完整回路，包含真实图元、分析专用缺失连接和隐藏元素覆盖层，不改变用户已有选择。顶层右键菜单另提供 `Select Loop in Canvas`，只选中真实存在且当前可见的节点和连接，不选择分析投影或不可见元素，供后续画布操作使用。链接子项按第 9 项处理，不再提供变量节点入口；结果行普通单击仅改变结果列表当前项，不同时修改画布选择或高亮。
9. **链接行遵循同一交互协议**：普通单击链接行只改变列表当前项；双击链接行只高亮该链接及两端节点，缺失链接使用分析投影；右键提供 `Select Link in Canvas`，把真实且当前可见的 Connector/Flow 与其两端真实节点作为同一组一起选中；不可见节点不进入选择，并提示隐藏情况。缺失或被隐藏的链接无法形成完整真实选择时，菜单项禁用并说明原因，不以单独选中源变量冒充选中链接，也不自动创建连接或改变显示层级。
10. **无公式 CLD 的草图回路模式**：当前实现只使用公式依赖和 Stock/Flow 动态关系，无公式 CLD 会返回空结果，不能据此宣称没有回路。后续应在 LoopAnalysisDialog 中明确选择分析数据源：`Equations` 使用现有计算依赖，`Sketch` 使用普通 Connector 的 A→B 拓扑。Sketch 模式的 +/− 声明提供链接极性，无符号为 Unknown，Delay 不改变符号；Comment 虚线不参与，手工 Loop Identifier 仍不作为拓扑。混合模型不得把两种来源合并成双边图或默认互相补边，应显示当前模式并允许切换；公式与草图差异继续由一致性检查和极性交叉校验揭示。该功能与当前 SCC 性能优化共用枚举器，但属于独立功能任务。
11. **大规模图的解释性分析策略**：基本回路数量可能指数增长，Johnson 与 resultLimit 不能消除结果空间本身过大的问题。后续应优先提供 SCC 概览、包含用户指定核心/政策变量的分量、限制长度的短回路搜索，以及只保留经过指定变量或指定因果边的回路；核心/政策变量必须由用户指定，不按名称猜测。可进一步评审将仅中间变量不同但因果机制相同的回路归类，但归类规则和证据必须可解释，不能悄然丢弃替代路径。界面不得把回路数量直接解释为作用强度；R/B 只表示局部链接符号乘积，不代表回路增益、收敛性或整体稳定性。短回路、边过滤和机制归类属于后续独立分析功能，不进入当前 SCC 性能优化范围。

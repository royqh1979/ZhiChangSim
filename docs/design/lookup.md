# Lookup 模型与求解器设计

运行值输入重构已有[顶层方案](simulation-value-inputs.md)；Run 级 Lookup 值通道已实施。独立 Lookup 已支持命名备选表、稳定默认选择、QDS 和普通 Run；Lookup Model Parameter 与 Live 选择控件已实施，分类实验仍属后续功能。Interactive 会话内 Lookup 固定，不提供 LookupShock。

## 1. 范围与依据

本阶段实现 Lookup 的核心数据模型、标量/数组求值、编译依赖、QDS 持久化及 XMILE `<gf>` 导入/导出。不包含 Lookup 图形化编辑器、拖放面板、专用属性页或其它 UI 改造；现有通用名称和布局投影可以复用。Vensim MDL 的括号 Lookup 文本解析及 WITH LOOKUP 语法另行实施，不因本阶段而声称已支持。

参考 `docs/references/xmile-1.1.html` 的 Graphical Functions：Lookup 支持 xscale+ypts 或 xpts+ypts；continuous、extrapolate、discrete 三种模式具有不同域内/域外规则。XMILE 同时允许独立命名 `<gf name>` 和 aux/flow 内联 `<gf>`，内联形式的 eqn 是 Lookup 输入表达式。

## 2. 不可变值对象

`LookupDefinition` 是纯值对象，构造完成后不可变：

```text
LookupDefinition
├─ kind：Continuous / Extrapolate / Discrete
├─ x：递增 double 容器
└─ y：与 x 等长的 double 容器
```

构造约束：

- x/y 等长且至少两个点，全部数值有限；
- x 严格递增，不允许重复或逆序；
- Discrete 最后两个 y 必须相同，符合 XMILE 对阶梯函数末段的约束；
- 非法定义不能进入 Document 或发布到 SimulationLookupValues。

`evaluate(x)` 规则：

- Continuous：域内相邻点线性插值，域外取最近端点；
- Extrapolate：域内线性插值，域外使用相应端最末/最初两点线性外推；
- Discrete：域内取不大于输入的最近 x 对应 y，域外取最近端点；
- 输入 NaN/Inf 沿用现有仿真非有限值失败规则，不转换成 0。

内联 LookupDefinition 以值存入 ElementSnapshot 和 ModelElement；独立 Lookup 则只保存 LookupAlternatives，每项包含稳定 choiceKey、displayName 和 LookupDefinition，defaultChoiceKey 指向当前默认项。ModelElement::lookup() 统一返回内联表或独立默认表的只读指针，不另存第二份默认表。编译时 Plan 只登记 LookupLayout 和固定下标，SimulationLookupValues 以不可变列表独立发布；LookupCallNode、内联公式和状态 profile 保存下标，Request 共享持有 LookupValues，寿命覆盖 Worker 和 Interactive。

## 3. 独立与内联 Lookup

新增 `ElementKind::Lookup` 和 `Lookup : ModelElement`：

- 独立 Lookup 有统一 EntityId、displayName/nameKey、unit/comment 和布局，可被公式按名称调用并参与因果依赖；
- 独立 Lookup 本身没有输入，因而不产生独立数值时间序列，不进入初始化/运行期输出顺序；
- ModelElement 可携带可选内联 LookupDefinition，当前只允许 Variable 和 Flow。内联变量先计算自身 equation，再对结果应用 Lookup；数组逐元素应用；
- Stock 不允许内联 Lookup。内联定义不生成伪造的新模型变量，也不因为 UI 未提供专用编辑器而丢失；
- 独立 Lookup 在现有通用画布中只复用名称/布局显示；通用表格编辑器修改当前默认表，尚不提供备选表管理或选择控件。

内联 `LookupDefinition` 在 ModelElement 和 ElementSnapshot 中以 `std::optional` 表示是否存在。独立 Lookup 在 ElementSnapshot 中使用 LookupAlternatives；旧导入快照中的单一 lookup 只在 Document 边界转换为 default/Default 单项集合，capture、undo/redo 和后续保存不再保留两套独立 Lookup 表示。

## 4. 编译与求值

- Analysis 将独立 Lookup 调用记录为调用方到该 Lookup 的依赖；无参数个数错误、未知名称和类型误用继续使用既有诊断通道。
- 独立 Lookup 调用在编译时转换为 LookupCallNode，保存 LookupLayout 固定下标；求值时从 Request 的 SimulationLookupValues 取得不可变定义，运行时不重复规范化名称、查询 Macro 或查找 Document。
- 通用无 Plan 求值仍使用 LookupReader；Plan 和通用路径都支持标量和数组逐元素输入，且参数只求值一次。
- 内联 Variable/Flow 的求值顺序为 equation → LookupDefinition；数组对输出 values 逐元素应用。
- 独立 Lookup 不进入输出变量列表；调用它的 Variable/Flow 正常输出。
- Euler/RK4 每个实际求值点使用相同 Lookup 定义；Lookup 本身无状态，不需要历史槽或随机状态。
- `VECTOR ELM MAP(vec,offset)` 使用零基平坦偏移，起点由 `vec` 的下标元素确定；源数组只求值一次，offset 标量返回标量，offset 数组决定输出布局。非法偏移在当前没有 `:NA:` 值类型的边界下明确报求值错误，不返回 NaN 冒充 NA。
- `VECTOR LOOKUP(vec,x,xmin,xmax,mode)` 将最后一维映射到 `[xmin,xmax]` 的等距 x 点。前面的下标用于选择行，输出去掉最后一维；每次调用或每个行批次只建立一次临时 LookupDefinition。mode 0–4 分别复用普通、AREA、BACKWARD、EXTRAPOLATE、FORWARD，mode 7 使用带端部线性外推的 xmin→x 面积。
- `LOOKUP INVERT(table,y)` 按 x 顺序返回首个满足反演的 x；非单调表选择最小 x，平台段返回其左端，域外和 NA 输入返回 `:NA:`，不使用域外外推。
- `LOOKUP SLOPE(table,x,mode)` 返回分段斜率，内部顶点取前后斜率平均，端点取相邻段；域外 mode 0 返回 0、1 使用最近段、-1 返回 `:NA:`。重复 x 已由 LookupDefinition 严格递增不变量拒绝，不产生另一套重复点结果。
- VECTOR LOOKUP 的 mode 0–9 已实现：5/8 分别为普通/外推反演，6/9 分别为域外 NA/最近段外推斜率，域外和 NA 结果使用 `:NA:`，不以普通数值结果替代。

### 4.1 Revision 与 Run 级 Lookup 边界

阶段 2 采用 Run 级不可变 SimulationLookupValues：Plan 只保存 LookupLayout 身份、固定下标和调用结构，ExpandedModel 不保存 LookupDefinition；Request 同时固定 Plan、LookupValues、DataOptions 和 DataSnapshot。LookupCallNode、内联求值、Lookup 运算、RANDOM LOOKUP、Conveyor 和 Queue profile 都按固定下标读取同一次 Request 的表值，运行期不按名称查找。

Lookup 编辑统一通过 ElementSnapshot 的 before/after 分类。已有独立或内联 LookupDefinition 的表内容或 LookupKind 实际变化，以及独立 Lookup 的备选表增删、choiceKey/displayName 或默认选择变化，均推进 definitionRevision、发出 evaluationRequired，但不推进 planRevision；旧 Run 变为 Outdated，下一次求值复用 Plan 并固定新值，Live 通过 evaluationRequired 刷新。内联定义的添加/移除改变求值结构，仍推进双 revision 并重编 Plan。相同定义不推进 revision，也不请求重新求值；普通编辑和 undo/redo 使用同一规则。验收必须覆盖实际数值变化和 Plan 编译计数，不得只修改计数器而保留旧绑定。

派生 Data 使用同一 Request 的 LookupValues，在每次 Run 初始化时由 DataInitializer 生成完整序列。外部分析快照只保存原始/外部输入；Lookup 或 Literal 变化不重编 Plan、不重读外部文件。普通公式和派生 Data 不得看到不同选择的表值。

独立 Lookup 现在可以声明为 Model Parameter，Current choice 通过同一 Request LookupValues 生效；仅选择变化不推进双 revision。Run 选择身份/显示名、Apply Model Parameters 和 Compare Parameters 已覆盖 Lookup；Sensitivity/Monte Carlo 分类扰动仍未扩大。完整 Runs 差异分析继续要求同 planRevision；实际表内容归档、展示和比较属独立后续功能。

### 4.2 命名备选表与 Lookup Model Parameter

独立 Lookup 的命名备选表、Model Parameter 角色、Current choice、备选表管理编辑器、Model Parameters 设置页、单元素 ComboBox、混合 Parameter Panel 和 Live 选择已按 [Lookup 参数与交互选择顶层设计](lookup-parameters.md) 实施。Run 选择持久化、输入 tooltip、Apply/Compare 及 Monte Carlo Fixed/Weighted Choices 亦已实施；Sensitivity 分类选择仍未实施。Interactive 只在会话开始时固定 Lookup 选择，查表结果的数值干预通过普通变量 Set/Hold/Unhold，不提供 LookupShock；详细 UI 见 [Lookup 参数与备选表 UI 设计](lookup-parameter-ui.md)，本文不把后续能力视为当前行为。

## 5. 持久化与 XMILE

### QDS

- 独立元素使用 `<alternatives default="...">`，每个 `<alternative key="..." name="...">` 包含一个 `<lookup>`；内联 Variable/Flow 仍只使用其子元素 `<lookup>`；
- kind 保存 continuous/extrapolate/discrete；x/y 分别保存等长数值列表；
- 旧独立单表 `<lookup>` 读取为 default/Default 单项集合；重复 key、空显示名、未知默认 key、空集合及新旧表示混用均明确拒绝；
- ElementSnapshot capture/apply/restore、复制粘贴和撤销/重做必须携带同一完整备选表集合；
- 非法或截断列表明确拒绝，不生成部分定义。

### XMILE

- 单备选表独立 Lookup 导出为 `<gf name>`，内联定义导出为所属 aux/flow 的 `<gf>`；多备选表无法无损表示时明确拒绝整个导出，不静默只写默认表；
- 优先使用 xpts+ypts 保留精确输入；导入 xscale+ypts 时按等间隔生成 x 容器；xpts/ypts 支持 `sep` 指定的单字符列表分隔符；
- kind 由 `<gf>` 的 type 属性映射，缺省为 continuous；不能识别的类型明确报错；
- yscale 属于显示范围，本阶段不进入核心计算模型；不把它误当作 y 数据；
- 保留既有方程、端点、布局和模型变量顺序，不为内联 Lookup 创建额外变量。

## 6. 测试与 profile

- 三种模式的端点、域内插值、域外夹取/外推、离散阶梯和非法定义；
- 独立 Lookup 调用、内联 aux/flow、数组逐元素、Euler/RK4、取消及非有限输入；
- 调用依赖、独立 Lookup 不单独输出、已有定义修改后复用 Plan 生效，内联添加/移除实际重编；
- QDS 多备选表与旧单表往返、非法选择身份、复制粘贴、undo/redo、XMILE xscale/xpts、独立/内联、多备选表导出拒绝和损坏输入；
- 开启 XMILE corpus，使用 SDXorg lookups、lookups_inline 等真实模型；
- 在 SimulationProfile 增加固定 Lookup 调用负载，比较 checksum、样本数、每步/每求值耗时，不设置超出需求的极限门槛。

## 7. 阶段边界

1. 核心值对象、Document 模型、编译/求值和测试；
2. QDS/XMILE 持久化、真实语料和 profile；
3. 全量 Release 后 Debug 回归后提交合并。

Lookup 图形编辑器、Vensim MDL Lookup 文本、WITH LOOKUP、Lookup Area/Invert/随机分布等扩展功能均不在本轮。

# Lookup 参数与备选表 UI 设计

状态：整体 UI 设计已评审；第 1 步（备选表管理编辑器、Lookup 参数角色/Current choice 和 Model Parameters 页）、第 2 步（可复用 ComboBox、单元素呈现、混合 Parameter Panel 和 Live）与第 3 步（Run 选择持久化、输入 tooltip、Apply/Compare Parameters）均已实施并完成专项测试、示例和 Profile。第 3 步 Release、Debug 全量均为 60/60。Monte Carlo Fixed/Weighted Choices 与 Sensitivity 分类情景对照均已按相应设计实施；Interactive 不提供 LookupShock，Lookup 选择在会话内固定，数值干预复用普通变量的 Set/Hold/Unhold。本文细化 [Lookup 参数与交互选择顶层设计](lookup-parameters.md) 第 2 阶段的 UI，不改变已经实施的命名备选表核心/QDS/普通 Run 语义。范围包括备选表管理、Lookup Model Parameter 声明与初始选择、基础选择控件、Live/画布呈现、Run tooltip、Apply/Compare。Sensitivity 分类配置见 [敏感性分析设计](sensitivity.md)，Monte Carlo 分类配置见 [Monte Carlo 分布计算设计](monte-carlo-analysis.md)。

## 1. 用户目标与主要流程

首版支持三条完整路径：

1. 在一个独立 Lookup 中建立 Low/Base/High 等命名备选表，编辑各自 X/Y 和 LookupKind，并指定非参数默认选择。
2. 把 Lookup 声明为 Model Parameter，在 Model Parameters 页、单元素控件或画布 Parameter Panel 中选择本次初始表；普通 Run、Live 重算和 Snapshot 固定该选择。
3. 从 Current Run 恢复数值与 Lookup Model Parameters，或在 Compare Parameters 中并列查看各 Run 的数值与命名选择。

不通过复制多个 Lookup 元素、修改调用方公式或把选择映射成数字来实现这些流程。

## 2. 统一术语与值权威

- 用户可见术语统一为 **Alternative**、**Default choice**、**Lookup Model Parameter** 和 **Current choice**。
- 非参数 Lookup 的 `defaultChoiceKey` 表示模型定义中的 Default choice；参数 Lookup 的同一字段表示下一次 Run 的 Current choice。模型中不增加第二份当前选择。
- choiceKey 是稳定身份，ComboBox、QDS、Run、Apply 和 Compare 都以它匹配；displayName 只负责显示。
- 所有编辑仍通过 DocumentController。Widget 不保存独立模型值，不用显示名反查执行表。
- Lookup 选择值变化在参数角色前后均保持时，不推进 definitionRevision/planRevision；备选表内容、身份、显示名、角色或非参数默认选择变化按顶层 revision 表处理。

## 3. Lookup 编辑器

### 3.1 布局

在现有 Lookup 页顶部增加备选表工具行，保留 Kind 和 X/Y SeriesTable：

```text
Name  [Demand Curve                    ]  Type [Lookup v]
      [x] Model parameter

Alternative [Base           v] [Add...] [Rename...] [Remove]
Kind        [Continuous       v]
[x] Default choice
┌─────────────────────────────┐
│ X                 Y         │
│ ...                         │
└─────────────────────────────┘
[Save...] [Load...]
```

- Alternative ComboBox 的 itemData 是 choiceKey，切换的是编辑器当前草稿项，不直接写 Document，也不做成可编辑 ComboBox 来混用选择和改名。
- Add... 询问新备选表名称并复制当前点表；Rename... 修改当前 displayName，二者都保留各自的稳定 choiceKey 语义。Remove 只删除当前草稿项。
- 非参数 Lookup 显示 **Default choice**；参数 Lookup 显示 **Current choice**。该复选框位于 Kind 下方并独立占一行，与 Alternative、Kind 的左缘一致，不缩进到 Kind 输入框下面。当前已选中的复选框保持选中且不可取消；其它项可选中它来改变选择，避免“无默认项”状态。
- 一组备选表也允许声明为 Model Parameter；ComboBox 只有一项时仍可查看和选择，不额外强制至少两项。

### 3.2 Add、Remove 与草稿切换

- Add... 在名称对话框中取得非空 displayName，复制当前备选表的 LookupDefinition，并生成当前集合内未使用的稳定 choiceKey，随后选中新项；不自动改变 Default/Current choice。复制有效点表比建立非法空表更适合作为编辑起点。
- Rename... 只修改当前 displayName，保留 choiceKey；两个名称对话框的 Cancel 都不改变草稿。
- Remove 删除当前草稿项，随后选中 Default/Current choice 对应项。最后一项时禁用；删除当前 Default/Current choice 时阻止并提示先选择另一项，不静默改选列表首项。
- 切换 Alternative 前校验当前 displayName 和 X/Y 表。无效时保持原选择并显示现有错误提示，不丢弃草稿，也不把无效数据写入其它项。
- 所有增删、改名、Kind、点表和 Default/Current choice 都是对话框局部草稿。OK 校验完整集合后以一个 ElementSnapshot 原子提交；Cancel 不产生命令。
- Save/Load 只作用于当前备选表点表，不改变 choiceKey、displayName 或选择状态。
- 重复 displayName 仍合法。若同一 Lookup 内出现重名，所有选择控件在重复项后追加 `[choiceKey]` 消歧；完整 key 同时放入 tooltip。

### 3.3 Model parameter 角色

- 独立 Lookup 的 Model parameter 复选框可用；内联 Lookup 不因此获得参数角色或备选表。
- 角色切换不清空备选表或选择。Lookup 不显示数值 Parameter range。
- 同一 OK 中若同时修改定义和选择，按组合编辑推进 definitionRevision；仅参数 Current choice 变化时不推进 revision。undo/redo 使用同一 before/after 分类。

## 4. Model Parameters 设置页

现有三类数值参数分组之后增加 **Lookup Tables** 分组，Type 过滤增加同名项：

```text
Model parameter                 Current value
Lookup Tables
  [x] Demand Curve              [High       v]
  [ ] Tax Curve                  Base
```

- 已声明参数的 Current value 单元格使用不可键入自定义文本的 ComboBox；未声明项只显示非参数 Default choice 文本，不能在该页冒充参数编辑。
- ComboBox 的当前草稿参与 Settings OK/Apply/Cancel，不在点击选项时绕过设置对话框写 Document。OK 将角色与选择按既有设置事务提交，Cancel 全部放弃。若最终仍勾选参数则应用其选择；若本次取消参数角色，则忽略选择草稿并保留原默认选择。
- 三类数值参数的声明和当前值显示保持现状，不顺带把该页改造成另一套 Slider 面板。
- Lookup 参数与数值参数共享搜索、勾选、undo/redo 和 QDS；筛选只影响可见性，不改变角色或选择。
- 本文已实施范围内 Sensitivity/Monte Carlo 仍只列数值参数，不为 Lookup 生成空白数值分布行。后续 Lookup 参数区的 Fixed/Weighted Choices 编辑器、choiceKey 权重和逐 Case 顺序见 [Monte Carlo 分布计算设计](monte-carlo-analysis.md) 与顶层 6.3 节；Lookup 不作为数值 DistributionKind。

## 5. 可复用参数控件

不往 `ModelParameterSlider` 内堆叠 Lookup 特判。建立统一的逻辑参数控件边界，分别使用数值 Slider 和 Lookup ComboBox：

- 数值变体保留现有 Range、步进、紧凑/普通布局、手势 undo 宏和刷新行为。
- Lookup 变体只包含当前名称/值呈现和 ComboBox；itemData 为 choiceKey，无最小值、最大值、步长或数值格式化。
- 用户通过 `activated` 提交一次选择；程序化刷新使用信号阻断，不能因 documentChanged 重建列表而再次写模型。
- 同一选择的重复激活不产生 undo 命令或 Worker。不同选择产生一条参数值命令，并同步所有实例。
- ComboBox 使用标准下拉/手型光标并直接处理鼠标，不把拖动转发给画布面板；名称、边框和空白仍用于拖动。

单元素编辑器与集中面板必须复用同一变体，不分别实现选择解析、写值和刷新算法。

实现上由 `ModelParameterControl` 定义共同的参数身份、只读门禁和刷新计数接口，`ModelParameterSlider` 与 `ModelParameterChoice` 分别实现数值和分类变体。`SliderGroupWidget` 只保存该共同接口并按当前元素类型创建变体，不保存另一份参数值。Lookup 变体的普通模式只显示 ComboBox，紧凑模式显示名称和 ComboBox；名称省略与完整 tooltip 由同一变体处理。集合刷新先阻断 ComboBox 信号，再按稳定 choiceKey 重建并恢复选择。

## 6. 单元素画布呈现

参数 Lookup 复用数值 Model Parameter 的输入强调色和两行布局：

```text
┌──────────────────────┐
│    Demand Curve      │
│         High         │
└──────────────────────┘
       [High        v]       单选且允许参数编辑时
```

- 未选中时也持续显示 Current choice；选中只显示控件，不清除元素上的选择文本。
- 非参数 Lookup 保持普通名称显示，不使用输入强调色，也不显示 Default choice 作为可调输入。
- 名称或选择过长时省略，tooltip 显示完整 Lookup 名、Current choice displayName 和 choiceKey。
- 单元素 ComboBox 沿用现有数值 Slider 的显示门禁、锚点、View/Layer 锁定和销毁规则；Interactive 会话中不显示普通 Model Parameter 控件。
- 角色移除后隐藏单元素控件并恢复普通 Lookup 外观；元素删除或文档 reset 时控件按现有 Scene 生命周期释放。
- Scene 对单元素只保留一个参数 Proxy。选中项在数值与 Lookup 变体之间切换时，先释放旧 Proxy/Widget，再创建目标变体；同类型刷新复用原实例。外部观察者不得长期保存控件裸指针，reset、Scene 析构和变体替换均按 QObject/QGraphicsProxyWidget 所有权释放。
- `VariableItem` 的参数显示使用统一的文本呈现：数值 Literal 格式化为数字，Lookup 使用重名消歧后的 displayName；二者共用两行几何、输入强调色和 tooltip，不增加第二套画布元素。Interactive 数值覆盖仍只作用于数值显示，不改变 Lookup 的 Document 当前选择。

## 7. 画布 Parameter Panel

### 7.1 命名与持久结构

用户可见的 **Slider Group / Slider Group Settings** 统一改称为 **Parameter Panel / Parameter Panel Settings**，工具栏位置、创建预览、连续放置、多实例、Layer/View、复制和八向缩放不变。

本期继续复用 `SliderGroupDefinition::Data::parameterIds` 和既有 QDS `<sliderGroup>`：EntityId 本身已能引用任意 Model Parameter，无需增加平行 panel 类型或第二套成员字段。内部类和 XML 是否改名属于独立结构重构，不在本 UI 功能顺带实施。

### 7.2 混合布局

```text
┌─────────────────────────────┐
│ productivity           1.00 │
│ [──────●─────────────────]  │
│ Demand Curve    [High     v]│
│ Tax Curve       [Base     v]│
└─────────────────────────────┘
```

- 数值参数继续使用现有两行紧凑 Slider；Lookup 参数使用单行“名称 + ComboBox”，不插入空 Slider 或 min/max 文本。
- 外边距 4px、行距 2px、无标题、无滚动条、不自动撑大及用户自行调整尺寸的规则不变。
- 设置对话框列出全部数值和 Lookup Model Parameters，仍按显示名排序和勾选保存；Lookup 项 tooltip 标明 Lookup Tables。
- 创建面板时，当前选择包含参数则加入这些参数，否则加入全部参数；数值和 Lookup 使用同一规则。
- 取消参数角色保留绑定但禁用该成员，显示名称和 `—`；恢复角色后按原 EntityId 重新可用。删除元素仍按既有级联移除绑定。
- Layer Locked 禁止选择和几何编辑；全局 Lock model 继续允许合法参数值编辑。Lookup 与数值成员使用相同门禁。

## 8. 普通 Run、Live 与 Snapshot

- 普通 Run 使用当前 Document 的参数选择，普通公式和 Run DataInitializer 共享同一 LookupValues。
- Live 中每次 ComboBox 选择都从 initialTime 建立一个新 Run，沿用同会话随机种子和 latest-wins；不重编 Plan、不重读外部分析文件，每个实际发布的新 Run 重新生成派生 Data。
- 快速连续选择时控件立即显示 Document 最新选择，旧 Worker 结果不得把控件或图表回滚到旧选择。
- Live 直接复用 `SimulationController` 的不可变 Request、协作取消、generation 和线程退出等待，不为 ComboBox 增加执行通道或回调。每次准备 Request 都固定最新 SimulationLookupValues；只有 generation 和 TaskKind 仍匹配的完成通知可以发布 Live。控件只监听 Document，不监听 Worker 完成来回写选择。
- Live Snapshot 固定数值 Literal 和 Lookup 选择身份/显示名；Snapshot 不内嵌完整 Lookup 表集合或派生 Data。
- 非参数 Default choice 的模型编辑仍属于定义变化，不按参数控件处理。

## 9. Run tooltip、Apply 与 Compare Parameters

### 9.1 Run 输入 tooltip

在现有 Literal Values tooltip 后增加 **Lookup parameters** 小节：每个参数显示元素名和当次 choice displayName，item 身份由 choiceKey 确定。与当前 Document 的 choiceKey 不同时使用既有差异强调色；重名项使用 3.2 节消歧规则。非参数 Lookup 表内容和未选择备选表不展开到 tooltip。

`SimulationRun` 使用有序 `SimulationRunLookupChoice{lookupDisplayName, lookupNameKey, choiceKey, choiceDisplayName}` 值记录作为唯一选择元数据；Request 固定该列表，withMetadata、改名、Live Snapshot 和 Interactive 初始输入都保留它。`.qdsrun` 读写同一列表，缺少选择记录与未知 choiceKey 是不同状态，不用空字符串或列表首项猜测。

Run 输入 tooltip 由共享 `RunInputTooltip` helper 生成，Canvas Chart 图例、Run results 数据集和 Run Manager 的 Loaded 条目复用；有当前 Document 时计算差异颜色，无当前 Document 时只展示历史记录。不得分别维护不同的选择解析规则。

### 9.2 Apply Model Parameters from Run

入口仍位于分析结果 Run 列表右键，不增加菜单项：

- 仅 Loaded Current Run 且无 Busy/Interactive 冲突时可用。
- 数值和 Lookup Model Parameters 一次原子应用、一次 undo/redo；状态行计数是两类实际变化值的总数。
- 仅参数 Current choice 的应用不推进 revision，不自动创建 Run；no-op 不产生命令。
- 当前模型与 Run 按 nameKey、参数角色和稳定身份匹配。匹配 Lookup 的已记录 choiceKey 在当前集合不存在时，整个 Apply 失败并说明原因，不部分写入数值参数，也不回退到默认表；来源 Run 完全没有该 Lookup 记录时与缺失数值记录一样保持当前值不变。
- `DocumentController::applyModelParameterValues()` 在同一预检、ChangeSet、回滚和通知边界中接收数值与 Lookup choice 两组输入，跨类型重复 EntityId 或非法 choice 均在写入前拒绝。SimulationController 只负责从 Run 匹配值，不逐项调用公开写入口。

### 9.3 Compare Parameters

Compare 页继续采用已约定的 Current Run 参数并列比较，不扩张成完整 Runs 差异分析：

```text
Parameter       Unit       Base Run       High Run
Growth rate     1/year     0.10           0.10
Demand Curve               Base           High
```

- 每个勾选 Run 一列，行来自当前模型的数值与 Lookup Model Parameters；不设置基准 Run，不增加 Difference、选择均值或数值分位数。
- Lookup 单元格显示 choice displayName，tooltip 显示 choiceKey；缺失记录显示 `—`，不能映射为 0。
- Outdated/External/Unknown Run 可以保留列名和 `(older model)` 等状态，但不列参数值，并在状态行说明模型定义变化后无法比较。
- Live 仅在满足 Current 门禁时作为首列；关闭后移除。完整 Lookup X/Y 差异、公式 Diff 和跨定义时间序列统计仍由独立后续功能处理。
- `RunsCompareModel` 以当前 Document、Run 列表和 SimulationController 的统一 revisionStatus 为输入，在 reset 时计算行与单元格；不再使用历史变量并集、前两个 Run、首样本值或 Difference。每行保存两类参数的类型化身份和已解析显示值，paint 不反复扫描 Document。Compare 页在表格上方显示不可比较的 Outdated/Unknown Run 名称及原因。动作和页签用户可见名称统一为 **Compare Parameters**，内部 objectName 暂不变。

## 10. 状态与错误矩阵

| 场景 | 单元素/面板控件 | 模型与结果行为 |
| --- | --- | --- |
| 非参数 Lookup | 不显示参数控件 | 编辑器可修改 Default choice，定义变化使旧 Run Outdated |
| 参数 Lookup，单备选表 | ComboBox 可用但只有一项 | 合法参数；重复选择为 no-op |
| 参数角色移除 | 隐藏/禁用并保留面板绑定 | 角色定义变化；不删除备选表 |
| Layer Locked | 禁止选择和面板几何 | Document 不变 |
| 全局 Lock model，非 Live | 允许选择，禁止结构编辑 | 只修改当前参数值，不自动创建 Run，Plan 不变 |
| Live | 允许选择，禁止结构编辑 | 每次有效选择触发新 Run latest-wins，Plan 不变 |
| Interactive | 普通参数控件隐藏 | Lookup 选择固定；仅普通数值变量使用 Set/Hold/Unhold |
| 删除非默认项 | 编辑器允许并保留其它草稿 | 集合仍有有效 Default/Current choice |
| 删除默认项或最后一项 | 编辑器阻止 | 不静默改选，不发布空集合或无默认项集合 |
| Run choiceKey 缺失 | Apply 整体失败；Compare 显示 `—` | 不写部分参数，不猜测替代表 |
| reset、View 切换、Worker 收尾 | 按现有 Scene/Session 生命周期刷新或释放 | 旧结果不改写新选择 |

## 11. 测试与 Profile

### 11.1 测试

- 编辑器：Add/Rename/Remove 及名称对话框 Cancel、最后一项、默认项删除、重名消歧、choiceKey 保持、Default/Current choice 左对齐、无效点表切换、Cancel、OK 原子 undo/redo、角色与选择组合修改。
- Model Parameters 页：筛选、勾选前后 ComboBox、OK/Apply/Cancel、数值参数行为不变、QDS 重开。
- 真实画布控件：程序化刷新不写值、真实下拉弹出列表鼠标选择与用户 activated 一次命令、多面板/多 View 同步、非选中当前选择、长名/重名、Layer/Global Lock、角色移除和元素删除；ComboBox 弹出容器及视图不转发为面板拖动。
- Live：连续选择 latest-wins、编译数和外部读取数不变、每次实际 Run 的派生 Data 使用对应选择、随机种子和 Snapshot 固定。
- Run：`.qdsrun` 重开、tooltip key/显示名、Apply 全成或全败、Compare 多数值/分类列、缺失 key 和 Outdated。
- reset、Controller/Scene/Widget 不同销毁顺序、旧 Worker 收尾和隐藏结果对话框不悬挂更新。

### 11.2 Profile

扩展现有 `profile-lookup-state`、`profile-live-simulation` 和 `profile-slider-groups`：

- 10 个混合 Parameter Panel、每面板 20 个参数，记录实际控件数、分配、目标/非目标刷新次数和面板重建次数。
- 30 次 Lookup Live 选择，记录选择解析、DataInitializer、发布数、Worker 代数、Plan 编译数、外部读取数和 checksum。
- 多 Run Compare 只重建参数表，不读取 Lookup 文件、不复制完整备选表集合；记录行/列数、分配和重复名称解析。

没有热点证据时不增加虚拟控件、长期选择缓存或跨 Run 派生 Data 共享。完成实现后仍执行 Release 后 Debug 全量回归，并停止等待审核。

## 12. 实施边界

建议按单一功能门禁垂直拆分并分别评审：

1. 备选表管理编辑器、Lookup 参数角色/Current choice 和 Model Parameters 页。
2. 可复用选择控件、单元素呈现、混合 Parameter Panel 和 Live。
3. Run 选择持久化、tooltip、Apply 和 Compare Parameters。

本设计不实现内联 Lookup 多备选表、任意运行时 X/Y 编辑、Sensitivity 分类抽样、完整 Runs 差异分析或 Parameter Panel 通用 Widget 容器；Monte Carlo 分类抽样由 MC 设计和独立编辑器实现。Interactive LookupShock 已明确取消，不属于后续实施范围。

# Model Parameters 顶层设计

状态：顶层设计已定稿。本文固定模型语义和用户可见行为；Core、持久化和 UI 的实现边界见 [Model Parameters 实现设计](model-parameter-implementation.md)。

## 1. 功能定位

**Model Parameters / 模型参数**是用户逐元素声明的模型角色，用于回答：

> 哪些量可以独立于模型内部计算，由用户调节，或作为敏感性分析、Monte Carlo 的扰动参数？

当前版本支持三类参数目标：

- 无维度的有限数值 Literal Variable 主公式。
- 无维度 Stock 的数值 Literal initialEquation，即初始值参数。
- 无维度 Constant Flow 的数值 Literal 主公式，即固定流量参数。

数值 Literal 只是技术前提，不自动代表业务上的参数角色。Model Parameter 是用户的显式声明，不是由当前公式反推出来的临时状态。本文的合法 Literal 均指有限数值；NaN、Inf、数组 Literal 和字符串不属于本功能。

### 1.1 Model Parameters 与 Literal Values

`literalValues` 是执行和结果追溯所需的完整 Literal 数值表，`modelParameters` 是其中由用户显式声明为外部可调输入的子集。非参数 Literal 是模型固定定义，不因被放入运行时值槽就变成用户输入。二者不能合并：只保存参数会漏掉非参数固定定义；把所有 Literal 都视为参数会重新引入“Literal 自动成为参数”的旧语义。

| 元素 | literalValues | modelParameters | 原因 |
| --- | --- | --- | --- |
| Literal Variable，已声明为参数 | 包含 | 包含 | 可用 Slider、Sensitivity、Monte Carlo |
| Literal Variable，未声明为参数 | 包含 | 不包含 | 属于模型固定定义，其数值修改推进模型定义 revision |
| 数值 Stock 初值，未声明为参数 | 包含 | 不包含 | 属于固定初始定义，其数值修改推进模型定义 revision |
| Constant Flow，未声明为参数 | 包含 | 不包含 | 属于固定流量定义，其数值修改推进模型定义 revision |
| 普通公式 Variable/Flow | 不包含 | 不包含 | 由公式逐点计算 |
| 非 Literal Stock 初值 | 不包含 | 不包含 | 由 initialEquation 初始化 |

- `literalValues` 服务执行和结果追溯：Runner、Live、实验 Case、Snapshot 和 `.qdsrun` 都需要完整 Literal 值。
- `modelParameters` 服务界面和分析资格：决定哪些值可以出现在元素 Slider、画布 Slider 面板、Sensitivity 和 Monte Carlo 中。
- 参数角色变化属于模型定义变化，推进 `definitionRevision` 并使旧 Run 成为 Outdated，但 Plan 不保存角色，`planRevision` 不变；仅角色变化不触发 Live 重算。
- 实际 Model Parameter 数值变化只需建立新的 `literalValues` 快照并复用 Plan，不推进任何 revision，也不使旧 Run 过期；`evaluationRequired` 通知驱动 Live。
- 非参数 Literal 数值变化推进 `definitionRevision` 并使旧 Run 过期，但 `planRevision` 可保持不变并复用值槽；同样发出 `evaluationRequired`。

### 1.2 Lookup 参数扩展

Model Parameter 的长期语义不限于数值 Literal：具有多组命名备选表的 Lookup 也可声明为 Model Parameter，其输入值是当前选中的表，用户通过下拉框切换。这样数值参数使用 Slider、Lookup 参数使用命名表选择，公式和逻辑 Lookup 身份均不改变。

该扩展依赖 [Lookup 参数与交互选择顶层设计](lookup-parameters.md)。独立 Lookup 的 Model Parameter 角色、Current choice、备选表管理编辑器和 Model Parameters 设置页已实现；仅 Current choice 变化与数值参数值变化一样不推进双 revision。Lookup 不使用数值 Parameter range，Sensitivity/Monte Carlo 分类扰动、Live/Parameter Panel 和 Apply/Compare 仍属后续阶段。

## 2. 核心不变量

```text
Model Parameter = true
→ 目标必须是无维度有限数值 Literal
→ 可以提供 Slider，并可作为 Sensitivity/Monte Carlo 参数

Model Parameter = false
→ 不提供元素 Slider，也不能加入画布 Slider 面板
→ 不作为 Sensitivity/Monte Carlo 扰动参数
```

- Model Parameter 是固有角色；只有用户显式声明或取消声明时才改变。
- 公式变为非 Literal 不得自动删除参数角色，因为这条路径本身不允许发生。
- 非参数元素即使当前是数值 Literal，也没有任何 Slider 入口。
- 非参数 Literal 仍按当前公式作为普通固定值参与 Run，普通数值语义不变。
- 交互式仿真不再使用逐元素 `interactive` 属性；全部合法标量都可直接 what-if。Model Parameter 不控制该编辑资格。

## 3. 公式编辑约束

参数约束由 Core 和公式编辑器共同保证，不能只依赖界面提示。

### 3.1 已声明 Model Parameter

- 可以修改数值 Literal 的值和 Parameter range。
- 输入非 Literal 公式、增加数组维度或切换到不支持的目标类型时，拒绝提交并保持 Document 不变。
- 提示应明确：`Model parameters must use a scalar numeric literal equation. Clear Model parameter first.`

### 3.2 显式退出参数角色

用户确实要把参数改为派生元素时：

1. 在公式编辑器中取消 Model parameter。
2. 再输入非 Literal 公式或切换目标类型；两步可以在同一次 OK 中原子提交。
3. Parameter range 按第 5 节删除，相关画布 Slider 面板/实验配置按第 7 节失效。

参数角色不会因为误改公式而悄悄消失；只有明确的取消声明动作才会使相关分析配置失效。

### 3.3 非参数元素

- Literal ↔ 非 Literal 自由编辑。
- 不会因为变成数值 Literal 就自动覆盖用户已经明确的“非参数”选择。
- 新建原生元素默认非参数；用户在公式编辑器或总配置页中显式声明。
- 兼容导入的默认声明只按第 6 节执行，不作为后续公式编辑的推导规则。

## 4. 两个一致编辑入口

### 4.1 Simulation Settings → Model Parameters

新增模型级 **Model Parameters** 页：

- 按 Literal Variables、Stock Initial Values、Constant Flows 分组。
- 列出当前符合技术前提的目标，逐项显示名称、类型、当前值和 Model Parameter 复选框。
- 支持搜索和类型筛选，用于批量查看与设置。
- 配置属于 Document，保存 QDS 并支持 undo/redo；不是 App 全局偏好。
- 页面只编辑参数声明，不修改公式、Parameter range、Sensitivity Range 或 Distribution。

### 4.2 公式编辑器公共属性区与 Parameter range

- Name/Type 下方的公共属性区提供 `Model parameter` 复选框，不再提供逐元素 Interactive 权限复选框。
- `Model parameter` tooltip 说明它用于普通画布/Live Slider 与 Sensitivity/Monte Carlo，并要求标量数值 Literal；它不控制交互式仿真的当前值编辑资格。
- 现有 Simulation range 页重构并更名为 **Parameter range**，只包含 Minimum/Maximum/Step，不承担参数角色声明，也不增加平行范围页。
- `Model parameter` 勾选后启用 Parameter range，并执行数值 Literal 约束。
- 控件状态由对话框中待提交的公式决定：待提交公式不是合法 Literal 时不能新声明参数，但可继续编辑公式；改成合法 Literal 后即可声明。
- 已经是参数时，待提交非 Literal 会显示第 3 节错误并阻止 OK；用户无需切换 Tab 即可取消 `Model parameter` 后提交。
- 取消勾选后不再提供 Slider，Parameter range 页禁用但不隐藏，避免对话框尺寸跳动。
- Model parameter 对 Data/Lookup 禁用；从参数 Variable 切换类型时可在同一次 OK 中取消参数声明。
- 总配置页与公式编辑器操作同一参数属性、同一 Controller 和同一 ChangeSet/undo 机制，不保存第二份状态。

## 5. Parameter range 生命周期

采用删除而不是保留失效配置的 KISS 规则：

- 声明 Model Parameter 时，根据当前数值生成默认 Parameter range；用户可以在同次编辑中修改。
- 参数声明保持期间，数值变化仍沿用现有 range 保留/超范围重建规则。
- **取消 Model Parameter 时删除 Parameter range**，即使公式暂时仍是 Literal。
- 重新声明时生成新的默认 range，不恢复上次自定义值；undo/redo 可以恢复取消前的完整状态。
- 非参数元素不保留隐藏的、不可用的 range 配置。
- 因而不存在“非参数但 range 仍可编辑”或“非 Literal 仍携带旧 range”的状态。
- Parameter range 只描述参数的 Slider 调节范围；Sensitivity Range 和 Monte Carlo Distribution 由各自分析配置决定，声明参数不自动生成扰动范围或分布。

## 6. 新建、QDS 与 MDL/XMILE 转换

### 6.1 原生新建

- 新建 Variable、Stock、Flow 默认 `modelParameter=false`。
- 用户在公式编辑器中输入合法 Literal 后，可在同一次 OK 中声明 Model Parameter 并设置 range。
- 未声明的 Literal Variable 不自动出现 Slider；这是显式参数语义，而不是旧 Constant 自动识别的延续。

### 6.2 QDS

- 当前 QDS 完整保存参数声明和有效 Parameter range。
- 不设计旧 QDS 专用迁移，也不保留旧 literal 面板成员到新参数成员的兼容层；当前格式只使用一种权威表示。
- QDS 若显式包含“参数=true 但公式非 Literal/为数组/非有限值”或“非参数仍带 range”，必须报告文件非法，不能静默改写为另一套模型状态。

### 6.3 MDL/XMILE 导入

导入时自动完成技术分类和兼容默认声明：

| 导入目标 | Model Parameter 默认 | Parameter range |
| --- | --- | --- |
| 无维度有限数值 Literal Variable | true | 保留 MDL 已有合法 range，否则生成默认 range |
| 有限数值 Stock 初值 | false | 不生成；声明时再生成 |
| 有限数值 Constant Flow | false | 不生成；声明时再生成 |

- 数组、复杂公式、Data、Lookup 不误转。
- MDL/XMILE 没有逐元素 Model Parameter 标准字段，不能据此猜测 Stock/Flow 的参数角色。
- Stock/Flow 的外部 range 语法不在本功能中转换，现有未保留警告不得静默吞掉。
- XMILE 导出不写私有 parameter/range 字段；重读时按上表重新应用默认规则，因此参数声明只保证 QDS 往返。

## 7. 参数控件、Sensitivity 与 Monte Carlo

### 7.1 元素控件与画布 Parameter Panel

- 元素 Slider 只对 Model Parameter 在 Lock + 单选时显示。它采用两行布局：上行为 Slider，下行为 Minimum / Current value / Maximum；选中元素自身已经显示名称和参数值，因此 Slider 内不再显示名称或第二份紧凑当前值。画布面板专用的名称/紧凑当前值控件在元素 Slider 模式中必须隐藏，不能作为未加入主布局但仍可见的子控件叠加显示。
- Lookup Model Parameter 在相同 Lock + 单选门禁下使用元素 ComboBox；未选中元素持续显示重名消歧后的 Current choice，不使用数值 range 或 min/max 文本。
- 画布 Parameter Panel 新建和 Settings 只列出 Model Parameters；数值成员使用“名称 + 当前值 / Slider”的紧凑两行布局，Lookup 成员使用单行“名称 + ComboBox”，均不受元素控件模式影响。
- 同一参数可出现在元素控件、多个面板和多个 View 中，共享同一 Document 当前值；数值参数另共享 range，Lookup 使用稳定 choiceKey。
- 取消参数声明后，既有 Parameter Panel 成员保留但显示不可用并禁止编辑；恢复声明后可重新使用，不静默删除成员。
- 参数 Stock/Constant Flow 在普通画布上以现有参数强调色持续显示初始值/固定流量，未选中时也可见，数值字号不缩小；非参数元素不使用参数专用外观。
- 非参数元素没有任何绕过入口。

### 7.2 Sensitivity 与 Monte Carlo

- 只有 Model Parameters 能作为扰动参数。
- 用户仍需逐项设置 Range/Distribution；声明参数不表示自动扰动整类元素。
- 未声明的 Literal 只作为固定基准值进入每个 Run/Case。
- 取消参数声明后，既有 Range/Distribution 不删除，但参数配置明确失效；新批次必须让用户恢复声明或移除参数，不能静默跳过后执行。
- 历史 Run 和已发布实验结果保持不变。

### 7.3 普通 Run 与 Live

- Model Parameter 角色声明推进 `definitionRevision`，旧 Run 成为 Outdated；Plan 不保存角色，`planRevision` 不变。仅角色变化不改变数值，不触发 Live。
- Parameter range 修改不改变普通 Run 数值语义，不使 Plan/Run 失效，也不触发 Live。
- 三类 Model Parameter 的纯 Literal 值变化均复用 Plan，不推进任何 revision，也不使旧 Run 过期；`evaluationRequired` 通知触发 Live。
- 非参数 Literal 数值变化属于模型固定定义编辑：推进 `definitionRevision`、旧 Run 过期，`planRevision` 可保持不变并复用 Literal 值槽；同样发出 `evaluationRequired`。
- 普通 Worker 的请求不可变，元素控件和 Parameter Panel 只影响后续 Run。
- Live 修改数值或 Lookup Model Parameter 都从 initialTime 完整重算，并为新 Run 准备对应派生 Data；分类 Sensitivity/Monte Carlo 仍属后续阶段。

## 8. Run 与结果解释

- Runner 仍需要本功能三类目标中的全部无维度有限数值 Literal 固定值，包括非参数 Literal，以保证计算和复现；Model Parameters 只是可扰动子集。数组和其它 Literal 继续走各自既有执行路径，不被此集合隐含扩张。
- Stock 初值只在初始化时应用一次；Constant Flow 在整个 Run 固定。
- Run、Snapshot 和 `.qdsrun` 保存完整实际 Literal Values 及其类型，以及 Lookup Model Parameters 的稳定 choiceKey/displayName，用于结果解释和追溯。
- Tooltip 可以展示全部 Literal Values；Sensitivity/Monte Carlo 结果明确哪些 Model Parameters 被扰动。
- Compare Parameters 对 Current Run 比较当前 Document 声明的全部数值与 Lookup Model Parameters，包括 Literal Variable、Stock 初值、Constant Flow 和命名 Lookup 选择；非参数 Literal、Outdated 和 External/Unknown 不列值。

## 9. 顶层验收场景

定稿后的实现设计必须至少覆盖：

1. 新建 Literal 默认非参数，无任何 Slider。
2. 在总配置页或公式编辑器声明后，元素 Slider 与画布 Slider 面板立即可用。
3. 参数元素直接输入非 Literal 被拒绝；显式取消声明后允许并删除 range。
4. 非参数 Literal 不出现在画布 Slider 面板、Sensitivity 或 Monte Carlo 参数候选中。
5. 取消声明后既有画布 Slider 面板/实验配置保留但失效，恢复声明后可用。
6. MDL/XMILE 的三类 Literal 按第 6 节自动转换，复杂公式不误转。
7. Stock 初值只应用一次，Constant Flow 整个 Run 固定，三类纯值修改均复用 Plan。
8. 两个配置入口、QDS、undo/redo 和历史 Run 始终一致。
9. 全部合法标量均可直接进行交互式当前值编辑，不需要或不受 Model Parameter 权限标记影响。
10. 当前 QDS 的显式非法参数/range 状态明确拒绝，不设置旧 QDS 专用迁移验收。
11. 参数声明、range 和公式在复制、undo/redo、文档重开后保持同一不变量。

## 10. 非目标与后续实现门禁

非目标：非 Literal/数组参数、Interactive 联动、Boundary Check、Scenario 事件、Input Grid 扩展、通用参数扫描 UI、完整 Runs 差异分析、XMILE 私有扩展。

本顶层设计评审通过后，下一步先重新提出 Core 表示、Plan 输入、I/O 迁移和两类 Slider 的实现方案及测试/profile 计划；不得直接在此前已撤销的局部代码尝试上继续打补丁。实施仍须独立提交、完整测试、profile、Release 后 Debug 全量回归，并在完成后停止等待审核。

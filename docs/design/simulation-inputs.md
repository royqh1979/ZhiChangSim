# Simulation Initial Inputs 设计边界

状态：后续功能的已确认语义，尚未排期实施。本文只记录初始输入与 Live、Interactive、Boundary Check 的边界，不授权随当前 Simulation Assertions 一并实现。

## 1. 功能定位

**Initial Inputs / 初始输入**是用户在 Run 开始前设定、并在单次仿真过程中保持固定的标量输入。Slider 是这些输入的编辑方式之一，不是运行中当前值覆盖机制。

未来可纳入初始输入的对象仅限：

- 无维度数值 Literal Variable，即现有 Constant Slider。
- 无维度 Stock 的数值 Literal initialEquation。
- 无维度且整个公式为数值 Literal 的 Flow。

数值 Literal Flow 虽然在数学上整个 Run 都是恒定流量，仍只属于运行前初始输入；这不赋予它在时间推进过程中动态调值的语义。

## 2. 固定输入语义

- 普通 Run 一旦建立不可变 Request，全部初始输入在该 Run 内固定，活动 Worker 不得被 Slider 就地修改。
- 非 Live 状态下修改 Slider，只改变 Document 和下一次 Run 的输入，不重写当前或历史 Run。
- Live 中修改初始输入会触发 latest-wins 的完整重算，新 Run 必须从 `initialTime` 开始，不得从当前时间续算，也不得把新 Flow 值只接入下一 DT。
- Snapshot 和命名 Run 必须冻结当次全部初始输入；后续 Slider 修改不改变历史结果。
- 初始输入不等于 `interactive` 属性。数值 Stock 初值或数值 Literal Flow 可编辑为初始输入，不因此获得 Interactive 当前值编辑资格。

## 3. 不纳入的对象

- 非 Literal Stock 初值：其值由公式和依赖决定，日常 Slider 不得静默绕过公式。需要调参时应显式建立数值 Literal Variable，并让 Stock initialEquation 引用它。
- 非 Literal Flow 或 Variable 的所谓“初始值”：它们没有独立于公式的初始状态，下一求值点仍由公式计算。
- Data、Lookup、数组及其它结构化输入：不伪装成单一标量 Slider。
- Input Grid 对复杂 Stock 初值的数值覆盖是专门的场景试验输入，不表示该 Stock 因而在日常画布上获得 Slider。主动时变干预不属于 Initial Inputs，由独立的 [Scenario Analysis](scenario-analysis.md) 结构化事件定义。

## 4. 与 Interactive 当前值的区别

Interactive 手动输入只修改当前会话状态：

- Stock 当前值替换当前状态，并作为下一步积分的新状态。
- Variable/Flow 当前值只在当前实际 DT 保持，前进后释放并恢复公式。
- 初始输入 Slider 不执行上述操作；Interactive 活动会话继续禁止 Document/初始输入修改。
- Interactive 的就地 Textbox 或未来当前值 Slider 必须通过 `setCurrentValue()` 和编辑日志提交，不得复用初始输入的 Document 写回通道。

因此“初始输入可编辑”和“允许交互式当前值编辑”是两个独立属性，不互相推导。

## 5. Input range 与 Boundary Check

扩展后，Stock/Flow 可以同时拥有两种范围，语义不得合并：

- **Input range**：用户通过 Slider 调整初始输入时使用的控件范围。
- **Boundary Check**：仿真过程中实际元素值的合法范围，并决定 Flow 单/双向箭头。

例如 Stock 的 Input range 可以限制初始 Population 的调参区间为 0…2000，而 Boundary Check 独立要求整个 Run 中 Population 始终位于 0…1500。前者不是运行期断言，后者也不是 Slider 控件范围。

公式编辑器未来可并列提供 Formula、Input range、Boundary Check 三页。Input range 的适用对象是第 1 节列出的 Literal 输入；Boundary 继续服务非 Constant Variable、Stock 和 Flow。两者在 Stock/数值 Literal Flow 上同时可用，不再沿用“仅 Constant Variable 有 Slider，所以两页天然互斥”的旧假设。

现有 `SimulationRange` 数值结构可以复用，但必须按输入目标区分 Variable 当前公式、Stock initialEquation 和 Flow 当前公式，不能用一个无目标字段同时覆盖多个公式。

## 6. 执行与结果边界

未来实施时应把三类值都作为 Run 的不可变输入，而不是运行期 AST 修改：

- Literal Variable 继续复用现有 `SimulationLiteralValues`。
- Stock 初值与 Literal Flow 需要按目标类型区分的输入表；不得塞入 Variable 值表冒充 Constant，也不得通过 Interactive 当前值通道实现。
- 对 Literal Stock 初值，只跳过对应 initialEquation 的数值读取并使用输入值；对 Literal Flow，整个 Run 固定使用该输入并跳过其数值公式任务。
- 三类输入仍共享同一 SimulationPlan、Euler/RK4、采样、断言和结果发布路径。输入值变化不重编译，输入目标或公式类型变化仍按结构变化处理。
- Run 元数据、tooltip、Snapshot、Input Grid 和未来参数扫描统一读取完整初始输入集合，不分别维护互相遗漏的输入清单。

## 7. 后续验收边界

实际排期时另行细化 UI 和实施批次，至少验证：

- 三类输入在普通 Run 中固定，活动 Request 不被 Slider 改写。
- Live 修改始终从 initialTime 重算，不存在当前时间接续或单步 Flow 注入。
- Stock 复杂初值、非 Literal Flow/Variable 和数组不提供初始输入 Slider。
- Input range 与 Boundary 在 Stock/Literal Flow 上独立持久化、编辑和撤销。
- Interactive 当前值与初始输入互不写回，Backward 重放不混入 Document Slider 修改。
- Snapshot/命名 Run 完整保存新增输入，历史 tooltip 和重载结果一致。
- Profile 证明纯输入值变化复用 Plan，没有新增逐步名称查询、解析或重复编译。

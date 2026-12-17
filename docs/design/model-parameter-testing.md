# Model Parameters 语义与测试矩阵

状态：当前实现验收基线；术语重构不得改变这些行为。测试采用等价类与边界值设计，不以语句或判定覆盖率为目标。回归用例必须保留；需要改变预期时，必须能指向已定稿的新语义，不能仅因当前代码结果不同就修改。

## 1. 核心等价类矩阵

以下“可声明”表示满足 Literal 技术前提，仍需用户显式声明；非参数在任何情况下都没有 Slider。

| 目标类型 | 公式/参数状态 | 元素 Slider | 画布 Slider 面板 | 公式编辑器与运行语义 |
| --- | --- | --- | --- | --- |
| Variable | 非 Literal，非参数 | 无 | 不可加入 | 允许表达式；按公式求值 |
| Variable | 合法 Literal，非参数 | 无 | 不可加入 | 可声明；固定值参与 Run |
| Variable | 合法 Literal，参数 | 有 | 可加入 | 可改值；直接输入非 Literal 被拒绝 |
| Stock 初值 | 非 Literal，非参数 | 无 | 不可加入 | 允许表达式；按初始化依赖求值 |
| Stock 初值 | 合法 Literal，非参数 | 无 | 不可加入 | 可声明；固定初值参与 Run |
| Stock 初值 | 合法 Literal，参数 | 有 | 可加入 | 只在初始化时应用一次，后续不得重置 |
| Flow | 非 Literal，非参数 | 无 | 不可加入 | 允许表达式；逐点求值 |
| Constant Flow | 合法 Literal，非参数 | 无 | 不可加入 | 可声明；固定值参与 Run |
| Constant Flow | 合法 Literal，参数 | 有 | 可加入 | 整个 Run 固定，不在某个 DT 临时注入 |
| 数组 Stock/Variable/Flow | 任意，非参数 | 无 | 不可加入 | 不建立标量参数，不以首元素代替 |
| Data | 任意 | 无 | 不可加入 | 不提供参数角色或交互式当前值编辑 |
| 独立 Lookup | 命名备选表，参数 | 无 | 当前仅 Definition Editor/Model Parameters 页可选择 | Current choice 是分类初始输入；无数值 Range，不是 Interactive 当前值 |
| 非参数/内联 Lookup | 任意 | 无 | 不可加入 | 非参数默认选择属于定义；内联 Lookup 不支持参数角色 |
| 保留配置 `noise_seed` | 任意 | 无 | 不可加入 | 不作为普通模型参数 |

Lookup Model Parameter 的初始 Current choice 已实施，不进入现有数值 Range、Sensitivity/Monte Carlo 数值扰动或 Apply/Compare；Live、Parameter Panel 和分类实验是后续扩展。仅选择变化的 undo/redo、QDS、普通 Run、Plan 复用和旧 Run 不过期必须纳入本矩阵。

元素 Slider 还必须同时满足 Lock、单选和 `canEditFromCanvas()`。画布 Slider 面板的新建候选只含 Model Parameter；既有成员失效时保留并禁用，恢复声明后重新可用。

## 2. Literal 与参数状态转换

至少覆盖：

1. 新建 Variable/Stock/Flow：默认非参数，无 range、无 Slider。
2. 非参数 + Literal → 声明参数：生成默认 range，两个 Slider 入口立即可用。
3. 参数 + Literal 值修改：range 内保留原 range，Plan 不重新编译。
4. 参数 + 新值超出 range：按新值重建默认 range，拖动期间手势 range 不跳动。
5. 参数 + 非 Literal：Core/applyDefinition 和公式编辑器均拒绝，公式、角色、range 不变。
6. 取消参数 + 同次改为非 Literal：原子成功，range 删除，Slider 消失，面板成员失效。
7. 非参数 + Literal ↔ 非 Literal：允许；不会自动覆盖用户明确的非参数选择。
8. 取消参数后重新声明：生成新默认 range；undo/redo 恢复取消前角色、公式和自定义 range。
9. 参数增加数组维度或切换到 Data/Lookup：拒绝，除非同次显式取消参数；公共 Checkbox 在类型切换时仍可取消。
10. 重命名、复制、跨 View/文档粘贴、删除和文档 reset：目标身份与面板成员关系保持既定规则。

## 3. 数值边界

- Literal 值：0、负值、带显式正负号、科学计数法、最大可接受有限值；NaN/Inf 拒绝声明。
- Range：`min<max`、合法 `min=max`、0 跨度下的 Slider 安全、负区间、跨零区间。
- Step：正常步长、极细但合法步长、0/负数/NaN/Inf 拒绝。
- 当前值：等于 min、等于 max、范围内、范围外；范围外触发默认 range 重建。
- 参数集合：0 个、1 个、多类型混合、同参数多面板/多 View。
- 时间：Stock 初值在 initialTime、Euler/RK4、最后短步和多次 Forward/Backward 中不得被重置。

不追求所有字段的笛卡尔积；优先使用风险驱动的两两组合和上述显式高风险交互。

## 4. 界面与生命周期

- 元素 Slider：未 Lock、多选、不可编辑 Layer、元素删除时不出现；Stock/Flow 锚点与数值行不重叠。
- 画布 Slider 面板：空面板、混合类型、同参数多实例、设置筛选、复制、Layer Locked、全局 Lock、QDS 往返。
- 公共属性区：Model parameter 的 tooltip 和中文翻译完整，Data/Lookup 不可用；不存在逐元素 Interactive 权限复选框，全部合法标量都可进行交互式当前值编辑。
- 生命周期：Controller/Scene 不同销毁顺序、运行中修改下一次输入、Live latest-wins、历史 Run 不被改写。
- 不设置语句覆盖目标；真实 GUI 测试继续遵循真实 View、完整鼠标坐标和 stderr 日志规则。

## 5. 实验、Run 与导入

- Sensitivity：只有显式 Model Parameter 被扰动；Literal 非参数保持固定基准；混合 Stock 初值/Constant Flow 的上下 Run 数值正确。
- Monte Carlo：混合参数的 Range/Distribution 可保存和执行；取消声明后配置保留但启动明确拒绝；恢复或移除后可执行；历史结果不变。
- 零参数 Monte Carlo 的独立需求见 [随机分析输入](random-analysis-inputs.md)，不与本术语重构混合。
- Run/Snapshot/`.qdsrun`：保存全部三类 Literal Values 及目标类型，包括非参数固定定义；tooltip 不把它们误称为 Model Parameter。
- Compare Parameters：覆盖三类 Model Parameters、多 Current Run、非参数排除、Outdated/Unknown 仅列名称和原因，以及 definitionRevision 门禁。
- MDL/XMILE：Literal Variable 默认参数并生成/保留合法 range；Stock 初值和 Constant Flow 默认非参数；复杂公式、数组、Data/Lookup 不误转。
- 当前 QDS：参数角色、range 和面板成员完整往返；显式非法组合拒绝，不设置旧 QDS 专用迁移验收。

## 6. 回归与 profile 门禁

- 现有回归用例必须保留；重构只改名称和与已定稿语义直接对应的预期，不删除困难场景。
- 当前完整 Release/Debug 回归已经通过；术语重构后再次执行相同门禁。
- `profile-simulation 1000` 比较 Literal 与 Stock/Flow 的编译次数、checksum 和积分耗时；发现回退时先查编译、公式任务、名称查询、分配和复制，不凭单次墙钟时间下结论。
- `profile-slider-groups 10 20 100` 保持目标刷新、非目标刷新、面板重建和编译修订不变。
- 测试设计规则由项目 skill `systematic-test-design` 统一约束；新增功能与 bug 修复均应使用等价类、边界和持久回归场景，而不是追求覆盖数字。

# Model Parameter 术语重构计划

创建时间：2026-12-14 12:22:10（Asia/Shanghai）

状态：已完成实施、profile 和双配置回归；用户已批准本次提交与合并，未授权推送，也未开始后续功能。

## 1. 背景与必要性

Model Parameters 功能完成了一次从 Literal Variable 到多类参数的垂直扩展。当前多数核心名称已经准确，但仍有局部把“语法 Literal”“固定运行输入”和“Model Parameter”混用的情况。典型问题是参数颜色仍叫 `InputLiteralColor`、请求中的完整固定输入仍叫 `literalValues`、画布 Slider 面板设置仍使用 `m_variables/literals`，测试夹具也存在只按名字难以判断是否声明参数的情况。

本次重构的目的不是再扩大功能，而是让每个名称表达唯一语义，避免后续场景、实验和 Interactive 工作继续依赖含混命名。

分支：`refactor/model-parameter-terminology`。依赖基线：`feature/initial-input-sliders` 的 `2eefdf0 Implement model parameters`；该依赖尚未合并，合并顺序不得颠倒。

## 2. 唯一语义模型

| 概念 | 权威语义 | 命名策略 |
| --- | --- | --- |
| Literal | 公式 AST 的语法分类，不表示参数角色 | 保留 literal；不得为迎合参数术语替换语法判断 |
| Scalar Literal Target | 三类无维度有限数值 Literal 的公式目标 | 保留 `ScalarLiteralTargetKind` 和 Document target 查询 |
| Fixed Input | 一次 Run 的完整固定 Literal 输入，含非参数 | 使用 input/fixed input；不要求其具有参数角色 |
| Model Parameter | 用户显式声明、可用于 Slider 和参数分析的角色 | 使用 `modelParameter` / `modelParameterValue` / `parameterRange` |
| Interactive | 交互式仿真当前值资格 | 当前保持独立；后续设计讨论不改变本次重构语义 |

`Document` 是参数角色、Literal 目标和 range 的唯一权威；`SimulationPlan` 只保存 Literal 目标类型；Request/Run 保存固定输入事实；Slider 只显示 Model Parameter。不能为了统一名字而把这些层合并。

## 3. 逐项审核结论与范围

### 需要修改

- `diagram_palette::InputLiteralColor` → `ModelParameterColor`：当前只用于 Model Parameter 外观。
- SimulationRunRequest、Worker 和 Interactive 实现中的 `literalValues` → `inputValues`：包含三类固定输入且可含非参数。
- 画布 Slider 面板设置的 `m_variables`、候选 `literals` → `parameters`。
- 只服务参数的测试辅助名称，例如已声明参数的 `createLiteral`、`literalSlider/literalEditor...`，改为 parameter 对应名称。
- Profile 中明确测量参数操作的输出名改为 model_parameter/update_parameter，同时记录旧基线名称映射，不伪造历史数据。
- 固定输入 tooltip 的 `literalCount` 等改为 fixed-input 语义；用户文本不把所有固定输入误称为模型参数。

### 审核后保留

- `isLiteralVariable()`、`isScalarLiteralVariable()`：用于 AST/语法和既有算法分类，不是参数角色查询。
- `ScalarLiteralTargetKind::LiteralVariable`：描述参数目标来源，即使同元素不是参数也仍成立。
- `SimulationInputValues`、`inputValue()`、`RunVariableInfo::inputKind()`：覆盖三类固定输入，不能改成 parameter-only。
- Literal 公式、MDL 语法、数组和公式测试中的 literal 局部名称。
- `interactive`、GAME 及 Model Parameter 的当前独立性，不在本次重构中改变。

## 4. 非目标

- 零参数 Monte Carlo、随机变量敏感性规则、Interactive 资格和日志回放实现。
- 参数分析、画布或积分算法变化。
- 旧 QDS 专用迁移、文件格式功能扩展。
- 与术语无关的 bug 修复、性能优化或 UI 重排。

这些后续需求分别记录于对应设计文档，不进入本次生产改动。

## 5. 方法与步骤

1. 完成名称搜索和上述语义审核，建立 [参数语义与测试矩阵](../design/model-parameter-testing.md)。
2. 用户评审本计划后再修改生产代码。
3. 按 Core/App/测试/profile 同步迁移；不做全局 Literal 机械替换，不保留旧别名或兼容层。
4. 搜索旧名称，逐项确认保留或迁移理由；审核注释、设计和 profile。
5. 检查仓库内示例/测试模型使用当前格式；当前仅发现 `tests/data/move-undo.qds`，核实其内容，不修改第三方模型。
6. 执行完整测试、同场景 profile，再完成 Release 后 Debug 全量回归。

## 6. 验收边界

- 行为不变：现有测试全部保留，只有名称或显式新语义断言允许调整；不得删除回归场景。
- Model Parameter 的三类目标、元素 Slider、画布 Slider 面板、公式编辑器和实验行为与当前实现一致。
- 固定输入仍包含非参数 Literal，Stock 初值只初始化一次，Constant Flow 全 Run 固定。
- `profile-simulation 1000` 的完整/复用输入 checksum 保持 9000/9500，编译次数不变；画布 Slider 面板目标/非目标刷新计数不变。
- 比较修改前后积分/模型计算耗时，发现异常先定位调用和分配变化，不用单次噪声下结论。
- Release 后 Debug 全量通过，工作区无测试临时产物。
- 完成后停止等待审核，不自动提交、合并、推送或开始后续功能。

## 7. 完成记录

- 完成 Core、App、测试和 profile 的参数角色/固定输入术语迁移；保留表达 AST 语法、目标类型和通用变量集合的 Literal/Variable 名称，没有增加兼容别名或平行表示。
- 将 `inputValues`（Run 的完整固定输入）与 `modelParameters`（其中可调节、可扰动的参数子集）的边界写入 [仿真输入设计](../design/simulation-inputs.md)，测试矩阵写入 [Model Parameter 测试设计](../design/model-parameter-testing.md)。
- 后续零参数 Monte Carlo、随机 Sensitivity 和直接 what-if 仅形成设计记录，本次未实施。新增 systematic-test-design skill，明确回归保留、等价类和边界值原则。
- 仓库内唯一 QDS 示例 `tests/data/move-undo.qds` 已升级为 version 2。首次直接打开再保存暴露了旧夹具的两控制点自动 Bezier 与当前单控制点规范冲突；随后按既定设计通过 Document API 归一自动路线，并恢复旧 Stock `<eqn>` 对应的初值，保留原多 Flow/Connector 移动撤销场景。重开校验和 `TestEditor::multipleFlowConnectorsMoveUndoRepaint()` 均通过。
- 参数完整/复用路径、纯标量 Euler/RK4、16 元素数组 Euler、普通模型公式计算和画布 Slider 面板均完成同场景 profile。完整原始轮次、归一化结果、checksum 和异常负载说明见 [Model Parameters Profile](../profile/model-parameters.md)。有效交错轮次未显示大幅算法性回退；Euler 仍有约 1%–3% 的小幅差异，受测量条件限制，不宣称完全排除回退。
- Release 全量 54/54 通过（启用 `QDS_ENABLE_XMILE_CORPUS_TESTS=ON`），随后 Debug 全量 53/53 通过。`git diff --check` 通过，旧目标名称在生产代码和测试中无遗留；通用 `m_variables` 等命中经审核保留。
- 本任务临时基线 worktree、构建、profile CSV 和迁移工具均已删除；保留标准 Release/Debug 构建目录。
- 用户已批准本次提交与合并；实际提交和合并结果由 git 历史记录，未授权推送。

# 交互式仿真编辑资格重构计划

创建时间：2026-12-14 16:40:16（Asia/Shanghai）

状态：目标模型待用户评审；未修改生产代码或测试。

## 1. 背景与问题

当前交互式仿真同时存在 `ModelElement::interactive`、QDS `interactive` 属性、公式编辑器复选框、Controller/Session 的 `interactiveNameKeys`、Scene 的 `interactiveIds` 和专用颜色/圆点。这些重复入口共同表达“允许编辑当前值”的权限，但该权限不适合临时 what-if：用户往往只有观察当前结果后才知道需要修改哪个元素，预先配置增加了操作成本，却没有保护模型结构的实际作用。

Model Parameter 已独立决定普通画布 Slider 和参数分析资格，不应与 Interactive 当前值编辑混用。目标是删除逐元素 Interactive 权限及其平行状态，而不是增加另一套资格推导。

## 2. 目标模型

- 所有具有标量输出的 Stock、Variable、Flow 在活动交互会话中都允许当前值输入；数组、Data、Lookup 和其它对象仍不可编辑。
- `SimulationPlan` 的公开输出类型是当前值资格的唯一静态依据；会话的当前值和有序 `InteractiveEditEntry` 是运行时事实。Controller、Scene、Results 不再保存另一份允许编辑的名称集合。
- 当前值输入仍只经 `InteractiveSimulationSession::setCurrentValue()` 和同一日志/重放协议。公式、Model Parameter、Parameter range、普通 Run、Live 和 Monte Carlo 语义不变。
- 编辑仍由用户明确点击当前值或在 Results 当前值单元格中发起；数组、非有限值和非法名称继续拒绝。没有持续 Override 或后台写 Document 通道。
- 所有合法标量在会话中使用普通实体颜色，不再显示 Interactive 专用颜色或圆点；选中、悬停和正在编辑状态仍按现有画布规则显示。
- 公式编辑器删除 `Allow editing in interactive simulation` 复选框。Model parameter 复选框和 Parameter range 保持独立。
- QDS 删除逐元素 `interactive` 属性，不保留兼容写入或平行字段。按项目当前开发约定不设计旧 QDS 专用迁移；`interactive-simulation` 的 Checkpoint 配置继续保留。
- MDL 仍接受整个方程右侧的外层 `GAME(expression)`，移除包装并保留 expression；不再设置任何元素权限，也不增加“建议输入”状态。既有非法嵌入、数组、Data/Lookup 和宏诊断不变。
- Snapshot 的初始输入、实际随机种子和干预日志格式不变；历史 `.qdsrun` 不依赖被删除的元素属性。

## 3. 删除边界

逐项移除：

- ModelElement/Snapshot 的 `interactive` 字段及 `Document::isInteractive/setInteractive`。
- Session/Controller 构造和状态中的 `interactiveNameKeys`。
- Scene/Item 的 `interactiveIds`、权限参数、专用颜色和圆点。
- 公式编辑器属性、无效翻译和 QDS 元素属性。
- 仅为设置权限而存在的测试准备动作；原当前值输入、Forward/Backward、日志、取消和生命周期场景必须保留，并增加原先未授权元素可直接编辑的等价回归。

不得删除 `InteractiveSimulationSettings`、`interactive-simulation` 配置节、`interactive-log` 或交互结果类型。

## 4. 实施方法

在一次垂直迁移中同步 Core、Controller、Scene、Results、公式编辑器、QDS、MDL、测试和 profile，不在中间状态保留两套资格接口。先修改测试表达目标规则，再迁移实现；不改变积分、日志顺序或 Checkpoint 算法。

## 5. 非目标

- 数组当前值编辑、交互 Slider、持续 HOLD、自动播放、Redo 时间线或并行分支。HOLD 由后续独立功能设计。
- Scenario 的保存/载入实现、GAME 新表达式位置或 XMILE 私有扩展。
- Model Parameter 资格、普通 Slider、NOISE SEED 或 Monte Carlo 种子变化。
- 积分/模型执行算法优化及与权限无关的 UI 重排。

## 6. 验收与 profile

- 全部无维度 Stock、Variable/Constant Flow/普通公式元素均可直接设值并进入同一日志；数组和非法值仍拒绝。
- Forward/Backward、分支截断、Checkpoint 恢复、Snapshot、取消、reset 和销毁顺序与既有参考一致。
- 公式编辑器无权限复选框；Model Parameter 和元素 Slider 行为不变；画布无 Interactive 专用标记。
- QDS 当前格式不写元素权限，交互设置和 Snapshot 日志完整；MDL GAME 普通数值结果与既有参考一致，非法位置诊断不变。
- 修改前后运行同场景 `profile-interactive-simulation`、交互画布 profile 和 `profile-mdl`，比较完整日志重放、画布更新、GAME 导入的调用次数与耗时，不用单次波动归因。
- Release 后 Debug 全量回归通过，自审无旧权限接口残留；停止等待用户审核，不自动提交、合并或推送。

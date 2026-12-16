# 完整 Runs 差异分析后续方向

状态：后续功能议题，未排期、未评审为实施范围。本文记录 Vensim 参考能力，不改变当前 Compare Parameters 的职责，也不授权直接照搬全部 Vensim 功能。

## 1. 与当前功能的边界

Compare Parameters 只服务于勾选 Run 中 Current 条目的 Model Parameters 并列比较；Outdated 和 External/Unknown 只列名称与不可比较原因，不列参数值。Apply Model Parameters from Run 是独立的当前值编辑入口，同样只允许 Current Run。完整 Runs 差异分析是另一项功能，不在 Compare Parameters 上静默扩展公式、结果曲线或统计指标。

未来若实施，应先确认用户需要“发现差异”还是“评价行为差异”，再拆分 Core 比较模型、UI 和性能阶段，不把全部内容挤入 Compare Parameters。

### 1.1 跨定义比较与同 Plan 门禁

完整 Runs 差异分析允许 definitionRevision 不同：修改 Constant、Stock 初值等模型固定定义后，旧 Run 虽为 Outdated，仍是差异分析的主要对象。但它要求所有参与 Run 的 modelPlanRevision 相同；planRevision 不同即不能比较，不提供公式 Diff、结构 Diff、变量集合映射或跨结构时间序列统计。

这意味着首类合法场景是“同一执行 Plan，不同 Constant/Initial Values 或 Model Parameters”。SimulationSettings、公式、名称、结构和其它会推进 planRevision 的差异不属于该功能，即使 Vensim 提供相关参考页面也不自动放宽门禁。

当前 SimulationRun 只保存 modelDefinitionRevision，没有保存 modelPlanRevision。实施完整比较前必须先把 Plan 身份加入不可变 Run 元数据并在普通 Run、Snapshot、Live/Interactive 和元数据复制路径中保持一致。内存 revision 只在同一 Document 会话内有意义；External/Unknown 不得因磁盘中的数字碰巧相等而视为同 Plan，跨会话比较需要另行设计稳定的 Plan 内容身份，当前不承诺。

Lookup 表值和类型已通过 SimulationLookupValues 成为 Request 输入，修改后 planRevision 不再变化，满足不同 Lookup Run 的同 Plan 结构前提。但 `.qdsrun` 尚未归档 LookupValues，完整 Runs Compare 也尚未实现表内容差异展示；在这些后续功能完成前，不得仅凭同 planRevision 宣称已经支持 Lookup 差异分析。

## 2. Vensim 参考能力

参考官方 [Runs Compare](https://www.vensim.com/documentation/runscompare.html) 与 [教程示例](https://www.vensim.com/documentation/20445.html)：

- 两个选定 Run/数据集的比较，默认前两个 Loaded，也允许显式选择。
- 运行设置表：每 Run 一列，不同值突出；仅展示实际记录的信息。
- Constants/Initials：常量和 Stock 初值两侧取值。
- Time series：首次差异时间、两侧值、Diff、对称百分比、差异/NA 点数、MAD、最大差异和慢/快成分等。
- Lookups：独立 X/Y 点对页面，标记不同点、缺失点和不同 X 网格，不把不同位置的 Y 强行相减。
- 三个及以上 Run 的 Constants Matrix：各 Run 相对第一个 Run 的常量/初值/Lookup 差异、排序与着色。
- 类型过滤、绝对/相对阈值、排序、着色、Save/Copy；宏内部变量可选；可与外部数据集比较。

Vensim 的 Diff 是第二个 Run 减第一个；部分百分比采用对称口径，不把某个 Run 永久指定为基准。Constants Matrix 则明确使用第一个 Run 作为参照。两种口径不能混用。

## 3. 后续需要独立决定的内容

1. 功能目标是差异发现、结果验收、模型—数据对照，还是行为解释；不得用同一批统计列覆盖所有目的。
2. 设置、常量/初值、时间序列、Lookup、外部数据集和多 Run 矩阵的分期与依赖。
3. Diff、对称百分比、MAD 和慢/快分解的准确定义、缺失值、零值和时间网格规则。
4. 模型定义兼容性与数据兼容性的边界。当前 revision 重构遗漏的 Lookup 编辑路径应先单独修复，不属于本后续功能。
5. 大模型、多数组元素和长时间序列的 lazy 计算、排序、着色和 profile。
6. 哪些能力确实有本地用户需求；无需求的高级统计和导出不得仅因 Vensim 存在就自动实现。

实施前需要重新形成当前设计、测试矩阵和 profile 计划，并在独立功能分支按单功能门禁验收。

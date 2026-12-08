# Loop 分析枚举性能优化计划

创建时间：2026-12-08 09:10:04 +0800

状态：实现与验证完成，待用户审核提交。

## 1. 目标与范围

在 `perf/loop-analysis-enumeration` 分支优化 Loop 分析的基本回路枚举，不增加新分析功能。候选改动限定为：

1. 按 Johnson 标准流程使用强连通分量（SCC）剪枝，避免在无环部分逐起点搜索。
2. selected 模式先收缩到“能到达 selected 且能从 selected 到达”的节点集合，再复用同一 SCC/Johnson 枚举。

本期不同时做哈希结构、路径分配、极性推断、UI 高亮或局部分析改造；这些另行立项。

## 2. 基线与热点证据

固定 `profile-loop-analysis 100`：500 个模型元素、5 条基本回路，Release 前台运行。既有完整 Loop 分析约 24 ms，而同一负载的 AnalysisReport 约 0.5 ms、全部极性映射约 0.1 ms；selected 与完整分析接近，说明主要工作位于逐起点回路搜索而不是公式分析。

当前实现从每个 EntityId 起点搜索所有不更小节点，未利用 SCC 排除无环区域；selected 也先枚举全图再过滤。长依赖链中大量路径不可能闭合，属于可直接消除的工作。

三轮原始复测见 `docs/profile/loop-analysis.md`。第二、三轮 selected、极性映射和截断场景出现系统负载波动，不选择性平均，也不把这些轮次作为收益证据。

## 3. 结果不变量

- 返回的基本回路集合、每个 path 的规范起点和顺序、逐链接/整回路极性、selected 的匹配结果及 truncated 语义不变。
- 输出顺序保持确定；既有 TestLoopAnalysis、TestCausalAnalysis、TestAnalysis、WFINV 和 App 行为不变。
- resultLimit 仍在第 resultLimit+1 个匹配回路处停止；不得先无界枚举再截断。
- `enumeratedLoops` 表示本次实际检查数，允许随被消除的无意义搜索而减少；不得为保持旧数字补做工作。内容 checksum 与工作量计数分开比较。
- Document、Formula AST、CausalGraph、Connector 诊断和 Loop Identifier 不变，不引入缓存失效或跨 Document 指针。

## 4. 目标算法

### 4.1 SCC 剪枝

- 在每轮起点选择前，对尚未移除的节点使用 Tarjan 计算 SCC，单次预处理复杂度为 O(V+E)。每个节点都属于某个 SCC，但只有节点数大于 1，或单节点带自环的分量可能含基本回路；其余分量直接排除。
- 选择含最小 EntityId 的可候选分量，只在该分量内部运行现有 blocked/blockedMap Johnson circuit；起点仍是回路规范最小 ID。
- 完成起点后移除该节点并重算 SCC，而不是对全部后续节点逐一做无意义搜索。
- 邻接继续按显示名和 EntityId 稳定排序。Tarjan 可作为内部实现，公开结果不暴露 SCC；递归深度与现有 circuit 一致，不在本期另写迭代框架。

### 4.2 selected 子图收缩

- 从 selected 沿 downstream 求可达集合、沿 upstream 求前驱集合，两者与 selected 求交。任何经过 selected 的闭合回路全部位于该交集中。
- 只保留交集内的 links 和邻接，再执行同一 SCC/Johnson 实现；不另写一套 selected DFS 回路算法。
- 交集中不经过 selected 的回路仍按现有规则计入 `enumeratedLoops` 但不返回；全图其它无法参与 selected 回路的部分不再检查。
- 无效 selected、空交集和无自环单节点继续返回空结果。

## 5. 测试保护与 profile 调整

实施前已有 Release/Debug 39/39 全量通过。实现时先补充/同步测试：

- 无环长链、单自环、多个 SCC、SCC 内多回路、完整三节点五回路及稳定输出顺序。
- selected 的结果与优化前一致，无关回路不再计入新的实际检查数；结果上限和 truncated 不变。
- WFINV 中央 Balancing、Stock 流入/流出和 Connector 极性校验保持。

Profile 将内容 checksum（path、links、极性、truncated）与 `enumeratedLoops` 工作量计数分开，分别记录完整、selected 和截断场景；所有原始轮次保留。完整和 selected 使用相同 500 元素负载，比较优化前后总耗时、归一化耗时和结果集合。

## 6. 实施步骤与验收边界

1. 评审本计划和目标算法，未获批准前不改生产代码。
2. 先补结果顺序、SCC 和 selected 回归测试，再实现 SCC 剪枝与子图收缩。
3. 跑 TestLoopAnalysis、TestCausalAnalysis、TestAnalysis、TestMdlFile 和相关 App 测试。
4. 前台同场景 profile，审查枚举检查数、SCC 数、候选节点数和结果 checksum；无热点证据不做进一步改动。
5. Release 后 Debug 全量回归、自我审核并停止等待审核。
6. 提交、合并和推送分别需要明确授权；计划完成后文件名追加 `-done`，放弃则追加 `-abandon` 并同步引用。

## 7. 非目标

- 不改变极性规则、LoopAnalysisDialog、画布选择/高亮、手工 Loop Identifier 或持久化。
- 不引入并行枚举、跨分析缓存、结果近似、概率算法或新的第三方图库。
- 不以牺牲正确性换取减少检查数，不把有限 profile 的提升外推为所有图族的复杂度保证。
- 基本回路数量可能指数增长，Johnson 与 resultLimit 不消除结果空间本身过大的问题。SCC 概览、短回路、指定边过滤、机制归类和核心/政策变量优先属于后续独立分析功能；回路数量不得解释为作用强度。

## 8. 实施与验证结果

- 在 `src/core/src/LoopAnalysis.cpp` 内加入 Tarjan SCC 预处理；Johnson circuit 只在含最小起点的有效 SCC 内执行。selected 使用 downstream/upstream 可达集合交集构造诱导 CausalGraph，极性和公开值对象未改。
- 新增 `stronglyConnectedComponentsAndSelectedWork` 回归：全图包含普通双节点环和无关自环时，selected 只返回目标环，实际检查数由 2 降为 1。既有回路、极性、Stock/Flow、结果上限和 App 测试保持通过。
- Profile 输出将实际检查数与内容 checksum 分列。完整分析优化前约 24.141 ms/次，优化后三轮均值约 1.439 ms/次，减少约 94.0%；selected 首轮参照约 24.479 ms/次，优化后约 0.570 ms/次。完整返回 5 条、selected 返回 2 条，R/B/? 与链接内容不变。
- 上限 2 的截断场景由 78.550 ms/100 次变为约 109–114 ms/100 次，记录 Tarjan 预处理在小工作量场景的回退，不追加范围外优化。
- 基线第 2、3 轮出现系统负载波动，全部原始数据已保留；selected 收益只以首轮作参照，未用异常轮次构造稳定平均值。
- TestLoopAnalysis、TestCausalAnalysis、TestAnalysis、真实 WFINV 和 LoopAnalysisDialog 专项通过。Release 与 Debug 分别构建 `all-test-targets` 并执行 CTest，均为 39/39 通过，包含 XMILE 语料。
- 详细原始数值与对比见 `docs/profile/loop-analysis.md`。未提交、未合并、未推送，等待用户审核。

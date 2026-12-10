# 图-方程一致性检查详细设计

状态：已定稿。功能定位见 [模型分析与验证工具设计](model-analysis.md) §5。本功能只做结构对照，不修改 Document，不做极性推断、单位分析、自动连线或诊断抑制。

## 1. 用户价值与规则

Check Model 在同一诊断面板中补充两类问题，帮助发现图面和公式漂移。用户显式检查时始终展开面板；零诊断时显示“Model check completed: no issues found.”完成项和状态栏消息：

- **Warning / `connector-not-in-equation`**：普通因果 Connector A→B 已画出，但 B 的公式未引用 A。诊断定位到 B，文本同时给出 A、B 的显示名。
- **Note / `equation-reference-not-connected`**：B 的公式引用了 A，但未画普通因果 Connector A→B。诊断定位到 B，文本同时给出 A、B 的显示名。
- B 的公式为空时两个方向都不检查。数组变量只要 apply-to-all 公式或任一 element equation 非空就参与检查，引用集合按变量级汇总。
- Comment/LoopIdentifier 不能作为 Connector 端点；Flow 物料管线及其端点不参与本检查。Connector 极性和 Delay 只是标注，不改变本检查。
- 同一变量对每类至多一条诊断。Note 低于 Warning，展示排序为 Error、Warning、Note，再按既有 element/code/span/message 规则排序。
- Note/Warning 不阻止 Run，不进入公式编辑器内联错误，不引入按类或按变量对抑制。

## 2. 核心实现边界

- `IssueSeverity` 增加 `Note`；所有既有严重级别语义不变。
- 检查并入 `AnalysisBuilder::finish()`：先完成既有公式解析、宏依赖展开和 `resolveMacroDependencies()`，再复用同一依赖图做集合对照，不再次解析 AST。
- 一次遍历 Connector 建立普通因果变量对集合；一次遍历依赖边建立 dependent→references 反向邻接，避免对每个变量重复扫描全图。
- 公式是否为空读取 ModelElement 的权威 source（Stock 使用 initialEquation），不从 AST 反推；任一 element equation 非空也视为有公式。
- 诊断通过 `AnalysisBuilder::addIssue()` 写入目标变量 B 的 nameKey，沿用现有 UI 双击定位。`AnalysisReport::references()` 的公开行为不变。
- `AnalysisBuilder::finish()` 的排序先比较 severity rank，再沿用旧字段顺序。MainWindow 的 `issueText()` 显式映射 Error/Warning/Note，新增 Note 的英文源字符串与中文翻译。

## 3. 测试与 profile

- Core：Warning、Note、双向一致无诊断、空公式双向豁免、Comment/Flow 排除、重复 Connector 去重、数组逐元素引用、宏展开引用、Note 排序、错误诊断保留。
- App：Check Model 面板实际显示 `[Warning]` 和 `[Note]`，消息含两端显示名，诊断双击定位目标变量；Run 不因 Note/Warning 被阻止。
- Profile：构造 500 个变量、750 条公式引用和 500 条 Connector 的混合一致/缺失图，测量完整 `analyzeDocument()`，输出依赖边数、变量对数和两类诊断数；结合分阶段实现审查，确认没有重复 AST 解析或逐变量全图扫描。
- 完成后先 Release 后 Debug 全量回归，并同步 NEWS、model-analysis 状态与 profile 索引。

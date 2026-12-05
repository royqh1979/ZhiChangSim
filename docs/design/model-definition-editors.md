# Model 定义入口与独立编辑器

## 1. 面板分类与入口

Model 面板以元素类型是否属于可模拟定义为收录标准，按 Stocks、Variables、Flows、Lookups、Data、Macros 固定顺序列出，全部类别在实际元素数为 0 时也显示。Lookup、Macro 等即使当前未被公式引用也必须列出，不执行使用情况过滤。Cloud 由 Flow 工具自动创建和维护，不需要单独管理；Connector、Comment 对模拟没有影响，因此三者均不进入面板。后续新增类型也按该语义判断，不以当前示例名单作为永久白名单。名称搜索和现有画布选择联动规则不变。

- Stock/Variable/Flow 双击继续选择并居中画布元素。
- Lookup/Data 双击打开各自独立编辑对话框；分类中的 New Lookup/New Data 提供新建入口。
- Macro 按 nameKey、参数个数和输出签名列出，双击打开 Macro Editor；New Macro 新建定义。不同参数/输出个数的重载是不同条目，不按显示名称合并。
- 编辑器使用模态 QDialog，不新增 Dock，不建立第二套可写模型或长命编辑副本。OK 时通过 DocumentController 写回，Cancel 不修改 Document。

## 2. Lookup Editor

- 编辑名称、Continuous/Extrapolate/Discrete 类型和 X/Y 点表，支持增删行。
- 数字单元格必须有限且可解析；LookupDefinition::create 继续负责点数、X 单调性和其它权威校验。
- 名称通过 Document::canRename 校验。OK 时 rename 与 setLookup 在同一个 undo 宏中提交，错误时保持对话框且 Document 不变。

## 3. Data Editor

- 编辑名称、插值模式、派生公式和原始时间/值序列。
- 派生公式与原始序列互斥，沿用 validDataDefinition，不能把两种定义同时写入。
- 原始值支持有限数值和 :NA:。原始序列表格首版只编辑无维度标量；数组 Raw 不在表格中修改，派生公式仍可编辑，禁止把数组值展平成标量。
- Document::setDataDefinition 原子更新 equation、interpolationMode 和 rawSeries，Controller 用一条 ChangeRecord 撤销/重做，避免先写公式时被旧 Raw 拒绝或先写 Raw 时被旧公式拒绝。

## 4. Macro Editor

- 编辑名称、参数名称/默认公式、输出名称和方程目标/公式，全部表格支持增删行。
- 保留 MacroDefinitionData 的多方程、多输出和重载语义。编辑器持有原 MacroSignature，签名或名称变化时不是新增副本，而是替换原签名。
- Document 增加签名级 removeMacro/updateMacro：先移除旧签名再定义新签名，失败恢复旧定义；Model 名称冲突、保留名称、重复目标、主方程缺失和重载冲突继续由 prepareMacro/defineMacro 校验。
- DocumentController 的 Macro 命令保存 before/after MacroDefinitionData。新增撤销时删除新签名，编辑撤销/重做时双向替换签名；普通编辑和 undo/redo 都推进 simulationRevision/compilationRevision 并发送 documentChanged。
- 不为宏建立平行 AST、名称索引或 ChangeSet 元素类型；宏继续使用既有 MacroDefinitionData 和 Document 索引。

## 5. 验证

- 类别为 0 仍显示，Arrow/Cloud/Comment 不出现，Flow 可检索和定位，Macro 重载可区分。
- Lookup 点表错误、Data 公式/Raw 冲突和 Macro 定义错误不关闭且不修改 Document。
- 新增、编辑、Cancel、undo/redo、QDS/MDL 适用往返和画布名称同步；数组 Raw 不被表格改写。
- 重复创建真实对话框的 profile 检查页面分配与校验，Release 后 Debug 全量回归，profile 只在前台运行。

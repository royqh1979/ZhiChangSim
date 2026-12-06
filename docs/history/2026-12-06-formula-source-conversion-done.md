# Formula 用户源文本与内部解析文本重构计划

创建时间：2026-12-06 08:57:05 +0800

## 背景与问题

公式编辑器需要保留用户熟悉的多词函数和 MDL 风格输入，现有 Parser 只接受上下文独立的原生引用语法。直接让补全插入内部 nameKey 会损害用户体验；让 Parser 支持依赖当前模型的裸空格名称又会使同一文本在重命名后改变语义。当前 MDL 导入已经具有转换器，但如果只存在于导入路径，公式编辑器、QDS 读取与 MDL 会形成不同语义入口。

## 已评审目标

- Formula 同时保存用户输入/MDL 公式和供 Parser 使用的内部公式；用户源文本是唯一可编辑、可持久化事实，内部文本与 AST 均为可重建派生结果。
- 复用从 MDL 导入提取的纯文本转换器。Model 导入、公式编辑器保存和 QDS 导入都重新生成内部公式与 AST，QDS 只保存用户公式。
- 不修改 Parser 的词法或语法，不在 Parser 中支持依赖 Document 的裸空格变量名。
- 内置函数在编辑界面使用友好的规范显示别名，如 RANDOM NORMAL；变量插入显示名，普通空格名称裸写，特殊字符按官方规则自动加双引号。AST 继续使用 nameKey。所有 MDL 函数转换都先产生规范用户别名，再统一生成内部 nameKey；例如 PULSE 在 source 导入边界消歧为 VENSIM PULSE，原生 PULSE 保持标准语义，QDS 无需方言字段。
- 为尽量减少 AST 修改，nameKey 使用确定性安全编码：大小写/空格/下划线按官方规则规范化，特殊字符使用 `$hhhh`，字面量 `$` 使用 `$$`，首字符数字增加字母前缀并编码。Parser 主体结构不变；转换器输出编码 nameKey，SourceSpan 映射保留用户位置。
- 用户名称规范化与内部标识符规范化必须分开，防止 `$` 二次编码。Document/Model 的按用户名称与按精确 nameKey 查询分离，Dimension 和 Macro 签名查询同样处理；内部 Resolver/Compiler/Expansion 不得通过用户名称接口查询编码 key。
- Document 构建时依次执行通用 UserSource 和 ParsedSource 转换，XMILE/QDS 与编辑器共享该幂等路径；MDL 使用共享扫描器的 MdlSource 模式处理 PULSE 等方言差异，不能把 MDL 特判扩散到原生公式。显式换行在名称校验中拒绝。
- ElementData/ChangeSet 的维度字段保持用户 displayName，Model/ArrayValue/Plan 使用编码 key；Capture 与 Restore/Apply 是明确转换边界。
- Parser/AST/Resolver/宏展开/编译器只接触内部 nameKey，不读取用户公式或显示名做语义识别；用户名称仅存在于 Formula 外围、Document 元数据、编辑器和持久化边界。
- 配置规范 key 与 Vensim 名称一致：time_step/initial_time/final_time/saveper/noise_seed/noise_rng；dt/starttime/stoptime 别名完全删除，不作为输入或输出。FunctionId 与 ReferenceTargetKind 同步改为 TimeStep/InitialTime/FinalTime。全部配置名均为保留名，禁止用户作为普通变量使用。
- SimulationSettings C++ 接口同步改为 initialTime/finalTime/timeStep/savePeriod，构造函数和成员使用相同全称；XMILE 标签仍遵守外部标准。
- NOISE SEED 保留原有内部配置变量设计，不迁入 SimulationSettings。Document/Controller 提供专用可选值入口，Random 页通过它读写并支持 undo/redo 与 QDS/MDL。未设置时每个 Run 从当前时间生成，显式设置才可复现。NOISE RNG 未有支持协议，明确拒绝。
- IO 验收逐字段检查 start/stop/dt/SAVEPER/method/unit/noiseSeed，而非仅覆盖 dt；QDS 未设置种子时不写 noise-seed，XMILE 标签始终遵循外部标准。

## 实施与回归记录

- 共享 FormulaConversion 已接入 Editor、Document、MDL、QDS 和 XMILE；Parser 仍只接收 parsedSource。用户名称使用编码 key，SourceSpan 在 Formula/Analysis 边界映射回用户文本。
- WFINV 回归发现 TIME 与长变量名冲突，SUPPLY_AT_PRICE 回归又证明固定“变量优先”同样错误；最终实现为模型符号与函数别名统一按匹配长度竞争。
- 维度元素同时提供裸名和完整限定名，二者都生成 dimension.element，消除重复前缀并满足 Binder 的既有输入约定。
- Macro 编辑适配补 `~~|` 记录终止符，MDL 允许合法 macro-only 输入；此前模态超时由这些真实解析错误引起，修复后原测试通过。
- XMILE 设置镜像经原始 MDL/XMILE/参考输出确认是源文件有意内容。最终规则为导入时校验一致性并跳过，不进入 Document；一致、不一致、SAVEPER 引用和不可验证表达式均有正式测试。
- 配置 key、FunctionId/ReferenceTargetKind 和 SimulationSettings 全称接口完成统一。NOISE SEED 保持 Document 内部配置变量，Random 页通过专用 Controller 命令支持可选固定种子和 undo/redo；未设置时 Run 从当前时间生成。
- Release 首轮全量发现上述边界及旧测试 key 断言，修复后除系统剪贴板 COM 0x800401d0 环境失败外，其余 30/31 CTest 项通过。该剪贴板问题按用户既定规则单独记录，不归因于公式实现。
- 性能对照使用同一插桩 profile-formula 100：修改前 document_populate 146.31 ms，双表示版本 20581.5 ms。数组构建亦从 49.84 ms 增至 2935.17 ms。证明回退主要来自编辑/名称转换，而非 Analysis/Evaluation。
- 第一阶段优化只移除重命名中的无意义工作：空公式和大小写折叠后不含旧显示名/旧 key 的公式不转换、不重建 AST；宏同样跳过。先复测，再决定是否需要名称上下文缓存。
- 第一阶段后 document_populate 为 34.92 ms，低于旧实现 146.31 ms；array_populate 63.18 ms（旧 49.84 ms），不再存在灾难性回退。独立 formula_analyze 仍从旧 0.477 ms 增至 3.47 ms，证据指向逐标识符遍历全部别名。第二阶段仅在别名表建立静态首词索引，保持全部最长匹配与语义不变。
- 首词索引后 formula_analyze 为 1.697 ms，document_populate 30.79 ms，array_populate 50.29 ms。注册表审查确认普通单词内置函数无需转换，因此索引进一步只收多词别名及 MDL PULSE 消歧项；普通 ABS/MAX 等保持原文本，由既有 Parser 做大小写规范化。
- 完整 1000 轮显示 document_populate 3143.34 ms、array_populate 5203.45 ms，数组构建仍有重复枚举全局名称的二次开销。第三阶段只允许按名称修订号缓存只读全局 FormulaSymbol 快照，不缓存 AST/结果或宏局部作用域；所有名称增删改、clear 和移动必须验证失效。
- 缓存实测没有明确收益：100 轮 document_populate 32.37 ms、array_populate 47.03 ms；1000 轮分别为 3361.03 ms、4948.78 ms，与无缓存同场景相比属于波动或略差。该缓存已撤回，不保留名称修订状态。

- 维度元素分别映射裸元素和完整限定名，禁止 location.location.chicago 式重复前缀。XMILE 设置镜像只在导入时校验一致性，校验后跳过，不进入 Document；不一致拒绝且原模型不变。用户主动创建/改为保留名仍拒绝；全量 XMILE 语料是强制回归。
- 引用重命名复用共享转换器，以 FormulaReferenceRename 的精确旧 key 匹配并生成新用户名称；覆盖普通/数组/Stock/Macro 公式，不保留旧 replaceReference 扫描器。
- Macro Body 的逐行文本在 MDL 适配边界补 `~~|` 终止符；仅补外层包装不足以为现有记录解析器提供完整输入。合法 macro-only 文档允许导入，编辑器不得通过虚拟模型方程绕过空文件检查。
- 转换产生内部文本到用户文本的位置映射。UI 的 FormulaIssue/ModelIssue 使用用户坐标；内部 AST/运行期坐标不得未经映射直接用于用户文本。
- 最终审计发现运行期 EvaluationResult.errorSpan 仍有多条直接发布路径。运行期错误统一经 ExpandedModel 中对应 Formula 转换；普通变量、Stock 初值和显式数组元素分别使用自身公式，无法映射的宏合成节点省略范围。正常求值路径不增加位置转换。
- profile-simulation 的随机组合仍假定未设种子时各 Run 完全相同，与时钟种子设计冲突。该可重复基准显式设置固定 NOISE SEED；不恢复旧固定默认种子，也不删除逐点一致性检查。
- 最终 Release 构建全部测试和 profile 目标成功。过程中出现过系统剪贴板 COM 0x800401d0 和一次并行 GUI 段错误；最终 Release 串行 32/32、Debug 32/32 均通过。两种构建均显式启用完整 XMILE corpus，真实 UI 建模/保存重开/再仿真及 Random undo/redo 均通过。
- 最终前台 profile-formula/core/editor/simulation 均成功完成。公式转换 1000 轮为 8.5382 ms、2000 次转换；普通仿真 Euler/RK4、数组、Lookup、宏和 Literal Plan 复用的 checksum 与不变量全部通过。详细结果见 formula-analysis、simulation、model-definition-editors 和 random-functions profile 文档。
- 自审发现转换器把转置 apostrophe 后的文本误当字符串复制，导致转置后的带空格引用未转换。复用 Parser 的前置token分类边界，在文本转换中仅复制转置符号本身；字符串字面量仍整体保留，并增加带引号特殊名称转置后继续引用变量的回归。

## 唯一权威与依赖边界

- Document/ModelElement/MacroDefinition 继续唯一持有 Formula，不另建可写公式副本。
- 转换器是纯函数组件，依赖显式符号上下文，不读写 Document，不调用 analyzeFormula 做递归校验。
- Core 不反向依赖 IO。共享转换所需的中立能力放置在合适的 Core 公式组件；MDL 记录解析仍属于 IO，只调用共享转换器。
- 现有 Parser 只接收内部公式。FormulaIssue 在 Formula 构建边界映射回用户坐标；Plan 若把运行期诊断返回 UI，也必须携带或重建相同映射。
- QDS 不保存内部公式、AST、映射或任何编译缓存。XMILE/MDL 导出按目标方言显式选择表示，不把内部公式误当作用户原文。

## 范围

1. 提取并统一公式文本转换、符号上下文和位置映射。
2. Formula 构建、Document 编辑/撤销/重做、宏默认参数与方程、QDS 保存和读取的完整垂直迁移。
3. 公式编辑器、高亮、补全和 Data 文件公式使用用户表示。
4. 删除 MDL 私有平行转换路径及绕过统一 Formula 构建的入口，不保留双转换兼容层。
5. 单元测试、QDS/MDL 适用往返、真实编译/仿真、同场景前台 profile 和 Release 后 Debug 全量回归。

## 非目标

- 不修改 Parser 语法，不增加通用字符串变量，不改变函数数值语义。
- 不顺带修改积分、随机、数组、Data 查询或 UI 布局。
- 不承诺保留用户公式中每个字符对应的 AST 节点；只要求所有公开诊断坐标有明确坐标空间和可验证映射。

## 验收

- 用户公式 RANDOM NORMAL、"Observed Data" 与合法 MDL 裸空格名称在编辑器保存、QDS 重开、undo/redo 后保持用户源文本，内部 AST 得到正确 nameKey。
- 同一公式在 MDL 导入、QDS 导入和公式编辑器入口产生等价 AST；不会双重加引号或重复转换。
- 长度变化前后的语法、未知函数和运行期错误位置能映射到用户文本；不能映射时明确回退到元素级诊断，不显示错误偏移。
- QDS 文件只含用户公式；历史 Run 和 Plan 所有权不变。
- 既有公式/仿真 profile 无不合理回退；出现回退时先检查重复转换、映射分配和重复 AST 构建。

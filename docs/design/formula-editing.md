# 公式编辑、显示与转换设计

## 1. 目标与唯一事实

公式编辑器面向用户保留友好、可读的公式文本，Core Parser 继续只处理上下文独立的内部语法。Formula 因此同时保存用户源文本和内部解析文本，但两者不是两个可独立编辑的模型：

- `source` 是用户输入、MDL 原始公式或其它导入格式保留的用户表示，是唯一可编辑和持久化事实。
- `parsedSource` 由共享文本转换器生成，只供现有 Parser 建立 AST；不直接进入 QDS，不单独修改。
- AST、nameKey、SourceSpan 映射和内部文本都可从 source 与符号上下文重建。Document 继续唯一持有 Formula，撤销/重做复制值对象，不建立 UI 平行公式。
- Model 导入、公式编辑器 OK、宏声明/方程提交和 QDS 导入全部走同一构建入口。QDS 保存和重新打开只要求保存 source，再自动生成 parsedSource/AST。
- Parser 不增加多词函数或裸空格变量语法。转换器复用 MDL 导入能力，但必须是纯文本转换，不在内部再次调用 Formula 校验造成递归。

## 2. 用户表示与名称规则

- 内置函数显示和补全使用 Core 注册表的友好规范别名，例如 `RANDOM NORMAL`、`RANDOM BETA`、`GET DIRECT DATA`；内部公式分别使用 `random_normal`、`random_beta`、`get_direct_data`。别名与 nameKey 只由同一注册表/转换表派生，UI 不维护函数子集。
- Vensim 配置名称使用同名内部规范 key：`TIME STEP → time_step`、`INITIAL TIME → initial_time`、`FINAL TIME → final_time`、`SAVEPER → saveper`，NOISE SEED/NOISE RNG 同理。不再把 TIME STEP 规范化为 `dt`、INITIAL TIME 规范化为 `starttime`、FINAL TIME 规范化为 `stoptime`。
- 不提供 `dt/starttime/stoptime` 旧别名或兼容路径；当前尚未正式发布，无需保留。内部只接受 time_step/initial_time/final_time。`FunctionId` 与相关 `ReferenceTargetKind` 同步命名为 `TimeStep/InitialTime/FinalTime`，删除 Dt/StartTime/StopTime 旧名。time_step/initial_time/final_time/saveper/noise_seed/noise_rng 全部属于保留名称，用户不能创建或改名为自己的普通变量；配置对话框直接编辑 SimulationSettings，不经过普通变量命名空间。
- SimulationSettings 的 C++ 接口统一为 `initialTime()`、`finalTime()`、`timeStep()`、`savePeriod()`，构造函数参数和内部成员使用相同全称。savePeriod 直接对应 SAVEPER，不保留 startTime/stopTime/dt/saveInterval 旧接口。XMILE 外部 `<start>/<stop>/<dt>` 标签仍按 XMILE 规范，不随内部接口改名。
- NOISE SEED 保留为 Document 内部配置变量，不迁移到 SimulationSettings。Random 页通过 Document/DocumentController 的专用 `noiseSeed()/setNoiseSeed(optional<quint32>)` 入口读写，不支持普通用户创建/改名绕过。未设置时不存在固定种子，每个 Run 从当前时间生成；显式设置时保存内部变量并支持 QDS/MDL 往返和复现。NOISE RNG 的选择协议尚未实现，遇到时明确拒绝。
- 用户公式采用 Vensim 官方名称规则：普通空格/下划线、国际字符、数字、`'` 和 `$` 可按规则裸写，例如 `Observed Data`；`A+B` 等特殊名称由编辑器和补全自动写成 `"A+B"`，嵌入引号/反斜杠正确转义。显式换行不是合法变量名。
- 模型元素补全使用当前 displayName，不把内部 nameKey 展示给用户。转换器利用完整模型和宏局部作用域进行最长匹配，在 parsedSource 中生成内部 nameKey；未知或有歧义的边界必须报错，不能猜测。
- source 保留用户语义和注释；Document 构建 Formula 时先通过通用 UserSource 模式生成规范用户公式，再由 ParsedSource 模式生成内部公式。XMILE 引号名称因此转为 MDL 风格用户公式，QDS 重读也经过同一幂等转换。
- MDL 导入单独使用 `MdlSource` 输出模式处理方言差异，例如 `PULSE → VENSIM PULSE`；通用 UserSource 绝不做该替换，原生/XMILE `PULSE` 因而继续保持标准 `pulse`。三种输出共用扫描器、符号表和别名注册，不复制实现。
- rename 的公式引用更新通过共享转换器的 `FormulaReferenceRename{oldNameKey,newNameKey,newDisplayName}` 完成。转换器只在完整符号匹配且 key 相等时替换，覆盖裸空格、引号名称、数组逐元素公式、Stock 初值、宏体和默认参数；不使用普通字符串替换。
- Macro 不是 ModelElement，但按 MacroDefinition 的 displayName/nameKey 参与补全和高亮。宏参数、局部方程与全局名称的转换作用域沿用 MDL 宏规则。

### 2.1 编码与查询上下文

- `normalizeIdentifier()` 是用户/显示名称到编码 nameKey 的单向规范化入口；`normalizeParsedIdentifier()` 只规范化已经处于内部语法中的标识符，不再次编码 `$` 序列。Parser 使用后者，Document 和转换器使用前者，避免双重转义。
- Parser 的输入必须已经是 parsedSource，AST 构建器、Resolver、宏展开、DataCompiler 和 Simulation 编译器只接触编码 nameKey，不读取用户 source 或 displayName 做语义分词。用户文本只存在于 Formula 外围、编辑器和持久化边界；名称提示/诊断显示在 UI 边界通过 Document 元数据完成。
- `Document/Model::findByName()` 接收用户名称并执行规范化；`findByNameKey()` 只接受已经编码的精确 key。`findDimension()`/`findDimensionByKey()` 和 `findMacro()`/`findMacroByNameKey()` 同样分离。Resolver、DataCompiler、MacroExpansion、SimulationController 等内部调用使用 key 接口，不把编码文本误当作用户原名。
- ElementSnapshot 是编辑/撤销/导入 DTO，其 dimensions 保存用户显示名；ModelElement、ArrayValue 和执行计划内部保存编码 key。Capture 把内部维度 key 转回 displayName，Restore/Apply/setDimensions 再统一规范化，避免 DTO 中混入两种坐标。
- nameKey 编码不要求可反向取得 displayName；Document 始终同时保存原始显示名。字面量 `$` 写为 `$$`，其它不安全字符写为 `$hhhh`，非法内部转义不能进入 Document。
- 显式换行在 Model/Macro/Dimension 名称校验中统一拒绝，不能因内部转义能力而绕过官方规则。
- 维度元素同时提供裸元素和完整限定名匹配，二者都输出完整内部 key：`Boston → location.boston`、`Location.Boston → location.boston`，完整限定名优先；不得分两次输出成 `location.location.boston`。Binder 继续只接受完整 dimension.element。带引号输入按符号 displayName 与精确 key 分别匹配，避免对 key 二次编码。
- 用户创建/改名禁止使用全部配置保留名。XMILE 中的同名 aux 只是设置镜像：导入器先按 sim_specs 验证一致性，再跳过镜像，不创建 Document 元素；不一致时拒绝且原 Document 不变。缺失镜像允许，复杂到无法验证的镜像表达式明确拒绝。公式引用使用内部配置语义，视图不得生成悬空引用，参考输出比较不把这些镜像列当作导入变量。

## 3. 补全与键盘行为

- 候选覆盖全部内置函数、当前模型 Stock/Variable/Flow/Lookup/Data 和全部 Macro，包括未被引用的定义；不得遗漏 Lookup、Data 或 Macro 分类。
- 补全不按画布 Connector 过滤或隐藏候选：方程是语义权威，按连接过滤会造成"先画箭头才能写公式"的编辑死锁，并误伤数组、宏和远处变量的合法引用。首版也不做"已连接变量优先"排序；后续如引入，只允许调整顺序，不得隐藏候选。
- 多词函数按完整前缀匹配，例如输入 `RANDOM NO` 可匹配 `RANDOM NORMAL`；插入时替换整个函数前缀，而不是仅替换最后一个单词。
- 引号名称从未闭合双引号开始匹配，插入时替换整个未完成引用并生成完整转义结果。
- 补全弹窗可见时，Tab/Enter 插入当前项，未显式选择则使用首个匹配项；该按键不得跳到下一个输入框或提前结束公式。Escape 只关闭弹窗。
- 普通单行公式编辑器的 Enter 在没有补全确认时发出 editingFinished；Macro Body 允许 Enter 插入换行。弹窗颜色与高亮颜色一致，通过统一语义分类获取，不维护第二套配色。

## 4. 语法高亮

高亮直接针对用户 source，而不是把内部 AST 的字符区间未经映射套到用户文本。分类和默认颜色如下，后续主题调整必须同时更新高亮与补全：

| 分类 | 默认颜色 | 示例 |
| --- | --- | --- |
| Stock | `#2563EB` | Population |
| 普通 Variable | `#059669` | Birth Rate |
| Scalar Literal 常量 Variable | `#D97706` | Rate=2 |
| Flow | `#0D9488` | Inflow |
| 数值字面量 | `#B45309` | 1、.5、2e-3 |
| 运算符与结构符号 | `#7C3AED` | +、=、[]、() |
| 内置函数 | `#4F46E5` | RANDOM BETA |
| Macro | `#C026D3` | Scale |
| Lookup | `#CA8A04` | Capacity Table |
| Data | `#0891B2` | Observed Data |

- 双引号、转义和多词别名是名称的一部分；符号着色不得把引号名称内部的字符拆成无关运算符。
- 常量分类复用 `Document::isScalarLiteralVariable()`，不把数组 Literal、特殊模型设置或普通表达式误判为 Slider 常量。
- 对尚未完成或存在错误的输入仍尽量提供局部高亮，不因全局 Resolve 失败清空全部格式。

## 5. SourceSpan 与诊断

- 转换器除 parsedSource 外还生成内部文本到 source 的映射。多词函数压缩、变量加引号和转义变化都不得导致诊断落到用户文本的错误位置。
- Parser 和 AST 的原始节点位置属于 parsedSource；FormulaIssue 在构建边界转换为 source 坐标。需要向用户展示 ModelIssue 时统一使用 source 坐标。无法可靠映射时省略精确范围并保留元素/函数诊断，不使用猜测位置。
- Simulation 内部求值继续使用 parsedSource 坐标，公开运行期 ModelIssue 在创建时通过 ExpandedModel 中对应 Formula 的映射转换。普通变量使用主公式，Stock 初始化使用初值公式，显式数组元素错误使用该元素公式；不得一律拿主公式猜测数组元素位置。宏合成 Formula 没有完整映射时省略范围，宏内部方程则使用其保留的宏体映射。该转换只发生在错误出口，不给正常数值求值增加逐节点映射开销。
- 函数诊断由 Resolver 显式写入 `symbolName`，不从英文 message 截取。模型检查和编译失败统一为 `[Error] function_name: message` 或 `[Warning] element_name: message`；严重级别在最前，函数名优先于 owner，只有真正模型级问题显示 Model。
- 错误消息不在末尾重复 owner 名称，显示时统一补齐句号。编译出错时自动显示并 raise Model validation Dock。
- 高亮和错误定位共享转换结果，不能各自实现一套名称扫描规则。

## 6. 持久化与互操作

- QDS 只序列化 source。读取完整模型符号上下文后，为普通公式、Stock 初值、数组逐元素公式、宏体和默认参数统一重建 Formula。
- MDL 导入保留规范的用户可读 source，并与 QDS、公式编辑器共用转换器；不再保留私有内部文本作为第二条权威路径。所有需要转换的 MDL 函数都先映射到规范用户别名，例如 `PULSE → VENSIM PULSE`、多词随机函数保持 `RANDOM NORMAL` 等形式；随后共享转换器才生成 `vensim_pulse`、`random_normal` 等内部 nameKey。原生/XMILE `PULSE` 仍使用标准 `pulse`，因此不需要额外方言标记，其它函数也遵循同一“用户别名 → 内部公式”规则。
- MDL 导出使用适合该方言的 source；XMILE 导出按 XMILE 能力选择目标表示。任何导出都不得把仅供 Parser 的 parsedSource 误写为原始用户文本。
- Data 文件编辑器生成用户表示 `GET DIRECT DATA(...)`，内部转换由同一 Formula 构建完成，不在 UI 手工生成第二份 nameKey 公式。

## 7. 验证与 profile

### 7.1 名称与转换测试

- 覆盖多词函数、特殊字符引号名称、MDL 裸空格名称、转义、大小写、空格/下划线折叠、国际字符、单引号、字面量 `$`、首字符数字、点号/维度元素、未完成输入、未知函数和非法参数个数。
- 遍历 Core `builtinFunctionNames()` 的全部条目，而非抽样：每个友好名称生成合法参数数量的调用，验证唯一 nameKey、AST 和解析结果；另覆盖 TIME STEP/INITIAL TIME/FINAL TIME 与 PULSE/VENSIM PULSE 的语义差异。MDL 导出当前不存在，待 writer 功能实现后再要求写回遍历。
- 验证编码无碰撞：`A+B`、`A+EB`、`A.B`、`A$002EB` 等名称具有不同 key；Parser 不二次编码，用户显示名不暴露内部 key。
- 拒绝名称显式换行；普通空格补全不添加引号，特殊字符补全自动添加并转义。

### 7.2 从零 UI 建模与仿真

必须使用真实 MainWindow、工具栏、画布、公式编辑器、设置对话框和 Run 结果视图完成完整场景，不仅调用 Document 代替 UI：

1. 从空模型创建 Variable `Birth Rate`、Stock `Total Population` 和从 Cloud 到 Stock 的 Flow `Birth Flow`。
2. 通过公式编辑器分别输入 `0.1`、初值 `100` 和 `Birth Rate * Total Population`；名称输入和公式引用均不使用引号。
3. 通过 Simulation settings 选择 Euler，设置 0–2、TIME STEP=SAVEPER=1。
4. 点击 Run 并等待真实会话完成，在结果表格中选择/观察 `Total Population`，验证 `100、110、121`。
5. 保存并重开 QDS，确认用户公式仍为无引号 MDL 风格、内部 AST/nameKey 正确，再次运行结果一致。

### 7.3 通用回归

- 验证 source 原样保留、parsedSource/AST 等价、SourceSpan 映射、QDS 只保存 source、QDS/MDL/XMILE 适用往返、撤销/重做和真实仿真。
- 补全测试使用真实 EquationEditor 验证 Tab/Enter、多词前缀、引号插入、全部候选分类和 ForegroundRole 同色。
- 高亮测试逐分类验证颜色，包括函数长度变化后的用户文本位置。
- Profile 记录转换次数、AST 构建次数和映射分配，检查相同输入是否被重复转换；前台运行 Release profile，再做 Release 后 Debug 全量回归。
- 当前不引入跨编辑名称快照。已测得名称修订缓存对频繁结构编辑没有明确收益，因此不保留额外失效状态；后续若引入缓存必须重新以相同负载证明收益。

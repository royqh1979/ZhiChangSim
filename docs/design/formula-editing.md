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
- 模型元素补全使用当前 displayName，不直接把 nameKey 展示为变量名。无空格且符合原生标识符规则的名称直接插入；含空格或特殊字符时插入双引号并转义，例如 `"Observed Data"`。
- 用户仍可在 source 中输入合法 MDL 裸空格名称。转换器利用完整模型和宏局部作用域进行最长匹配，在 parsedSource 中生成明确的原生引用；未知或有歧义的边界必须报错，不能猜测。
- source 保留用户的大小写、空格、注释和函数别名。转换不得为了规范化而重写 source；rename 的公式引用更新仍通过 Document 的统一通道同时保持引用语义。
- Macro 不是 ModelElement，但按 MacroDefinition 的 displayName/nameKey 参与补全和高亮。宏参数、局部方程与全局名称的转换作用域沿用 MDL 宏规则。

## 3. 补全与键盘行为

- 候选覆盖全部内置函数、当前模型 Stock/Variable/Flow/Lookup/Data 和全部 Macro，包括未被引用的定义；不得遗漏 Lookup、Data 或 Macro 分类。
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
- 函数诊断由 Resolver 显式写入 `symbolName`，不从英文 message 截取。模型检查和编译失败统一为 `[Error] function_name: message` 或 `[Warning] element_name: message`；严重级别在最前，函数名优先于 owner，只有真正模型级问题显示 Model。
- 错误消息不在末尾重复 owner 名称，显示时统一补齐句号。编译出错时自动显示并 raise Model validation Dock。
- 高亮和错误定位共享转换结果，不能各自实现一套名称扫描规则。

## 6. 持久化与互操作

- QDS 只序列化 source。读取完整模型符号上下文后，为普通公式、Stock 初值、数组逐元素公式、宏体和默认参数统一重建 Formula。
- MDL 导入保留用户/MDL source，并与 QDS、公式编辑器共用转换器；不再保留私有转换结果作为第二条权威路径。
- MDL 导出使用适合该方言的 source；XMILE 导出按 XMILE 能力选择目标表示。任何导出都不得把仅供 Parser 的 parsedSource 误写为原始用户文本。
- Data 文件编辑器生成用户表示 `GET DIRECT DATA(...)`，内部转换由同一 Formula 构建完成，不在 UI 手工生成第二份 nameKey 公式。

## 7. 验证与 profile

- 覆盖多词函数、引号名称、MDL 裸空格名称、转义、大小写、未完成输入、未知函数和非法参数个数。
- 验证 source 原样保留、parsedSource/AST 等价、SourceSpan 映射、QDS 只保存 source、QDS/MDL 往返、撤销/重做和真实仿真。
- 补全测试使用真实 EquationEditor 验证 Tab/Enter、多词前缀、引号插入、全部候选分类和 ForegroundRole 同色。
- 高亮测试逐分类验证颜色，包括函数长度变化后的用户文本位置。
- Profile 记录转换次数、AST 构建次数和映射分配，检查相同输入是否被重复转换；前台运行 Release profile，再做 Release 后 Debug 全量回归。

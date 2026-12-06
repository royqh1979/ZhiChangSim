# 公式分析性能基线

## 公式分析、标量求值与数组模型

工具：`profile-formula 1000`。构建：MinGW GCC 8.1.0、Qt 5.15.18 静态 Release，Windows 11，R: 内存盘。

每轮构造一个包含变量引用、乘法、ABS 调用和 IF THEN ELSE 的公式，执行完整 `analyzeFormula()`，并验证 AST 存在、无诊断和节点计数。1000 个公式共产生 11000 个 AST 节点。模型分析基准另外创建 1 个 Stock、1000 个具名公式和 5000 个输入 Variable；每个公式有 6 个不同引用，最终验证 6000 个引用和 6000 条去重依赖边。求值基准复用这些已解析 AST，通过 EntityId 哈希表读取变量，验证 1000 个结果均为有限值并输出校验和。数组基准创建 1000 个 2×3 non-Apply-to-All 数组，每个数组 6 个公式引用同一个输入变量，验证 6000 棵元素 AST 和 1000 个去重变量引用。数组求值基准另建 1000 个 2×3 Apply-to-All 数组，执行标量广播与维度名下标，验证 6000 个输出值及校验和。初始化列表基准复用相同输出维度，对 1000 个六元素 ArrayLiteralNode 求值并验证 6000 个输出值及校验和。宏基准对 1000 个带默认实参的 Scale 调用分别测量 AST 展开与展开后求值，验证 1000 个结果及校验和。

| 操作 | 数量 | 总耗时 ms | 每公式 μs |
| --- | ---: | ---: | ---: |
| formula_analyze | 1000 | 2.501 | 2.501 |
| formula_nodes | 11000 | — | — |
| constant_formula_classification | 1000 | 0.8222 | 0.8222 |
| document_analysis | 1000 | 5.228 | 5.228 |
| formula_references | 6000 | — | — |
| formula_dependencies | 6000 | — | — |
| formula_evaluate | 1000 | 0.323 | 0.323 |
| evaluation_checksum | -6775 | — | — |
| array_analysis | 6000 | 6.388 | 1.065 |
| array_references | 1000 | — | — |
| array_evaluate | 1000 | 1.576 | 1.576 |
| array_values | 6000 | — | — |
| array_evaluation_checksum | 27000 | — | — |
| array_literal_evaluate | 1000 | 0.187 | 0.187 |
| array_literal_values | 6000 | — | — |
| array_literal_checksum | 21000 | — | — |
| macro_analysis | 1000 | 1.5826 | 1.5826 |
| macro_expansion | 1000 | 2.6849 | 2.6849 |
| macro_evaluate | 1000 | 0.9378 | 0.9378 |
| macro_checksum | 12000 | — | — |
| macro_nested_analysis | 1000 | 0.9946 | 0.9946 |
| macro_nested_expansion | 1000 | 5.8585 | 5.8585 |
| macro_nested_evaluate | 1000 | 1.7298 | 1.7298 |
| macro_nested_checksum | 4000 | — | — |

## 用户/内部双表示转换结果

新增 `user_formula_convert_parse` 固定输入包含空格变量、多词 RANDOM NORMAL 和特殊字符变量，校验用户文本、内部 nameKey、AST 和节点数。最终 1000 轮总耗时 8.5382 ms、每轮 8.5382 μs，共执行 2000 次用户/内部转换，checksum 为 80000。

同一插桩负载下，修改前后的关键对照为：

| 操作 | 修改前 | 最终复测 | 说明 |
| --- | ---: | ---: | --- |
| formula_analyze，1000 轮 | 2.501 ms | 7.1609 ms | 新增共享转换与位置映射；未隐藏该回退 |
| document_analysis，1000 轮 | 5.228 ms | 2.1364 ms | 分析本身未回退 |
| formula_evaluate，1000 轮 | 0.323 ms | 0.5403 ms | checksum=-6775，正常求值不做 SourceSpan 映射 |
| document_populate | 146.31 ms/100 轮 | 2967.7 ms/1000 轮 | 当前值是完整 1000 轮；不可直接与 100 轮比较 |
| array_populate | 49.84 ms/100 轮 | 5432.66 ms/1000 轮 | 同上，均为构建阶段 |

最终同轮还完成 array_analysis=1.8766 ms、array_evaluate=2.0072 ms、macro_analysis=1.422 ms、macro_expansion=3.9478 ms、macro_evaluate=1.0198 ms；各调用数与 checksum 均满足工具断言。最终运行期错误只在失败出口映射 SourceSpan，普通变量、Stock 初值和显式数组元素均使用各自 Formula，正常数值路径没有逐节点转换。

分阶段诊断显示最初双表示版本的 document_populate 100 轮为 20581.5 ms。重命名跳过无引用公式后降至 34.92 ms，再经别名首词索引和只索引多词/消歧项降至约 30 ms。最终完整 1000 轮为 2967.7 ms，替代了早期超过七分钟且无结果的运行。Profile 始终在前台直接运行 Release 可执行文件，未在调试器中计时。

`constant_formula_classification` 每轮分别确认一元正号数值为常量、含引用表达式不是常量，覆盖完整解析和 AST 判断。`formula_analyze` 只覆盖标量 Lexer、Pratt Parser、AST 所有权和节点遍历；`document_analysis` 覆盖完整模型的 AST、nameKey 符号解析、诊断、结构使用和依赖图构建；`formula_evaluate` 只覆盖就绪 AST 的递归求值和变量读取，不包含解析或符号分析；`array_analysis` 覆盖 1000 个数组的 6000 个逐元素公式分析，其单公式耗时以 6000 为分母；`array_evaluate` 覆盖 1000 个整体 Apply-to-All 数组求值，以 1000 为分母；`array_literal_evaluate` 覆盖 1000 个六元素初始化列表求值，同样以 1000 为分母。`macro_analysis` 只包含源级分析，`macro_expansion` 单独测量静态展开，`macro_evaluate` 只包含展开后求值；nested 行为四层嵌套调用。展开数据为三轮均值，修改前二次复杂度及增量索引对照见 [宏静态展开正确性与性能记录](static-macro-expansion.md)。各阶段是独立计时，不能相加。当前未引入跨编辑缓存。

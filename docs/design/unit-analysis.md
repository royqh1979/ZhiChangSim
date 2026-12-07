# 单位分析详细设计

状态：已定稿。功能定位见 [模型分析与验证工具设计](model-analysis.md) §6。Units Check 是独立的只读检查，不阻止 Run，不改变公式或单位，不进入普通 `validateDocument()` 重复输出。

## 1. 单位表达式与值

- 支持单位名、`*`、`/`、`^` 有符号整数指数和括号，例如 `Widget/Month/Person`、`kg*m/s^2`、`1/Year`、`fraction/Year`。
- 空字符串和 `dmnl` 是明确无量纲；指数映射为空即无量纲。解析失败产生 `invalid-unit-expression`，定位到声明该单位的变量。
- 单位名保持开放，无需注册。常见 SI 全名/别名归一（meter/metre、second、kilogram 等），并按基本量纲展开常见导出单位：`N=kg·m/s²`、`J=kg·m²/s²`、`W=kg·m²/s³`、`Pa=kg/(m·s²)`、`Hz=1/s`、`C=A·s`、`V=kg·m²/(A·s³)`。`kg` 与 `g`、不同词头单位不做数值换算或等同；未知名称（如 Widget、Person）保留为独立基本量纲。
- 单位字符串是模型数据，支持任意 Unicode 名称，不增加中文输入别名。独立 `UnitCatalog : QObject` 统一负责 SI 定义和符号显示翻译：`definition()` 提供别名/导出量纲，`displayName()` 通过 `QCoreApplication::translate("UnitCatalog", ...)` 翻译规范符号（如 `"N"` 显示为“牛顿”），未知名称原样返回。显式使用稳定的 `UnitCatalog` context，避免命名空间进入 Q_OBJECT 元对象类名后与 TS context 不一致，也避免短符号与其他界面文本冲突；`update-translations` 同时扫描 src/core 和 src/app。量纲比较始终使用统一符号，源码和测试中的中文只使用 Unicode 转义。
- `UnitValue` 保存单位名到整数指数的映射和 `unspecified` 标志。**未指定不等于无量纲**：数字字面量、未知函数和无法可靠推断的表达式返回未指定。
- 加减/比较要求已知量纲一致，若一侧未指定则采用另一侧；乘除合并指数，未指定不抹掉另一侧的已知量纲。目标单位为空时不检查赋值；表达式未指定时不报不匹配，已知量纲不同报 `unit-mismatch`。
- 这样 `productivity=1` 可标注 `Widget/Month/Person`，而 `Person + Widget` 会报错，避免把单位标注当作单位转换。

## 2. 公式推断

- 复用 ModelElement 已持有的 Formula AST，不重新解析公式。数组按变量级单位检查 apply-to-all 和每个非空 element equation；不建立逐元素不同单位。
- 引用读取被引用变量的声明单位；`TIME`、`INITIAL TIME`、`FINAL TIME`、`TIME STEP`、`SAVEPER` 使用 SimulationSettings.timeUnit。
- 四则运算、 unary ±、比较、MIN/MAX、ABS、IF_THEN_ELSE、SAMPLE IF TRUE、XIDZ/ZIDZ 按上述兼容规则；条件必须无量纲或未指定。
- EXP/LN/LOG/LOG10、三角函数要求参数无量纲并返回无量纲；LOG(X,Y) 两个参数都检查。POWER 要求指数无量纲，仅当指数是整数字面量时调整底数指数，否则未指定；SQRT 仅处理指数均为偶数的情况，否则未指定；MODULO 保留输入单位。
- SUM/MEAN/MEDIAN/MIN/MAX/STDV 保留输入单位；INITIAL、PREVIOUS、DELAY/SMOOTH 系列保留输入单位，其延迟/平滑时间参数必须为时间单位。PROD 等无法在本期可靠处理的函数返回未指定，不猜测。
- STEP/RAMP/PULSE/PULSE_TRAIN 返回无量纲并检查时间参数；SAMPLE IF TRUE 的条件无量纲。
- 宏调用首版返回未指定；不展开宏体单位推断。Lookup 只有输出单位声明，没有输入单位元数据，因此本期不检查 Lookup 输入单位。

## 3. Stock、Flow 与目标赋值

- 普通 Variable/Data/Lookup 的公式结果必须与声明单位兼容；Stock 的 initialEquation 必须与 Stock 单位兼容。
- Flow 的公式结果必须与 Flow 声明单位兼容。对每个连接到 Stock 的 Flow，Stock 单位必须等于 `Flow 单位 × 时间单位`；多个 Stock 共用 Flow 时逐一检查。
- 诊断使用 `ModelIssue`：`unit-mismatch`、`invalid-unit-expression`、`unit-time-mismatch`，文本给出变量、期望/实际单位和公式位置（能确定时保留 SourceSpan）。严重级别为 Error，但仅展示，不阻止运行。
- `validateUnits(const Document&)` 独立返回排序后的诊断，不重复公式结构检查。MainWindow 的 Units Check 启用并调用它，复用现有 issuesDock 和双击定位；零诊断时显示“Units check completed: no issues found.”完成项和状态栏消息，不复用模拟编译失败提示。

## 4. 非目标

- 不进行单位换算、单位别名归一化、分数指数、宏体单位推断、Lookup 输入单位或数组逐元素单位。
- 不增加单位编辑器、诊断抑制或单位检查阻塞运行。

## 5. 测试与 profile

- 单位解析：嵌套括号、负指数、非法表达式、dmnl、目标空单位。
- 运算：加减不匹配、乘除指数、未指定传播、比较、POWER/SQRT 边界。
- 函数与时间参数、数组 element equation、Stock 初值、Flow 与 Stock 动态关系、宏/复杂函数不猜测。
- 真实 `wfinv.mdl` 通过 Units Check；构造错误模型检查面板 Error 文本和双击定位，Run 不被阻止。
- Profile：500 个带常见单位的变量和公式，测量完整 `validateUnits()`，输出 AST 节点/诊断数量，确认没有重复公式解析和重复单位字符串解析。
- 完成后先 Release 后 Debug 全量回归，同步 NEWS、model-analysis 状态与 profile 索引。

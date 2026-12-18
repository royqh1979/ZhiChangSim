---
title: "知常仿真建模语言参考"
lang: zh-CN
---

# 知常仿真建模语言参考

本手册定义模型与计算语义。函数名不区分大小写，可按本文使用多词形式；示例统一使用大写。菜单与操作步骤见[用户指南](user-guide.md)。

## 1. 模型元素与方程

- **Stock**：具有初始方程，累积流入减流出，是累积量的首选表达。
- **Flow**：具有流量方程，连接 Stock 和/或 Cloud；端点方向决定其对 Stock 的贡献。
- **Variable**：具有普通公式、可选维度和逐元素公式；数值 Literal Variable 可声明为 Model Parameter。
- **Cloud**：无限物料源或汇，不产生结果序列。
- **Lookup**：命名点表，自身没有输出序列，由 Variable 或 Flow 调用。
- **Data**：Raw、Derived 或 External 时间序列，通过 Data 函数访问。
- **Connector**：记录因果依赖。正负极性和 Delay 是标注，实际计算由接收方公式决定。
- **Loop Identifier**：命名正反馈/负反馈/普通环标注，不是数值求解器。

模型定义与 View 投影分离。移动、隐藏投影不改变公式语义。图–公式一致性检查比较 Connector 与实际公式依赖。

## 2. 表达式、名称与数值

公式支持数字、变量引用、函数、括号、一元 `+`/`-`、四则运算、右结合乘方 `^`、比较、逻辑运算和条件表达式。显式条件值使用 `IF THEN ELSE(condition,a,b)`。含空格或标点的名称在导入或编辑时可能需要引用形式。

数字 Literal 可带正负号。包含引用或函数的表达式即使当前值恒定，也不是 Literal。`:NA:` 表示支持的上下文中的缺失数据。`INF()` 表示无穷，主要用于数学表达或校验示例；普通仿真中的非有限结果通常产生诊断，不会被静默接受。

数组普通下标从 1 开始。越界、非整数或非有限下标遵循数组访问规则，不任意四舍五入。后置 `'` 表示转置。

## 3. Model Parameters 与输入

三类标量数值可声明为 Model Parameter：

1. Literal Variable；
2. 数值 Stock 初值；
3. Constant Flow。

参数可带 min/max/step，用于交互控件和敏感性范围。仅参数值变化不推进定义 revision，也不要求 Plan 重编。参数角色、结构、公式或非参数 Literal 变化属于定义变化，即使某些情况下技术上可复用 Plan。

独立 Lookup 也可作为分类 Model Parameter，Current choice 选择命名备选表。Run 与 Snapshot 同时记录数值和 Lookup 输入。Monte Carlo 可为参数指定独立分布；更复杂依赖应在模型公式中显式表达，不能假设抽样器自动理解相关性。

## 4. 数组与维度

Dimension 是有序元素集合或定长范围。数组包含有序 dimensions、shape 和逻辑行主序 values。逐元素公式可特化 Apply-to-All 公式。

- 标量向兼容输出维度广播。
- 相同维度不同顺序按维度名映射。
- 缺维、长度冲突或丢弃输入维度会报错。
- `A[2]`、`A[Boston]`、`A[Location.Chicago]` 选择元素。
- `*` 选择整维，`a:b` 选择区间，省略尾部下标视为通配。
- `@n` 表示当前输出方程第 n 维。
- `dimension!` 是归约下标，供 VECTOR SELECT 等函数消费。
- `SUM`、`PROD`、`MEAN`、`STDDEV`、`MIN`、`MAX`、`VMIN`、`VMAX`、`SIZE`、`ELMCOUNT` 按各自签名执行归约。

除函数明确执行向量级操作外，数组状态、宏实例、延迟与随机样本按逻辑元素独立。

## 5. Lookup 点表

Lookup 使用严格递增、有限 X 点映射 X→Y。支持连续插值、离散阶梯和由 Lookup 类型或显式函数决定的外推。

独立 Lookup 可包含稳定 choiceKey 的命名备选表和默认选择。表值是不可变 Run Request 的输入；编辑表会使旧 Run 过期，但不改变已绑定调用布局。添加/移除内联 Lookup 会改变求值结构。

独立 Lookup 没有自身时间序列，应查看调用它的 Variable/Flow。参见 [lookup-demand.qds](../../examples/lookup-demand.qds) 和 [demand-distributions.qds](../../examples/demand-distributions.qds)。

## 6. Data 与外部输入

- **Raw Data**：保存显式时间/数值样本。
- **Derived Data**：Run 初始化时由模型输入生成序列。
- **External Data**：每次新分析读取授权来源。

Raw、Interpolate、Hold 等访问方式决定样本之间或域外如何取值。缺失值可保留 `:NA:`；访问规则不允许时不自动插值。同一分析内全部 Case 共享外部输入快照。派生序列按每个 Run 的输入重算，不写回 Document。

外部 Data 函数使用来源相关字符串参数。相对路径从授权分析基准目录解析。参照 [external-sales.qds](../../examples/external-sales.qds) 保持伴生文件位置。

## 7. 单位、NA 与诊断

单位表达式支持乘、除、幂以及已识别 SI/导出单位。Flow 单位必须与 Stock 单位除以时间相容。Units Check 诊断量纲问题，不自动换算，也不保证阻止所有 Run。

`:NA:` 是缺失标记，不是零，也不是普通 NaN。函数分别定义 NA 传播或开放边界。非法定义域、奇异矩阵、未知名称、不支持函数、非法状态位置和求解不收敛均为错误。分析结果时不能把失败 Case 替换成零。

图–公式一致性不同于量纲检查：Connector 未进入公式产生 Warning；公式依赖缺少 Connector 产生 Note。

## 8. 时间、积分与执行阶段

Simulation Settings 定义 INITIAL TIME、FINAL TIME、TIME STEP、SAVEPER。SAVEPER 控制输出保存间隔，不代替积分步。Euler/RK4 按状态函数阶段协议求值，缩短的末步使用实际步长。

Initialization 建立初值；Runtime 在当前点和积分阶段求值；Commit 函数只在完整接受步更新离散状态。RK4 中间阶段不得重复提交队列、批次、随机设计选择等离散事件。

依赖决定执行顺序。普通代数环无效，除非由受支持求解器拥有。状态输出与流量采样可能需要拆分调度，以读取正确的历史/当前状态。

## 9. 状态函数与求解器

`INTEG`/`INTEGR` 创建累积状态。Delay、Smooth、Forecast、Trend、财务、队列和 Conveyor 各有状态协议。每个 Run 拥有独立可变状态，Plan 和已发布 Run 不共享工作区。

`SIMULTANEOUS` 求解合法代数联立组。`FIND ZERO` 必须是整个右端，并引用同一合法组内残差变量。随机、外部加载、嵌套求解、输出副作用和非法状态依赖会被拒绝。FIND ZERO 支持缩放向量残差、批次、上一解复用和 method 重置；不收敛使 Run 失败。

## 10. 随机性与复现

随机函数在每次实际求值时取样，包括数组元素和积分阶段。Stream 0 使用 Run 默认流；非零 Stream ID 选择独立流；同 ID 调用共享序列。ID 必须是 0…2^31−1 的有限整数。

未固定 NOISE SEED 时，普通 Run 从时间生成种子。固定种子可复现未改变模型与 Plan；不同积分方法不承诺相同随机序列。Live/Interactive 使用会话种子政策隔离参数效应。

扩展 RANDOM 使用 `m,x` 截断区间，适用时使用 `h,r` 拉伸/平移，`s` 为 Stream ID。最多拒绝采样 2000 次后返回 NA。RANDOM UNIFORM 排除端点；离散函数只保证变换前为整数。

## 11. 宏

宏支持输入、默认表达式、局部方程、嵌套调用和多输出。编译期静态展开为独立执行模型，不是文本替换或递归运行期解释器。

实参在规定阶段只求值一次；每个展开实例具有独立局部变量和状态。输入、输出和局部名在作用域内唯一。直接/间接递归被拒绝。宏体或签名变化要求下一次 Run 重编，历史 Run 不变。参见 [macro-reporting.qds](../../examples/macro-reporting.qds)。

## 12. Assertions 与模型检查

**Boundary Check** 为元素声明可选最小值/最大值。**Conditional Assertion** 包含 enabled、precondition 和一个或多个 consequences（界面称“断言后件”）。开启 Assertion Checking 后，precondition 为真时所有断言后件必须成立。违例产生诊断并使 Run Failed，不能静默降级为成功结果。

关闭检查不会删除 QDS 中的断言。Boundary/Conditional Assertions 补充而不替代结构校验、Units Check 和求解诊断。参见 [assertion-checking.qds](../../examples/assertion-checking.qds)。

## 13. 内置函数目录

签名中方括号表示可选参数。复杂向量/状态函数除参数个数外，还必须满足位置与依赖约束。

### 13.1 标量数学与数组归约

| 函数 | 含义与边界 |
| --- | --- |
| `ABS(x)` | 绝对值。 |
| `ARCCOS(x)`、`ARCSIN(x)` | 反余弦/反正弦，定义域 [-1,1]。 |
| `ARCTAN(x)` | 反正切。 |
| `COS(x)`、`SIN(x)`、`TAN(x)` | 三角函数。 |
| `COSH(x)`、`SINH(x)`、`TANH(x)` | 双曲函数。 |
| `GAMMA LN(x)` | 合法正数定义域的 log gamma。 |
| `EXP(x)`、`LN(x)`、`LOG10(x)` | 指数、自然对数、常用对数；对数要求正数。 |
| `LOG(x[,base])` | 自然对数或指定合法底数。 |
| `SQRT(x)` | 平方根，x 非负。 |
| `POWER(x,y)` | 幂，非法非有限定义域失败。 |
| `MODULO(x,y)` | 余数，除数非零。 |
| `INT(x)`、`INTEGER(x)` | 按数值实现截断/整数化。 |
| `QUANTUM(x,q)` | 按非零 q 量化。 |
| `MIN(a[,b])`、`MAX(a[,b])` | 标量对或数组归约。 |
| `VMIN(array)`、`VMAX(array)` | 整数组最小/最大值。 |
| `SUM(array)`、`PROD(array)` | 和/积归约。 |
| `MEAN(array)`、`STDDEV(array)` | 均值/标准差归约。 |
| `SIZE(array)`、`ELMCOUNT(array)` | 数组尺寸/元素数。 |
| `RANK(array[,direction])` | 按支持的归约协议排名。 |
| `PI()`、`INF()` | 数学常量。 |
| `XIDZ(a,b,na)`、`ZIDZ(a,b)` | 定义零分母处理；XIDZ 在规定 0/0 情况返回 na，ZIDZ 返回零。 |
| `IF THEN ELSE(condition,a,b)` | 条件值，支持普通数组广播。 |

### 13.2 时间输入与历史

| 函数 | 含义 |
| --- | --- |
| `TIME()`、`INITIAL TIME()`、`FINAL TIME()`、`TIME STEP()` | 当前及配置时间。 |
| `STEP(height,start)` | start 前为 0，之后为 height。 |
| `RAMP(slope,start[,end])` | start 到可选 end 的线性斜坡，之后保持。 |
| `PULSE(start,width[,repeat])` | XMILE 风格脉冲；重复脉冲见 PULSE TRAIN。 |
| `VENSIM PULSE(start,width)` | 两参数 Vensim 0/1 脉冲。 |
| `PULSE TRAIN(start,width,repeat,final)` | 到 final 的重复脉冲。 |
| `INITIAL(x)`、`INIT(x)` | x 的初始化值。 |
| `REINITIAL(x)` | 按当前状态协议重读初始化表达式。 |
| `PREVIOUS(x,initial)` | 上一接受步值，无历史时使用 initial。 |
| `SAMPLE IF TRUE(condition,x,initial)` | 条件为真时缓存 x，NA 条件非法。 |
| `ACTIVE INITIAL(runtime,initial)` | 初始化用 initial，运行期用 runtime。 |
| `SELF()` | 支持的数组/求值上下文中的当前变量引用，不是通用独立仿真函数。 |

### 13.3 积分、延迟与财务状态

| 函数 | 含义 |
| --- | --- |
| `INTEG(rate,initial)`、`INTEGR(...)` | 从 initial 累积 rate。 |
| `DELAY(input,delay[,initial])` | 当前可变延迟协议。 |
| `DELAY FIXED(input,delay,initial)` | 固定延迟。 |
| `DELAY1(input,delay[,initial])`、`DELAY1I(input,delay,initial)` | 一阶物料延迟。 |
| `DELAY3(...)`、`DELAY3I(...)` | 三阶物料延迟。 |
| `DELAY N(input,delay,initial,order)`、`DELAYN(...)` | N 阶物料延迟，两种注册拼写等价。 |
| `DELAYP(input,delay)` | 管道物料延迟。 |
| `SMOOTH(input,time[,initial])`、`SMTH1(...)`、`SMOOTHI(...)` | 一阶信息平滑。 |
| `SMOOTH3(...)`、`SMTH3(...)`、`SMOOTH3I(...)` | 三阶平滑。 |
| `SMTHN(input,time,initial,order)` | N 阶平滑。 |
| `FORCST(input,time,horizon)`、`FORECAST(...)` | 基于积分趋势状态的预测。 |
| `TREND(input,time,initial)` | 积分状态趋势估计。 |
| `NPV(stream,discount,initial,factor)`、`NPVE(...)` | 净现值/等价财期值协议。 |
| `DEPRECIATE BY SCHEDULE(stream,schedule,initial,time,fraction)` | 计划年龄层折旧。 |
| `DEPRECIATE STRAIGHTLINE(stream,time,initial,fraction)` | 直线折旧。 |
| `INTERNAL RATE OF RETURN(stream,initial,time,fraction)` | 财期内部收益率。 |

### 13.4 队列、批次、Conveyor 与数组移动

| 函数 | 含义 |
| --- | --- |
| `QUEUE FIFO(inflow,outflow,profile,initial,ageRange)` | 离散最老先出队列，初始 profile 归一化。 |
| `QUEUE AGE AVERAGE(queue,quantile)` | 队列年龄均值/分位查询。 |
| `QUEUE AGE OLDEST(queue)` | 最老年龄。 |
| `QUEUE AGE IN RANGE(queue,min,max)` | 年龄区间数量，NA 为开放边界。 |
| `DELAY BATCH(input,bsize,btime,inibatch,initime,inibacklog)` | 单在制批次、backlog 与完成脉冲。 |
| `DELAY CONVEYOR(input,ctime,leak,initprofile,inittot,initctime)` | 带泄漏连续 Conveyor Level。 |
| `SHIFT IF TRUE(target,condition,count,accumulate,initial)` | 接受步移动可写 Stock/INTEG 目标，必须是完整 owner 表达式。 |

这些函数拥有状态，不能任意嵌套为代数子表达式；输入按执行 Plan 定义阶段采样或提交。

### 13.5 Lookup 函数

| 函数 | 含义 |
| --- | --- |
| `lookupName(x)` | 调用独立 Lookup；`LOOKUP(x)` 是支持上下文中的注册通用形式。 |
| `WITH LOOKUP(x,table)` | 应用显式点表。 |
| `LOOKUP EXTRAPOLATE(table,x)` | 插值并线性外推。 |
| `LOOKUP FORWARD(table,x)` | 向前/阶梯查表。 |
| `LOOKUP BACKWARD(table,x)` | 向后/阶梯查表。 |
| `LOOKUP AREA(table,x0,x1)` | 点表在区间内的面积。 |
| `LOOKUP INVERT(table,y)` | 首个 x 反演，域外或 NA 输入返回 NA。 |
| `LOOKUP SLOPE(table,x,mode)` | 分段斜率；域外 mode 0 返回 0、1 最近段、-1 NA。 |
| `VECTOR ELM MAP(vector,offset)` | 零基 flat 偏移映射。 |
| `VECTOR LOOKUP(vector,x,xmin,xmax,mode)` | 最后一维作为等距表 X；mode 0–9 覆盖值、面积、方向、外推、反演和斜率。 |

### 13.6 向量、选择与矩阵

| 函数 | 含义 |
| --- | --- |
| `VECTOR SELECT(values,selection,missing,action,mode)` | 使用归约下标选择，非法 action/mode 被拒绝。 |
| `VECTOR SORT ORDER(vector,direction)` | 最后一维稳定排序置换。 |
| `VECTOR RANK(vector,direction)` | 最后一维排名。 |
| `VECTOR REORDER(vector,order)` | 按合法置换重排。 |
| `INVERT MATRIX(matrix,n)` | 最后两维的 n×n 逆矩阵，前置维形成独立批次。 |

### 13.7 分配与市场函数

| 函数 | 含义 |
| --- | --- |
| `ALLOCATE BY PRIORITY(request,priority,supply,width,size)` | 最后一维按稳定优先级分配供给。 |
| `ALLOCATE AVAILABLE(request,profile,supply)` | 使用四值需求 profile 分配；未定义整数变体明确拒绝。 |
| `ALLOC P(request,priority,width,marketPriority)` | 单请求在市场优先级下的供给面积。 |
| `MARKETP(request,priority,width,supply,size)` | 求解请求集合的市场优先级。 |
| `DEMAND AT PRICE(request,profile,price)` | 四值 profile 的价格需求响应。 |
| `SUPPLY AT PRICE(supply,profile,price)` | 对应价格 profile 的供给响应。 |

请求、供给、概率、宽度和 profile 类型具有非负、有限和范围限制。参见 [market-allocation.qds](../../examples/market-allocation.qds)。

### 13.8 Data 访问

| 函数 | 含义 |
| --- | --- |
| `GET DATA AT TIME(data,time)` | 按 Data 访问规则取某时刻值。 |
| `GET DATA BETWEEN TIMES(data,from,to)` | 时间区间内的值/序列。 |
| `GET DATA FIRST TIME(data)`、`GET DATA LAST TIME(data)` | 首个/最后可用时间。 |
| `GET DATA TOTAL POINTS(data)` | 样本数。 |
| `GET DATA MIN(data,from,to)`、`GET DATA MAX(...)` | 时间范围最值。 |
| `GET DATA MEAN(data,from,to)`、`GET DATA MEDIAN(...)`、`GET DATA STDV(...)` | 时间范围统计。 |
| `GET DIRECT DATA(file,delimiter,format,cell)` | 读取支持的外部文本源，来源参数为字符串。 |
| `GET VDF DATA(...)` | 已注册四参数 VDF 接口，当前仿真引擎不支持。 |

### 13.9 代数求解器

| 函数 | 含义 |
| --- | --- |
| `SIMULTANEOUS(equations,initial)` | 求解合法联立代数组。 |
| `FIND ZERO(xs,z,zs,xi,n,skip,tol,maxIter,method)` | 使用受限 Broyden 协议求缩放标量/向量残差根。 |

### 13.10 基础随机分布

| 函数 | 分布 |
| --- | --- |
| `RANDOM(min,max[,stream])` | 开区间均匀分布。 |
| `NORMAL(mean,stddev[,stream])` | 正态，stddev=0 返回 mean。 |
| `LOGNORMAL(mean,stddev[,stream])` | 以输出均值/标准差参数化对数正态。 |
| `POISSON(mean[,stream])` | Poisson 整数分布。 |
| `EXPRND(mean[,stream])` | 正均值指数分布。 |

### 13.11 扩展 RANDOM 分布

`m,x` 为截断边界，`s` 为 Stream ID；适用时 `h,r` 为拉伸/平移参数。

| 函数 | 基础分布与额外参数 |
| --- | --- |
| `RANDOM 0 1()` | 默认流 0–1 均匀。 |
| `RANDOM UNIFORM(m,x,s)` | 无独立拉伸/平移的均匀分布。 |
| `RANDOM EXPONENTIAL(m,x,h,r,s)` | 单位均值指数。 |
| `RANDOM GAMMA(m,x,order,h,r,s)` | Gamma；order<1 按协议回退并警告。 |
| `RANDOM WEIBULL(m,x,shape,h,r,s)` | 变换前单位均值 Weibull。 |
| `RANDOM NORMAL(m,x,h,r,s)` | 均值 h、标准差 r 的正态。 |
| `RANDOM POISSON(m,x,mean,h,r,s)` | 非负均值 Poisson。 |
| `RANDOM BINOMIAL(m,x,p,n,h,r,s)` | 概率 p、四舍五入非负 n 的二项分布。 |
| `RANDOM NEGATIVE BINOMIAL(m,x,p,n,s)` | 包含规定成功次数偏移的负二项。 |
| `RANDOM BETA(m,x,a,b,h,r,s)` | 正 a,b 的 Beta。 |
| `RANDOM TRIANGULAR(m,x,start,peak,end,s)` | start<end 且 peak 在区间内的三角分布。 |
| `RANDOM LOOKUP(lookup,m,x,h,r,s)` | 对非负分段线性 Lookup 密度抽样。 |

### 13.12 Frequency、ECDF 与 Piecewise PDF

每个函数都有 6 参数模型 Lookup 形式和 7 参数直接数组形式：

```text
RANDOM FREQUENCY(lookup, m, x, h, r, s)
RANDOM FREQUENCY(xValues, weights, m, x, h, r, s)
RANDOM ECDF(lookup, m, x, h, r, s)
RANDOM ECDF(xValues, cumulative, m, x, h, r, s)
RANDOM PIECEWISE PDF(lookup, m, x, h, r, s)
RANDOM PIECEWISE PDF(xValues, density, m, x, h, r, s)
```

直接表必须是一维、等长、非空数组，X 有限且严格递增。Frequency 权重非负且总和为正；ECDF 概率在 `(0,1]` 严格递增且末值为 1；Piecewise PDF 密度非负且总面积为正。表格数组不增加输出维度。参见 [demand-distributions.qds](../../examples/demand-distributions.qds)。

### 13.13 普通仿真之外的注册接口

`X IF MISSING(a,b)`、`TIME SHIFT(x,shift)`、`CUMULATE(x)`、`CUMULATEF(x)` 仍是 `simulationSupported=false` 的兼容注册接口，不能描述为可执行普通 Run 的函数。名称被识别但参数个数错误、来源类型不支持或状态/求解上下文非法时，同样产生诊断。

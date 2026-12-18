# 分配、数据访问与代数求解器

## 分配与市场函数

| 函数 | 含义 |
| --- | --- |
| `ALLOCATE BY PRIORITY(request,priority,supply,width,size)` | 最后一维按稳定优先级分配供给。 |
| `ALLOCATE AVAILABLE(request,profile,supply)` | 使用四值需求 profile 分配；未定义整数变体明确拒绝。 |
| `ALLOC P(request,priority,width,marketPriority)` | 单请求在市场优先级下的供给面积。 |
| `MARKETP(request,priority,width,supply,size)` | 求解请求集合的市场优先级。 |
| `DEMAND AT PRICE(request,profile,price)` | 四值 profile 的价格需求响应。 |
| `SUPPLY AT PRICE(supply,profile,price)` | 对应价格 profile 的供给响应。 |

请求、供给、概率、宽度和 profile 类型具有非负、有限和范围限制，分配维按协议位于最后一维。`ALLOC P` 与 `MARKETP` 配套：后者求市场优先级，前者计算供给。应比较完整分配向量和守恒，不只看一个元素。参见 `market-allocation.qds`。

## 数据访问

| 函数 | 含义 |
| --- | --- |
| `GET DATA AT TIME(data,time)` | 按数据访问规则取某时刻值。 |
| `GET DATA BETWEEN TIMES(data,from,to)` | 时间区间内的值/序列。 |
| `GET DATA FIRST TIME(data)`、`GET DATA LAST TIME(data)` | 首个/最后可用时间。 |
| `GET DATA TOTAL POINTS(data)` | 样本数。 |
| `GET DATA MIN(data,from,to)`、`GET DATA MAX(...)` | 时间范围最值。 |
| `GET DATA MEAN(data,from,to)`、`GET DATA MEDIAN(...)`、`GET DATA STDV(...)` | 时间范围统计。 |
| `GET DIRECT DATA(file,delimiter,format,cell)` | 读取支持的外部文本源，来源参数为字符串。 |
| `GET VDF DATA(...)` | 已注册四参数 VDF 接口，当前仿真引擎不支持。 |

数据访问遵循 Raw/Interpolate/Hold 和缺失值规则。名称已注册不代表所有来源均已实现，GET VDF DATA 不能描述为可执行普通仿真。

## 代数求解器

| 函数 | 含义 |
| --- | --- |
| `SIMULTANEOUS(equations,initial)` | 求解合法联立代数组。 |
| `FIND ZERO(xs,z,zs,xi,n,skip,tol,maxIter,method)` | 使用受限 Broyden 协议求缩放标量/向量残差根。 |

FIND ZERO 必须是整个右端，并引用同一合法组内残差变量。随机、外部加载、嵌套求解、输出副作用和非法状态依赖会被拒绝。它支持缩放向量残差、批次、上一解复用和 method 重置；不收敛使运行失败，不能替换为零。参见 `market-equilibrium.qds`。

## 已注册但不支持的接口

`X IF MISSING(a,b)`、`TIME SHIFT(x,shift)`、`CUMULATE(x)`、`CUMULATEF(x)` 是 `simulationSupported=false` 的兼容注册接口，不能作为普通运行函数使用。

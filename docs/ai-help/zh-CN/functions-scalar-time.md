# 标量数学、归约、时间输入与历史值

签名中的方括号表示可选参数。所有函数仍遵守数组广播、缺失值、定义域和位置规则。

## 标量数学与归约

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
| `XIDZ(a,b,na)`、`ZIDZ(a,b)` | 零分母处理；XIDZ 在规定 0/0 情况返回 na，ZIDZ 返回零。 |
| `IF THEN ELSE(condition,a,b)` | 条件值，支持数组广播。 |

## 时间输入

| 函数 | 含义 |
| --- | --- |
| `TIME()`、`INITIAL TIME()`、`FINAL TIME()`、`TIME STEP()` | 当前及配置时间。 |
| `STEP(height,start)` | start 前为 0，之后为 height。 |
| `RAMP(slope,start[,end])` | start 到可选 end 的线性斜坡，之后保持。 |
| `PULSE(start,width[,repeat])` | XMILE 风格脉冲；重复脉冲见 PULSE TRAIN。 |
| `VENSIM PULSE(start,width)` | 两参数 Vensim 0/1 脉冲。 |
| `PULSE TRAIN(start,width,repeat,final)` | 到 final 的重复脉冲。 |

例如 `STEP(50, 20)` 在 TIME 20 增加 50 并保持。比较响应时保持积分方法和步长一致。

## 历史与初始化

| 函数 | 含义 |
| --- | --- |
| `INITIAL(x)`、`INIT(x)` | x 的初始化值。 |
| `REINITIAL(x)` | 按当前状态协议重读初始化表达式。 |
| `PREVIOUS(x,initial)` | 上一接受步值，无历史时使用 initial。 |
| `SAMPLE IF TRUE(condition,x,initial)` | 条件为真时缓存 x，NA 条件非法。 |
| `ACTIVE INITIAL(runtime,initial)` | 初始化用 initial，运行期用 runtime。 |
| `SELF()` | 支持的数组/求值上下文中的当前变量引用，不是通用独立仿真函数。 |

历史函数即使形式像代数函数也拥有状态。不能把提交重复到 RK4 中间阶段，也不能借它们绕过非法代数环。

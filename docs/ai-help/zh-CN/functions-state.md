# 积分、延迟、队列与财务状态

这些函数拥有状态或特殊执行阶段。每次运行状态独立，签名合法不代表可任意嵌套或构造任意代数环。

## 积分与延迟

| 函数 | 含义 |
| --- | --- |
| `INTEG(rate,initial)`、`INTEGR(...)` | 从 initial 累积 rate。 |
| `DELAY(input,delay[,initial])` | 当前可变延迟协议。 |
| `DELAY FIXED(input,delay,initial)` | 固定延迟。 |
| `DELAY1(input,delay[,initial])`、`DELAY1I(input,delay,initial)` | 一阶物料延迟。 |
| `DELAY3(...)`、`DELAY3I(...)` | 三阶物料延迟。 |
| `DELAY N(input,delay,initial,order)`、`DELAYN(...)` | N 阶物料延迟，两种注册拼写语义相同。 |
| `DELAYP(input,delay)` | 管道物料延迟。 |
| `SMOOTH(input,time[,initial])`、`SMTH1(...)`、`SMOOTHI(...)` | 一阶信息平滑。 |
| `SMOOTH3(...)`、`SMTH3(...)`、`SMOOTH3I(...)` | 三阶平滑。 |
| `SMTHN(input,time,initial,order)` | N 阶平滑。 |
| `FORCST(input,time,horizon)`、`FORECAST(...)` | 基于积分趋势状态的预测。 |
| `TREND(input,time,initial)` | 积分状态趋势估计。 |

`DELAY1(Orders, 3)` 连续响应，不是第三步瞬时移动。`SMOOTH` 平滑信息，不是守恒物料队列。延迟阶数和初值影响内部水平，应比较完整轨迹而非只看终值。

## 财务状态

| 函数 | 含义 |
| --- | --- |
| `NPV(stream,discount,initial,factor)`、`NPVE(...)` | 净现值/等价财期值协议。 |
| `DEPRECIATE BY SCHEDULE(stream,schedule,initial,time,fraction)` | 计划年龄层折旧。 |
| `DEPRECIATE STRAIGHTLINE(stream,time,initial,fraction)` | 直线折旧。 |
| `INTERNAL RATE OF RETURN(stream,initial,time,fraction)` | 财期内部收益率。 |

这些函数采用明确财期协议，时间步和保存间隔应与财期一致，不是通用连续时间利息公式。参见 `financial-investment.qds`、`asset-depreciation.qds`。

## 队列、批次、输送与数组移动

| 函数 | 含义 |
| --- | --- |
| `QUEUE FIFO(inflow,outflow,profile,initial,ageRange)` | 离散最老先出队列，初始 profile 归一化。 |
| `QUEUE AGE AVERAGE(queue,quantile)` | 队列年龄均值/分位查询。 |
| `QUEUE AGE OLDEST(queue)` | 最老年龄。 |
| `QUEUE AGE IN RANGE(queue,min,max)` | 年龄区间数量，NA 为开放边界。 |
| `DELAY BATCH(input,bsize,btime,inibatch,initime,inibacklog)` | 单在制批次、backlog 与完成脉冲。 |
| `DELAY CONVEYOR(input,ctime,leak,initprofile,inittot,initctime)` | 带泄漏连续输送水平。 |
| `SHIFT IF TRUE(target,condition,count,accumulate,initial)` | 接受步移动可写 Stock/INTEG 目标，必须是完整 owner 表达式。 |

这些函数不能任意嵌套为代数子表达式。输入按计划定义阶段采样或提交；完成脉冲或移动只在接受步发生，不在每个 RK4 阶段重复发生。

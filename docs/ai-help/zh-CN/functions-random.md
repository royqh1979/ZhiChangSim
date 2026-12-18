# 随机分布与可复现性

随机函数在每次实际求值时取样，包括数组元素和积分阶段。流 0 使用运行默认流；非零 Stream ID 选择独立流，同 ID 调用共享序列。ID 必须是 0…2^31−1 的有限整数。

未固定 NOISE SEED 时，普通运行从时间生成种子；固定种子可复现未改变模型与计划，不同积分方法不承诺相同随机序列。蒙特卡洛设计种子选择参数样本，运行种子驱动模型随机函数。

## 基础分布

| 函数 | 分布 |
| --- | --- |
| `RANDOM(min,max[,stream])` | 开区间均匀分布。 |
| `NORMAL(mean,stddev[,stream])` | 正态，stddev=0 返回 mean。 |
| `LOGNORMAL(mean,stddev[,stream])` | 以输出均值/标准差参数化对数正态。 |
| `POISSON(mean[,stream])` | Poisson 整数分布。 |
| `EXPRND(mean[,stream])` | 正均值指数分布。 |

## 扩展 RANDOM 分布

`m,x` 为截断边界，`s` 为 Stream ID；适用时 `h,r` 为拉伸/平移参数。最多拒绝采样 2000 次后返回 NA。RANDOM UNIFORM 排除端点；离散函数只保证变换前为整数。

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
| `RANDOM LOOKUP(lookup,m,x,h,r,s)` | 对非负分段线性查表密度抽样。 |

例如 `RANDOM UNIFORM(0, 20, 1)` 在截断区间内使用独立流 1。`RANDOM NORMAL(m,x,h,r,s)` 中 h 是均值、r 是标准差，不能套用其它分布的参数含义。

## 频数、经验累计与分段密度

每个函数都有 6 参数模型查表形式和 7 参数直接数组形式：

```text
RANDOM FREQUENCY(lookup, m, x, h, r, s)
RANDOM FREQUENCY(xValues, weights, m, x, h, r, s)
RANDOM ECDF(lookup, m, x, h, r, s)
RANDOM ECDF(xValues, cumulative, m, x, h, r, s)
RANDOM PIECEWISE PDF(lookup, m, x, h, r, s)
RANDOM PIECEWISE PDF(xValues, density, m, x, h, r, s)
```

直接表必须是一维、等长、非空数组，X 有限且严格递增。Frequency 权重非负且总和为正；ECDF 概率在 `(0,1]` 严格递增且末值为 1；Piecewise PDF 密度非负且总面积为正。表格数组不增加输出维度。

频数表、ECDF、分段 PDF 是分布类型；内联表和模型查表是表格来源。不要把查表当成第四种分布。`demand-distributions.qds` 演示两种形式和独立流。

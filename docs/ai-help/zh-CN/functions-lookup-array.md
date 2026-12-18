# 查表、向量、选择与矩阵函数

## 查表运算

| 函数 | 含义 |
| --- | --- |
| `lookupName(x)` | 调用独立查表；`LOOKUP(x)` 是支持上下文中的注册通用形式。 |
| `WITH LOOKUP(x,table)` | 应用显式点表。 |
| `LOOKUP EXTRAPOLATE(table,x)` | 插值并线性外推。 |
| `LOOKUP FORWARD(table,x)` | 向前/阶梯查表。 |
| `LOOKUP BACKWARD(table,x)` | 向后/阶梯查表。 |
| `LOOKUP AREA(table,x0,x1)` | 点表在区间内的面积。 |
| `LOOKUP INVERT(table,y)` | 首个 x 反演，域外或 NA 输入返回 NA。 |
| `LOOKUP SLOPE(table,x,mode)` | 分段斜率；域外 mode 0 返回 0、1 最近段、-1 NA。 |
| `VECTOR ELM MAP(vector,offset)` | 零基扁平偏移映射。 |
| `VECTOR LOOKUP(vector,x,xmin,xmax,mode)` | 最后一维作为等距表 X；mode 0–9 覆盖值、面积、方向、外推、反演和斜率。 |

独立查表调用使用当前运行输入选择的表。显式点表操作仍要求合法形状和严格递增有限 X。不能把查表对象与暴露其结果序列的变量混为一谈。

## 向量选择与排序

| 函数 | 含义 |
| --- | --- |
| `VECTOR SELECT(values,selection,missing,action,mode)` | 使用归约下标选择，非法 action/mode 被拒绝。 |
| `VECTOR SORT ORDER(vector,direction)` | 最后一维稳定排序置换。 |
| `VECTOR RANK(vector,direction)` | 最后一维排名。 |
| `VECTOR REORDER(vector,order)` | 按合法置换重排。 |
| `INVERT MATRIX(matrix,n)` | 最后两维的 n×n 逆矩阵，前置维形成独立批次。 |

`VECTOR SORT ORDER` 返回置换而非排序后的值，应把该顺序传给 `VECTOR REORDER`；`VECTOR RANK` 返回排名。方向和 action/mode 是协议值，不是任意布尔值。

`INVERT MATRIX(matrix, 2)` 的末两维为 2×2，前置维形成独立批次。奇异矩阵是错误，不能替换成零矩阵；逻辑值保持行主序。参见 `array-operations.qds`、`matrix-analysis.qds`。

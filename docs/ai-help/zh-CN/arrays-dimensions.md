# 数组、维度与元素访问

## 维度与值

维度是有序命名元素集合或定长范围，使用前通过 `define_dimension` 创建；首版 AI 协议不更新或删除维度。数组元素声明有序 `dimensions`、Apply-to-All 公式和可选 `elementEquations` 特化。

数组具有形状和逻辑行主序值，最后一维在扁平值中最快变化。不能把逻辑行主序与显示方向混淆，也不能把首值当作完整结果。`get_run_series` 分页返回数组维度和值。

## 广播与映射

标量向兼容输出维度广播。相同维度不同顺序按维度名映射。除函数明确定义归约外，缺维、长度冲突或丢弃输入维度均为错误。

除函数明确执行向量级操作外，数组状态、宏实例、延迟和随机样本按逻辑元素独立。

## 下标

普通下标从 1 开始：

```text
A[2]
A[Boston]
A[Location.Chicago]
```

`*` 选择整维，`a:b` 选择区间，省略尾部下标视为通配。`@n` 表示当前输出方程第 n 维。`dimension!` 是归约下标，供 VECTOR SELECT 等函数消费。

越界、非整数或非有限普通标量下标遵循数组访问规则，不任意四舍五入。后置 `'` 转置数组。

## 归约与访问函数

`SUM`、`PROD`、`MEAN`、`STDDEV`、`MIN`、`MAX`、`VMIN`、`VMAX`、`SIZE`、`ELMCOUNT`、`RANK` 按签名执行整数组或归约操作。`VECTOR ELM MAP` 使用零基扁平偏移，不能与普通一基下标混淆。

`array-operations.qds` 演示排序/排名，`matrix-analysis.qds` 演示末两维批量矩阵，`market-allocation.qds` 演示末维分配。

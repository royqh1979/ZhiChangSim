# 查表、数据与数组

## 查表与备选表

查表把严格递增的 X 点映射为 Y。连续、离散和外推行为均有明确规则。独立查表自身没有结果序列，应查看调用它的变量或流量。

打开 [lookup-demand.qds](../../examples/lookup-demand.qds)，编辑 `Demand Curve`。Base 和 High 是具有稳定选择键的命名备选表。在模型参数或画布组合框中改变当前选择，并分别创建 Run：

- Base 在 TIME 2.5、10 时为 30、100；
- High 在相同时为 50、120。

修改表定义会使旧 Run 过期，即使执行计划可以复用；仅改变当前选择不改变模型定义。命名 Run 和快照会记录该选择。

## 原始与派生数据

原始数据保存显式时间/数值样本。派生数据在每次 Run 初始化时使用该次输入计算序列，不写回文档。

Raw、Interpolate、HoldBackward、LookForward 决定样本之间和域外取值。`:NA:` 表示缺失而非零，访问规则不允许时不自动插值。

## 外部文件

打开 [external-sales.qds](../../examples/external-sales.qds)，保持 `external-sales.csv` 与其同目录。Raw 方式下，TIME 0…4 的 `Observed Sales` 为 100、120、NA、150、170；Interpolate 会把 TIME 2 补为 135。

把 `Sales Scale` 改为 2 并重新运行，`Scaled Sales` 为 200、240、NA、300、340，因为派生数据按新 Run 重新初始化。源 CSV 和旧 Run 不变。

每次新分析读取外部来源，同一分析的全部案例共享输入快照，不因参数案例重复读取。外部来源后来改变时，历史 Run 不保证可重新复现，但其已计算结果保持不可变。

## 数组与维度

维度是有序元素集合或定长范围。数组声明有序维度，并可用逐元素公式特化 Apply-to-All 公式。逻辑值采用行主序。

普通下标从 1 开始：

```text
A[2]
A[Boston]
A[Location.Chicago]
```

`*` 选择整维，`a:b` 选择区间，省略尾部下标视为通配，`@n` 表示当前输出维度，`dimension!` 表示归约下标。标量广播；相同维度不同顺序按名称映射；缺维或不兼容会报错。

### 示例

- [array-operations.qds](../../examples/array-operations.qds)：排序返回用于重排公司收入的顺序，升序为 2500、3000、5000、6000、8000。
- [matrix-analysis.qds](../../examples/matrix-analysis.qds)：逆矩阵在末两维计算，前置维形成独立批次。
- [market-allocation.qds](../../examples/market-allocation.qds)：按要求的末维分配，并在示例条件下保持总量守恒。

不能把首个显示值当作完整数组。当前界面逐元素展示有限时，使用完整数组结果接口或测试核对。准确签名与缺失值规则见建模语言参考。

下一步阅读[高级建模](advanced.md)。

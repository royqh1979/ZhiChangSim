# 隐藏层级（Hide Level）设计

状态：已实现，待验收。动机：MDL 导入必须忠实表达 Vensim 的 hid 字段（wfinv.mdl 的 target workforce→Workforce 箭头 hid=1，PLE 默认不显示而我们误显示）；隐藏机制本身是 CLD/教学图的常用组织手段。参考：[Vensim Sketch Object Detail](https://www.vensim.com/documentation/24305.html)、[Edit Menu](https://www.vensim.com/documentation/editmenusketch.html)、[Arrow Options](https://www.vensim.com/documentation/23025.html)。

## 1. 语义

- 每个可显示元素（Variable/Stock/Flow 实体、Cloud、Comment、Connector）有**隐藏层级**：0 = Unhidden（恒可见），1..16 = 第几层。默认 0。
- 另有独立的 **`exactLevel` 标志**（对应 MDL hid 的第 6 位）：设置后元素**仅当视图层级恰好等于其层级时**可见，用于"只在这一层出现"的内容。
- 视图有**当前显示层级**（默认 0）。可见性规则：层级 0 → 恒可见；`exactLevel` → 视图层级 == 元素层级；否则 → 元素层级 ≤ 视图层级。
- 隐藏元素：不渲染、不参与命中/框选、不进入 PNG 导出与复制；模型语义（方程、仿真、分析）完全不受影响——隐藏是纯视图状态。
- 视图层级是窗口状态，不持久化到文档（每次打开回到 0，与 PLE 一致）；元素层级和 `exactLevel` 持久化到 `.qds` diagram 段并参与撤销。

## 2. 交互

- **Edit 菜单与元素右键菜单**共享两个子菜单（同一组 QAction，不复制逻辑；右键先置为唯一选中，沿用现有右键即选中惯例）：
  - `Hide to Level`：Unhidden、1..16——设置层级并清除 `exactLevel`。
  - `Only Appear on Level`：All levels（清除标志）、1..16——设置层级并置 `exactLevel`。
  - 两个子菜单作用于当前选中的全部可显示元素，无选择时禁用；设置后按可见性规则变为不可见的元素同时失去选中。
- **View 菜单**：`View Level` 子菜单（0..16，当前层级勾选），调大即逐层显现。
- **状态栏指示器**：缩放与视图层级显示为状态栏右侧的可点击指示器（`Zoom: 100%`、`Level: 0`），点击弹出小悬浮框（QSpinBox）直接输入数值；与 View 菜单共享同一场景/视图状态，不复制逻辑。缩放指示器点击按显式百分比设置缩放。
- **状态栏精简**：移除光标位置和视口位置提示（网格吸附与对齐工具已覆盖精确摆放需求，视口位置与滚动条重复），状态栏只保留临时消息和 Zoom/Level 指示器；既有 `cursorPositionStatus` 测试随之移除。
- 修改层级或 `exactLevel` 要求元素当前可见（隐藏元素无法选中；先调大 View Level 再操作）——与 Vensim 操作路径一致。
- 复制粘贴、删除对当前可见元素按现状语义工作；隐藏元素不被框选，因此不会被误删/误复制。

## 3. 持久化与互操作

- QDS：diagram 段每个元素记录 `hideLevel`（缺省 0）和 `exactLevel`（缺省 false）。
- MDL：本项目 MDL 仅导入、无导出。导入读取 arrow 记录的 `hid`（parts[5]）和 word 记录的 `hid`（parts[9]）：第 6 位（值 32）→ `exactLevel`；其余位为层级，**大于 16 时钳位到 16**（不掩码丢弃高位）。导入 hid≠0 的元素以对应层级进入文档，不再产生 warning（数据保留）。
- XMILE：无隐藏概念（实施时核实）；导出时隐藏元素按可见内容导出（不丢结构），在导出文档中注明该差异。
- 本功能实施后，MDL 导入 wfinv.mdl 不再显示 target workforce→Workforce 箭头（默认视图层级 0）——即原 bug 的修复路径。

## 4. 实现要点

- 所有可显示元素的共同基类是 `DocumentElement`（下分语义实体 `ModelElement` 与纯视图 `ViewElement`），但按既有架构，视图状态不进元素类：位置/路由/字体存于 `DiagramDefinition` 的按 EntityId 索引表。隐藏层级同属图面状态，存 `DiagramDefinition::m_hideLevels`（层级 + exactLevel 合并为一个 quint8：位 0..4 层级、位 5 即 exactLevel），不在 DocumentElement/ViewElement 上加字段。
- `ElementData` 增加 `hideLevel`（quint8，纯层级）与 `exactHideLevel`（bool）两个字段并纳入相等比较，与 position/route/font 同一 DTO 通道；capture/restore/apply/replaceDefinition 自动覆盖撤销与复制。Document 移动构造/赋值同步转移 `m_hideLevels`（该路径曾遗漏导致往返丢失，已有测试锁定）。
- Document 增加 `setHideLevel(ids, level, exactLevel)` 命令入口；DiagramScene 按可见性规则过滤 Item 的可见性（item->setVisible），视图层级变化时刷新。
- Connector 的可见性还要求两端点均可见（端点隐藏时连线不可见）。
- 锁定编辑时 Hide to Level / Only Appear on Level 禁用（改变文档）；View Level 是纯窗口状态，锁定下仍可调。

## 5. 测试与 profile

- 层级/exactLevel 设置、撤销/重做、复制粘贴、持久化往返。
- 可见性规则矩阵：层级 × exactLevel × 视图层级；端点隐藏时 Connector 不可见。
- 两个子菜单经 Edit 菜单和右键菜单行为一致；设置后不可见元素失去选中；锁定禁用。
- MDL 往返：hid 双向映射（含 bit 6 与钳位）；wfinv 回归（隐藏箭头不可见但保留）；Query_file 等含 hid 的语料模型导入正常。
- 隐藏元素不参与命中、框选、导出图像。
- profile：本功能为视图状态增量，测量含大量隐藏元素的文档打开与视图层级切换耗时（Release 前台）；完成后 Release 后 Debug 全量回归。

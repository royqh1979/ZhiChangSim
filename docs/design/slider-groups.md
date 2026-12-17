# 画布 Parameter Panel 设计

状态：已定稿；数值面板与 Lookup 混合参数 UI 均已实现并完成双构建回归，待审核。本文细化 [可视化工作区](visualization-workspace.md) §8 与 [实时仿真](live-simulation.md) §1.1；用户已明确取消“每个 View 至多一个”的限制，并逐行评审控件布局与拖动规则。

## 1. 定位与范围

画布 Parameter Panel（内部沿用 SliderGroup 命名）是 View 私有的持久画布面板，把一组模型参数集中放置在模型构图或结果图旁。每个 View 可创建任意多个面板，同一参数可重复出现在同 View 的不同面板和不同 View 中；所有控件通过 DocumentController 编辑同一模型值，不保存第二份参数值。Lookup 参数加入后，数值成员保持两行 Slider，Lookup 成员使用单行名称和 ComboBox；详细交互见 [Lookup 参数与备选表 UI 设计](lookup-parameter-ui.md)。

本阶段包括：Core 定义与级联、Controller 命令、紧凑控件与共享画布几何、成员配置、多 View、复制粘贴、Layer、QDS、undo/redo、Live 同步、删除 Constants Dock，以及专项测试和 profile。

非目标：任意 Widget 容器、通用仪表盘、多变量自定义图、参数扫描 UI、面板标题/自定义标题、面板网格或分列布局、自动滚动条、自动撑大、文本编辑、快照值回写和第二套实时执行通道。

## 2. 权威模型

`SliderGroupDefinition : ViewElement` 使用追加的 `ElementKind::SliderGroup`：

```text
SliderGroupDefinition::Data
├─ ordered parameter EntityIds   组内有序绑定，不允许同组重复
└─ width / height             Scene 单位，默认 320×160，最小 200×60

ViewProjection
└─ position / LayerId / font  继续复用现有投影
```

- 面板是 View 私有对象，复制到其它 View、Duplicate View 或同文档复制时分配新 EntityId；参数绑定仍指向共享模型实体。同 View 多面板没有 singleton 限制。
- 同文档粘贴保留参数EntityId；跨文档粘贴按 nameKey 重映射，只保留目标模型中合法存在的 Model Parameter，无法映射的绑定丢弃，不留悬空 ID。
- 删除参数时，Document 在同一原子 ChangeSet 中从所有面板移除绑定并保留空面板。取消 Model Parameter 时保留绑定但不生成活动控件，恢复参数声明后可再次使用；重命名不影响 EntityId 绑定。
- 组配置、尺寸、位置、Layer、创建/删除/复制全部进入 undo/redo 和 QDS。参数当前值只经 `setModelParameterValue()` 修改，沿用现有单次手势 undo 宏和 modelDefinitionRevision/planRevision 规则。
- QDS version 2 追加 sliderGroup 元素及有序 parameter 引用；读取时与投影、Flow/Connector 端点一样通过统一 UidMap 把文件 UID 映射为恢复后的 EntityId，不能保留原始数字引用。含 NOISE SEED 等导致模型元素恢复顺序变化的文档也必须保持绑定身份和顺序。不保存 QWidget、QGraphicsItem、当前值副本或选择状态。MDL/XMILE 没有等价表达时按既有警告边界丢弃，不伪造标准对象。

## 3. 创建与成员配置

- 绘图工具栏在 Canvas Chart 后保留独立 **Parameter Panel** 动作，与其它绘图元素共用点击放置、预览和连续创建交互，不进入 Simulation 工具栏。动作不改变 Workbench 或当前选择；内部 action/objectName 继续沿用 sliderGroup 以保持测试和代码身份稳定。
- 创建时若当前选择包含 Model Parameter，则按显示名排序加入这些实体；否则加入当前模型全部 Model Parameter，同样按显示名排序。允许随后通过设置改变成员。
- 面板右键复用 DiagramScene 公共 Display properties、Layer/View、复制、删除和 Lock 操作，另提供 `Parameter Panel Settings...`，不提供 Formula editor。面板是 View 私有对象，只提供 Remove from View；不提供 Delete from Model，也不显示局部/全局删除选择。局部删除直接删除面板定义并支持 undo。设置对话框只提供按显示名排序的 Model Parameter 多选列表，确认后按该顺序保存绑定；不提供另一套变量公式编辑器。
- 同 View 可重复创建和复制面板，不做数量限制。空绑定面板合法，只显示外框。

## 4. 紧凑布局与交互

面板没有标题、标题栏或分隔线，内容从第一组控件开始。每个参数固定占两行：

```text
┌─────────────────────────────┐
│ productivity           1.00 │
│ [──────●─────────────────]  │
│ inventory coverage     3.00 │
│ [────●────────────────────] │
└─────────────────────────────┘
```

- 第一行是省略显示的变量名和右对齐当前值，完整名称与当前值可经 tooltip 查看；第二行只有 Slider，不显示 min/max 文本。
- 面板外边距 4px，控件行距 2px；默认 320×160，最小 200×60。没有横向或纵向滚动条，内容按面板边界裁剪，不自动撑大，用户通过八向手柄自行调整。
- 只有 Slider 接收改值拖动，高度由 Qt 按当前字体和样式决定，不强制像素最小高度，并使用 `Qt::SizeHorCursor` 表示水平调值；Lookup ComboBox 及其弹出容器/列表视图直接处理鼠标，不转发为面板拖动。变量名、当前值、边框及控件间空白使用拖动手型并用于移动整个面板，文本不可选择或编辑。
- 单选面板显示与 Chart 相同的八向手柄，多选不显示；角/边调整保持对边/对角不动，释放时一次提交尺寸和位置。
- 全局 Lock model 禁止几何、成员配置和删除，但仍允许合法参数Slider 改值。所属 Layer Locked 禁止整个面板的几何、配置和值编辑；Visible 控制整个面板。
- 现有选中变量下方的单变量 ModelParameterSlider 继续保留。同一参数的所有面板实例、单变量 Slider 和其它编辑入口通过 documentChanged 同步，Live 只复用现有 SimulationController 会话。

## 5. 共享画布几何与职责

不复制 ChartItem 的外框、代理和八向缩放实现。提取共享 `CanvasWidgetItem` 几何基类，统一：

- body/contents/proxy 几何、选择和移动、八个子手柄、单选命中、对边/对角固定、最小尺寸和释放提交；
- Chart 的标题区作为子类内容扩展，画布 Slider 面板 的标题高度为零；
- Scene 只针对基类同步手柄、拖拽、预览、复制和 Layer，子类分别处理 ChartDefinition 与 SliderGroupDefinition 的刷新和提交。

`ModelParameterSlider` 保留现有单变量模式，并增加面板紧凑模式。两种模式共享参数识别、Range、步进、当前值格式化、DocumentController 写入和手势 undo 宏，不复制编辑算法。SliderGroupWidget 只管理有序控件实例和裁剪布局。

## 6. Constants Dock 迁移

持久面板及其测试/profile 验收后删除 Constants Dock、对应 Panel 菜单入口和布局恢复分支，不保留等价表格兼容层。公式编辑器、单变量 Slider 和 画布 Slider 面板 继续覆盖常量编辑；Model、Layer、Model Check 仍是仅有的常驻 Dock。

## 7. 测试

新增独立 `TestSliderGroups` 应用 Suite，并在 Core/IO 既有 Suite 增加对应断言：

- Core：同 View 多面板、有序/重复/缺失绑定、尺寸校验、删除参数原子级联、复制/恢复和 undo/redo。
- IO：完整 QDS 往返、多 View、空组、非法尺寸/重复或未知引用拒绝；MDL/XMILE 丢弃诊断不扩大。
- 创建与设置：选中参数/全部参数、多个面板、空组、成员编辑、公共右键、复制到 View/Layer、粘贴重映射。
- 紧凑布局：无标题、两行控件、4px/2px 边距、无滚动条、裁剪、最小尺寸、八向调整、非 Slider 区域拖动。
- 同步与锁定：同参数多面板/多 View 同步、Range 更新、手势 undo、Layer Locked、全局 Lock 例外、Live latest-wins 和不重编译。
- 删除参数保留空面板、非参数绑定、reset、View 切换、销毁顺序和 Constants Dock 移除。

## 8. Profile

新增 `profile-slider-groups`，Release 前台运行，固定 10 个面板、每面板 20 个参数：

- 创建面板与控件数、分配、实际 Proxy/手柄数；
- 同一参数更新后的目标控件刷新次数、非目标控件刷新次数、面板重建次数和 planRevision；
- 单面板 resize 与 View 恢复，确认没有横向/纵向滚动控件和全场景重复创建；
- QDS 保存/打开往返及绑定数。

记录总耗时、归一化耗时、调用/刷新次数和结论；不以时间记录代替冗余审查，不预设虚拟控件或缓存。完成后执行 Release 后 Debug 全量回归并停止等待审核。

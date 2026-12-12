# 持久 Slider Group 与共享画布几何计划

创建时间：2026-12-12 11:01:56（Asia/Shanghai）

## 目标与范围

在 `feature/slider-groups` 实施 6B：持久、View 私有的 Slider Group 画布面板，并删除 Constants Dock。用户已明确修正规格：每个 View 可创建任意多个面板；同一 Literal 可重复出现在不同面板和 View；无标题、无滚动条、4px 外边距和 2px 行距；每个变量仅显示“名称＋当前值”和一行 Slider；除 Slider 外的变量名、数值、边框和空白都用于拖动面板。

详细权威设计见 `docs/design/slider-groups.md`。范围包括 Core/Controller/QDS、成员勾选配置、共享画布几何、复制/删除/undo、多 View/Layer/Live、测试和 profile，不改变积分、Run 或 Worker 语义。

## 结构问题与目标模型

直接复制 ChartItem 会产生第二套外框、代理、八向手柄和 resize 提交路径，违反单一职责。先提取共享 `CanvasWidgetItem` 几何基类，ChartItem 保留标题和图表内容，SliderGroupItem 使用零标题高度和紧凑输入内容；Scene 的公共右键、移动、复制、Layer 和手柄逻辑只面向基类。

SliderGroupDefinition 持有有序 Literal EntityId 和尺寸，ViewProjection 持有位置/Layer。Literal 值仍只有 Document 一份，ScalarLiteralSlider 的两种布局共享同一个编辑实现。删除 Literal 原子移除所有面板绑定，公式暂时非 Literal 只禁用对应控件，不制造第二份值状态。

## 步骤

1. 用户逐行确认面板布局、无数量限制、公共右键和勾选配置，更新当前设计与工作区 history。
2. 先写 Core/IO/App 失败测试，覆盖同 View 多面板、勾选成员、紧凑布局、无滚动、拖动、级联、复制、QDS 和锁定。
3. 完成共享 CanvasWidgetItem 垂直迁移并保持全部 Chart 测试，再实现 SliderGroupDefinition、Controller 和 QDS。
4. 实现紧凑 ScalarLiteralSlider 模式、SliderGroupWidget/Item、成员对话框、创建和公共菜单；同步多实例与 Live。
5. 删除 Constants Dock 及布局兼容入口，更新翻译、NEWS 和文档。
6. 运行专项、前台 `profile-slider-groups`、Release 后 Debug 全量回归和自我审核，停止等待用户审核。

## 非目标与验收边界

不做单 View singleton、多列布局、面板标题、滚动条、自动撑大、文本编辑、任意 Widget 容器或第二套实时执行通道。不得为保留 Constants 而留下等价兼容面板。

验收必须证明：同 View 多面板及同 Literal 同步；只有 Slider 改值而其它区域拖动；无滚动条且用户 resize；公共右键和勾选配置可用；删除/复制/QDS/undo 完整；Layer Locked 与全局 Lock 例外正确；Chart 既有几何测试不回归；无第二套颜色式平行状态或重复 resize 实现。未经明确授权不提交、合并或推送。

## 实施记录

- Core 增加 SliderGroupDefinition 与 ElementKind::SliderGroup，支持同 View 多面板、绑定校验、Duplicate View 和 Literal 删除级联；QDS version 2 完整保存多 View、有序绑定和尺寸，非法引用拒绝。Core/TestViews 与 IO/TestViewFiles 全部通过。
- CanvasWidgetItem 统一 Chart/Slider 的外框、代理、八向手柄和 resize 提交；全部既有 Canvas Chart 测试通过。Controller 实现配置、缩放、复制、粘贴重映射和原子删除，撤销时先恢复 Literal 再恢复面板绑定。
- ScalarLiteralSlider 复用同一 Range/步进/编辑算法提供紧凑模式；SliderGroupWidget 使用无标题两行布局、4px 外边距和 2px 行距，无滚动条。SliderGroupItem 让名称/数值/边框/空白拖动面板，只有 Slider 改值。
- 右键复用 Display properties、Layer/View、复制和删除，新增 Slider Group Settings 勾选对话框。创建工具使用实际选中的 Literal，没有选中 Literal 时使用全部；修复选择只有面板时第二面板为空的回退遗漏。
- 模态测试卡顿根因是对话框处理定时器安排在 exec 之后，已改为先安排处理再打开；拖动改为按下时位置加 Scene 位移并保留网格吸附。自审补充全局 Lock 拖动断言，先复现后修复 ItemIsMovable 边界。
- Constants Dock、选择联动和 ConstantsTable 类文件删除，旧选择/Slider/诊断/布局测试迁移且原场景保留。XMILE 对 Chart 和 Slider Group 给出明确丢弃提示。
- 新增 TestSliderGroups 6 项全部通过；TestCanvasCharts、TestLiveSimulation、TestEditor 受影响场景及 TestIcons 均通过。608→606 条翻译全部完成，无 unfinished。
- 前台 `profile-slider-groups 10 20 100` 通过：100 次更新只产生 1000 次目标刷新，非目标为 0，编译修订不变；View 恢复和 QDS 均保持 10 面板、200 控件、80 手柄。Canvas 与 Live profile 的重建/发布计数和 checksum 不变，详见 `docs/profile/slider-groups.md`。
- 评审补充 SizeHorCursor，Slider 高度交由 Qt 按当前字体和样式决定；创建按钮移到绘图工具栏并位于 Canvas Chart 后，保持预览/点击/连续创建一致。既有工具顺序断言同步覆盖，未引入新执行路径。
- 最终 Release 与 Debug 均构建 `all-test-targets`，CTest 各 49/49 通过。用户已审核并授权提交、合并和推送，计划完成。

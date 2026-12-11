# Chart 独立缩放手柄重构计划

创建时间：2026-12-11 18:24:41 +0800

状态：已完成。八个独立子手柄、真实 mouse grabber、单选/多选、原子 undo、专项 profile 和 Release/Debug 全量回归均通过；尚未提交、合并或推送。

## 1. 证据与目标

现有 ChartItem 将本体、八向手柄、Proxy、选择状态和 hover 状态混在一个命中状态机中。初版 `shape()` 只含本体，导致手柄外半边不可命中；随后让 shape/命中函数读取 `scene()->selectedItems()`，又使 Scene 在 press 中修改选择时命中几何同步变化。pending/hover 缓存只能掩盖事件顺序，不能建立稳定不变量。

目标改为八个独立 `ChartResizeHandle` 子 Item：可见手柄自己命中、显示 Size 光标并接受 press，成为 mouse grabber；ChartItem 只负责本体、Proxy、手柄几何与缩放事务。对边/对角固定、最小尺寸、单选启用、多选禁用和一次原子 undo/redo 语义不变。

## 2. 权威与所有权

- ChartItem 拥有八个 ChartResizeHandle 和 QGraphicsProxyWidget 子项；手柄无 EntityId、Document、undo 或 QDS 身份。
- ChartResizeHandle 持有固定方向、命中矩形和光标，不拥有 Chart；对 Chart 的引用仅用于父子寿命内的直接回调。
- ChartItem 的 `boundingRect()/shape()` 只描述本体，不读取 Scene 选择，不包含子手柄。
- 手柄 z-order 高于 Proxy；隐藏手柄不参与 Scene 命中。
- DiagramScene 的 selectionChanged 统一设置手柄显隐。唯一选中 Chart 或其一个手柄时，都视为该 Chart 的手柄活动；手柄释放后恢复 Chart 本体选择。
- 手柄接受 press 后由 Qt mouse grabber 保证后续 move/release 目标；ChartItem 保存开始几何、活动方向和固定锚点，直到 release。
- 最终尺寸与中心仍由 DocumentController::resizeChart 一个 ChangeSet 提交，不新增第二份持久状态。

## 3. 必须删除的旧路径

- ChartItem 中依赖 Scene 选择的 `resizeEnabled()/resizeHandleAt()/resizeHandleRect()`。
- ChartItem 本体 paint 中的八手柄绘制、hover 手柄状态机和 press 候选手柄判断。
- `prepareResizeAt()`、`m_pendingResizeHandle` 及所有 hover/pending 兼容回退。
- Scene 为父 Item 命中修补而增加的预处理；仅保留“Chart 正在缩放时不得进入普通移动/复制”的边界。

## 4. 步骤与验收

1. 同步 `docs/design/canvas-charts.md` 和可视化工作区计划。
2. 用独立子 Item 完整替换旧实现，不保留两套可用命中路径。
3. 真实 View 测试八手柄中心、内侧、外侧光标和 mouse grabber；右下角、左边缩放验证对边固定及原子 undo。
4. 多选不显示手柄，拖动保持整组移动语义；Proxy 上方手柄可按下，View/Scene 重建和销毁安全。
5. 同场景 Canvas Chart profile，Release 后 Debug 全量回归，自审旧接口无残留。

非目标：不改其它元素的模型/投影语义，不引入第三方 resizer 依赖，不实现旋转、保持宽高比或 Alt 中心缩放，不扩展 Chart 数值功能。

## 5. 实施结果

- 新增 ChartResizeHandle 子 Item：14×14 固定命中矩形、8×8 白色空心绘制、独立 Size 光标、左键 press/move/release；手柄 z=30，高于 Proxy。
- ChartItem shape 恢复为只含本体；旧选择相关 shape、父 Item 手柄绘制、hover/pending 状态机和 prepareResizeAt 全部删除，无平行命中路径。
- DiagramScene 将唯一选中的 Chart 或其手柄映射手柄活动状态；释放恢复 Chart 本体选择。手柄回调只在父子寿命内使用，Scene 清空由 Qt 父子所有权统一销毁。
- DiagramView 在拖动期间使用当前 mouseGrabberItem 的 cursor，解决指针离开小矩形后 View 恢复 Arrow 的问题；普通移动、Ctrl 复制和八向缩放共用该规则。
- 正式测试覆盖八手柄中心及外侧点、mouse grabber、右下/左边固定锚点、多选隐藏、原子 undo、移动/复制光标。Chart 专项 12/12，Release 与 Debug CTest 各 47/47。
- 固定 10 Chart × 200 Run profile 为 80 个手柄、10 个 Proxy；resize_one 23.778 ms / 128944 次分配 / 1 次序列重建，校验和不变。未引入第三方依赖或额外 Document/Run 状态。

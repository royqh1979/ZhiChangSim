# 二次贝塞尔曲线简化重构计划

创建时间：2026-12-07 11:42 +0800

状态：实施完成，待验收（全部步骤已完成；Release 35/35，Debug 34/35 含既有无关失败）。

## 实施结果记录

- Core：`defaultConnectorRoute()` 单自动点 {0.5, −50}；`validRouteData` 校验 Bezier 至多一个控制点（旧两点手动路由文件明确报错，自动路由在 restore 重建为单点默认值，旧文件正常打开）；`restore` 先规范化路由再校验，避免旧自动两点文件被误拒。
- 几何：`bezierPoint`/`bezierPath`/`clippedBezierPath` 只保留二次路径；`splitBezier` 次数无关保持不变。
- 交互：曲线上句柄经 `curveHandlePosition`/`curveHandleToRoutePoint` 映射（Q↔C），辅助线连到曲线上句柄；`setSelectedRouteMode` 切 Bezier 时补单点；`controlGuides` 两条（端点→句柄）。
- 测试改写：routeModesAndGeometry、bezierControlGeometry（含句柄在曲线上、Q↔C 往返、两点拒绝）、bezierControlGuideRendering（句柄数 4→3、框选采样避让句柄）、controlPointMouseRepaint、automaticControlPointMouseEdit（单自动点拖动与映射校验）、endpointHandleReconnect（恢复句柄数 2→1）、connectorDragSelectionRepaint、automaticAndRelativeRoutePoints、nativeRoundTrip、restoreWithStableIds、routeAndPositionState（两点拒绝）。
- profile 同机对比：见 [贝塞尔原始路径与可见子曲线](../profile/sfd-item-architecture.md) 末节，全部场景小幅改进、无回归；退出码 0。
- 过程中的真实场景发现：曲线上句柄与 t=0.5 处线体重叠属于预期（Vensim 同），相关测试的拖拽起点改到 t=0.25；`bezierControlGuideRendering` 的框选像素采样改用带边距的 sceneBoundingRect 防护并以强制重绘稳定时序。

## 合入后的评审修正（fix/view-level-and-handle-sync）

- 状态栏层级指示器文案改为 `View Level: %1`。
- 修复拖动控制点期间同一条线的端点句柄不跟随路径的问题：新增 `repositionPeerHandles()` 在预览/提交时同步其它角色句柄；同时发现 `ControlPointHandle::assign()` 的程序化 setPos 会经 `itemChange` 发射 `moved` 信号、误触发端点预览的既有隐患，程序化重排一律用 QSignalBlocker 阻断。
- 按评审决定移除控制连线：`controlGuides()`、`setControlGuidesVisible()`、绘制代码和 `ControlGuideColor` 全部删除，曲线上句柄使虚线辅助线失去意义。
- 测试套件在创建 QApplication 前强制 `Qt::AA_DisableHighDpiScaling`，像素级断言不再依赖显示器 DPI；`tornadoLayout` 的中心线断言放宽奇数宽度的 1 像素取整（此前在高 DPI 下因裁剪区域错误而"假性通过"）。

## 1. 目标与动机

Arrow/Flow 的 Bezier 模式从三次曲线（两个控制点）简化为二次曲线（一个控制点）。动机：

- Connector 的实际表达需求是对称弧线；S 形（带拐点）曲线在因果/物料连接中没有用途，绕障碍由 Orthogonal 模式承担。
- 与 XMILE `<connector>` 的 `angle` 单弧度语义同构，为后续精确曲率互操作铺路。
- 交互简化：每条曲线一个控制句柄，自动控制点计算更直观。
- 几何代码减层：de Casteljau 裁剪、边界交点、路径缓存都少一级递归。

## 2. 语义决定（已评审）

- **句柄在曲线上**：用户拖动的是曲线经过点（t=0.5 处），Q = (P0 + 2C + P2)/4；内部 Route 仍存数学控制点 C，拖动时反解 C = 2Q − (P0+P2)/2。几何代码直接消费 C，不引入第二种内部表示。
- **相对坐标含义不变**：自动点为 {0.5, −50}（沿中点、垂直偏移 50），与现行 {1/3,−50}/{2/3,−50} 产生相近的默认弧度。
- **Flow 一并简化**：Route 保持单一表示，Flow 的 Bezier 同样降为二次；Flow 默认 Straight 不变。
- Straight/Orthogonal 模式语义不变。

## 3. 范围

- Core：`defaultConnectorRoute()` 与 restore 时的自动点重建（Document.cpp:777-781）；Route 结构本身不变（controlPoints 恰好一个点）。
- App 几何：DiagramItems 的 `bezierPoint`/`splitBezier`/`bezierBoundary` 只保留二次路径；可见路径裁剪、命中、缓存机制不变。
- App 交互：控制句柄从两个减为一个，句柄位置/拖动经 Q↔C 映射；DiagramScene 句柄管理、框选/多选隐藏规则不变。
- 持久化：document.xml 的 route 控制点记录从两个变为一个；开发阶段不留旧格式兼容层，旧文件的两个控制点记录读取时报错（不静默截断）。
- 测试：路由/裁剪/选择/撤销/持久化用例按新表示改写；新增曲线上句柄的拖动映射测试。

## 4. 非目标

- XMILE 导入导出行为不变（现状只导出方向角、不表达曲率）；angle↔弧度精确映射留作后续评估。
- 不改变默认工具、布线模式菜单和 Route 锁定语义。
- 不优化渲染性能以外的任何行为；本重构语义目标是表示简化，输出形状允许与旧默认弧度有视觉差异。

## 5. 步骤

1. 同步设计文档：sfd-editor.md 的连接线约定、sfd-item-architecture.md §4.2 的曲线描述（标注现状→目标）。
2. Core 默认路由与 restore。
3. DiagramItems 二次贝塞尔几何。
4. DiagramScene 单句柄交互与 Q↔C 映射。
5. 持久化格式与读取校验。
6. 测试改写与新增。
7. 渲染 profile：构造大量 Bezier Connector 的文档，对比重构前后全量重绘/命中耗时（Release 前台），记录热点与结论。
8. Release 后 Debug 全量回归（all-test-targets + ctest --output-on-failure）。
9. 自我审核后停止，等待用户验收。

## 6. 验收边界

- 全部既有路由相关测试按新语义改写后通过；不删除合法场景，只调整控制点数量相关断言。
- 句柄拖动：曲线经过点跟随鼠标；撤销/重做、复制粘贴、锁定路由行为与现状一致。
- 持久化往返保持弧度；旧两控制点文件明确报错。
- profile 记录重构前后对比，无意外回归。

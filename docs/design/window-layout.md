# 窗口布局与菜单组织设计

状态：已实现。独立功能，与二次贝塞尔重构、CLD 标注无依赖。后续目标只保留 Model、Layer、Model Check 三个常驻 Dock，见 [可视化工作区、Run 管理与多 View 设计](visualization-workspace.md)（待评审）；本文其余内容描述当前实现。

## 1. 动机

- Dock 面板（Model、Constants、Model validation、Run results）自带关闭按钮，但关闭后没有任何恢复入口；工具栏（File、Edit、Simulation）同样无显隐控制。
- 菜单组织：Routing 只占一个模式子组却独占顶层菜单；Tools 只有 Settings；Edit 混合撤销/剪贴板、创建工具与对齐；Model 菜单（Check Model / Units Check）在 simulation-ui.md 中已预留但未建立。

## 2. 面板与工具栏显隐

- View 菜单顶部为 **Panels** 和 **Toolbars** 子菜单（分隔线后是缩放等），分别列出全部 QDockWidget / QToolBar 的 `toggleViewAction()`（Qt 内建，勾选状态自动同步，不自行维护布尔）。
- 每个 Dock/Toolbar 有稳定 objectName 和可翻译标题；关闭即隐藏、可恢复，不提供"关闭即销毁"。
- 面板显隐是纯窗口状态，不进入 Document 和撤销栈；锁定编辑不改变面板显隐。
- 没有已保存布局时，Model Dock 默认位于右上，Layer Dock 默认位于右下，使用同一 RightDockWidgetArea 的垂直 split；已保存的用户布局继续优先恢复，不被默认值覆盖。
- 可视化工作区迁移完成后，Panels 子菜单只列 Model、Layer、Model Check。Constants 的能力迁入 画布 Slider 面板；Run results 已迁移为非模态分析对话框，不再是 Panels 项。View 由中央标签栏管理，不新增 View Dock。

## 3. 菜单目标结构（已实现）

```text
File        新建/打开/Recent files/保存/另存为/导入导出/退出
Edit        撤销重做、Lock model；分割线；Select all/Cut/Copy/Copy as PNG/Paste/Duplicate/
            Delete；分割线；Layout 子菜单（对齐×6、分布×2）、Routing 子菜单
            （直线/直角/贝塞尔模式、Reset、Lock/unlock、Reroute all）
View        Panels、Toolbars；分割线；缩放组、网格/吸附、View Level
Model       Check Model (Ctrl+T)、Units Check (Ctrl+U，禁用表示未提供)
Simulation  Run/Cancel、Graph/Table/Causes Strip/Compare Parameters、Sensitivity、
            Parameter sweep（待实施）、Interactive simulation（待实施）、Simulation settings
Tools       Settings...
```

整理原则：

- 每个 action 只在一个菜单和一个工具栏登记，菜单与工具栏共享同一 QAction（现有约定，保持不变）。
- Routing 不占顶层菜单：路由模式和相关命令是编辑操作，作为 Edit 的 Routing 子菜单；工具栏入口保留。
- 绘图元素创建工具（Variable/Stock/Flow/Arrow/Comment）只在工具栏，不进 Edit 菜单；Select 同样仅工具栏。
- 对齐与分布收进 Edit 的 Layout 子菜单，不平铺。
- Formula editor、Display properties、Hide to Level、Only Appear on Level 不进 Edit 菜单——它们都是对象级操作，入口在元素右键菜单（绘图区选中后右键），公式编辑另有双击和 Model 面板入口。
- 顶层菜单按工作流排序：File → Edit → View → Model → Simulation → Tools。
- 菜单项增删只改 MainWindow 的菜单构建一处，不引入第二份 action 清单。

## 4. 已决事项

- Routing 并入 Edit 子菜单（已定）。
- Model 菜单随本功能建立：Check Model 触发刷新校验并显示 Model validation 面板；Units Check 按 [单位分析详细设计](unit-analysis.md) 执行量纲检查并显示诊断。
- 窗口布局跨会话持久化本期不做，单列后续；现有 saveState 恢复窗口几何/布局的应用设置部分不受影响。

## 5. 自动副本与会话恢复

- 每 10 秒仅在 `m_dirty=true` 时将 Document 和当前 Workspace 写入应用数据目录的 `recovery.qds`；没有未保存修改时不创建、不改写。Run 数据和 Dock 布局不进入该副本。
- 全局 Settings 的独立 **Session** 页提供 `Enable session auto-save`，默认开启并持久化为 `session/autoSaveEnabled`。关闭立即停止 Timer，已有副本保留；开启恢复 10 秒周期。`autoSave()` 自身同时检查开关，避免排队的 timeout 在关闭后写入。Appearance 页的 Apply 不改变此设置。
- 正常 Save 删除副本；任何被接受的正常关闭都删除副本，包括无修改关闭、Save 后关闭和 Discard 关闭。Discard 不再保留异常恢复副本；Cancel 或保存失败导致窗口未关闭时保留。崩溃、异常退出仍保留副本供下次启动询问；启动时选择不恢复本身不删除文件，但随后正常关闭会按统一规则清理。
- Workspace 同时保存 zoom、中心点和滚动条值。恢复时以中心点为准，滚动条只作兼容信息：先恢复 zoom，再 `centerOn(center)`，不得用文档重置后的绝对滚动条位置覆盖中心点。没有视口记录时以全部元素中心显示。
- Dock 显隐独立保存在 QSettings 窗口状态中。非模态 Run results 对话框不进入 saveState；Run 列表变化和文档替换只更新数据，不擅自改变用户已设置的对话框显隐。初始无结果时默认隐藏，完成 Run 后按既有规则自动显示。
- 恢复测试必须覆盖中心点优先、空视口回退和非模态结果对话框在文档替换前后保持用户显隐。

## 6. 测试

- 每个 Dock 关闭后能从 Panels 子菜单恢复，勾选状态与实际可见性双向同步；Panels 不含 Run results。
- Toolbars 子菜单同理。
- 菜单结构：目标菜单顺序与归属、Routing 子菜单内容、Units Check 禁用、Check Model 显示校验面板。
- 锁定编辑切换不改变面板显隐；文档替换不影响菜单结构。
- GUI 测试遵循真实控件与显式坐标约定。

## 7. 后续菜单候选（未评审）

- File → **Recent files** 子菜单已经实现，按最近使用顺序打开文件并持久化列表。后续补充 **Clear recent files**：清空 RecentFiles 与 QSettings，立即刷新子菜单和禁用状态，不误删磁盘模型，也不影响当前打开文档。空列表时的子菜单可见性/禁用表现需在实施时一并核对。

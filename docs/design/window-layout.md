# 窗口布局与菜单组织设计

状态：已实现，待验收。独立功能，与二次贝塞尔重构、CLD 标注无依赖。

## 1. 动机

- Dock 面板（Model、Constants、Model validation、Run results）自带关闭按钮，但关闭后没有任何恢复入口；工具栏（File、Edit、Simulation）同样无显隐控制。
- 菜单组织：Routing 只占一个模式子组却独占顶层菜单；Tools 只有 Settings；Edit 混合撤销/剪贴板、创建工具与对齐；Model 菜单（Check Model / Units Check）在 simulation-ui.md 中已预留但未建立。

## 2. 面板与工具栏显隐

- View 菜单顶部为 **Panels** 和 **Toolbars** 子菜单（分隔线后是缩放等），分别列出全部 QDockWidget / QToolBar 的 `toggleViewAction()`（Qt 内建，勾选状态自动同步，不自行维护布尔）。
- 每个 Dock/Toolbar 有稳定 objectName 和可翻译标题；关闭即隐藏、可恢复，不提供"关闭即销毁"。
- 面板显隐是纯窗口状态，不进入 Document 和撤销栈；锁定编辑不改变面板显隐。

## 3. 菜单目标结构（已实现）

```text
File        新建/打开/Recent files/保存/另存为/导入导出/退出
Edit        撤销重做、Lock model；分割线；Select all/Cut/Copy/Copy as PNG/Paste/Duplicate/
            Delete；分割线；Layout 子菜单（对齐×6、分布×2）、Routing 子菜单
            （直线/直角/贝塞尔模式、Reset、Lock/unlock、Reroute all）
View        Panels、Toolbars；分割线；缩放组、网格/吸附、View Level
Model       Check Model (Ctrl+T)、Units Check (Ctrl+U，禁用表示未提供)
Simulation  Run/Cancel、Graph/Table/Causes Strip/Runs Compare、Sensitivity、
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
- Model 菜单随本功能建立：Check Model 触发刷新校验并显示 Model validation 面板；Units Check 禁用占位，待单位语义实现后启用（不提供虚假通过）。
- 窗口布局跨会话持久化本期不做，单列后续；现有 saveState 恢复窗口几何/布局的应用设置部分不受影响。

## 5. 测试

- 每个 Dock 关闭后能从 Panels 子菜单恢复，勾选状态与实际可见性双向同步；Run results 初始隐藏对应未勾选。
- Toolbars 子菜单同理。
- 菜单结构：目标菜单顺序与归属、Routing 子菜单内容、Units Check 禁用、Check Model 显示校验面板。
- 锁定编辑切换不改变面板显隐；文档替换不影响菜单结构。
- GUI 测试遵循真实控件与显式坐标约定。

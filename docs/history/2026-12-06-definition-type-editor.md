# 定义类型与统一编辑器重构计划

创建时间：2026-12-06 14:41:39 +0800

## 背景与目标

当前 Aux/Stock/Flow 使用 FormulaEditorDialog，Data 和 Lookup 分别使用独立对话框；Model 面板双击行为曾按类型不同。用户已评审决定：Aux/Data/Lookup 使用一个 ModelElementEditorDialog，Type 下拉框位于全部 Tab 之上，切换类型立即更换编辑区域。右键只打开编辑器，不提供直接修改 Document 的 Type 子菜单。只有 Macro 分类提供 New Macro，其它分类不提供右键新建。

Document 已用 ElementData/capture/restore 保存完整定义，但 apply 拒绝类型变化，restore 拒绝已有 ID。需要同 ID 原子替换，不得通过独立 remove/create 产生中间状态或级联删除。

## 目标模型与边界

- ModelElementEditorDialog 持有当前编辑会话的临时定义；Document 仍是唯一持久权威，不保存未提交临时内容。
- Type 位于通用 Name 和全部 Tab 之上。Aux、Data、Lookup 分别显示公式、Data 来源、Lookup 点表；Stock/Flow 复用对话框但禁止类型切换。
- 类型切换只切换临时编辑页。隐藏页不抬高初始最小尺寸；切换后按当前页推荐尺寸自动扩大而不自动缩小。OK 时校验目标内容；若必须丢弃原公式、Raw、文件来源或 Lookup 点表，明确询问“切换并丢弃”或取消。Cancel 不修改 Document。
- Aux 与派生 Data 保留同一公式；可表达的单位、说明、Range 等保留。无损失切换不提示，同类型为 no-op。
- Document 提供同 ID 原子替换，复用对象构造和校验，更新 named/invokable 索引；Controller 使用一个 ChangeRecord 命令完整撤销/重做。
- 保留 EntityId、引用、已有视图投影和 QDS 用户 source。Lock/运行中 Type 只读，普通编辑禁止。

## 实施步骤

1. 完成当前 UI 修正的 SeriesTable 菜单测试，确保所有模态测试都有可靠关闭路径。
2. 提取共享定义对象构造/校验，完成 Document 原子替换及 Controller 类型命令。
3. 合并三个定义编辑器，删除旧平行对话框入口；迁移 MainWindow、Model 面板、翻译和测试。
4. 覆盖无损失/有损失/取消/非法目标、同 ID、名称索引、撤销/重做、QDS、Lock 和真实 UI 创建/切换。
5. 前台运行 Release 核心编译/仿真及编辑器 profile，再执行 Release 后 Debug 全量回归和自审。

## 性能门禁补充

用户明确指出核心编译/仿真应基本不受本轮 UI/编辑器修改影响，单轮 +6.2%/+8.2% 不可接受，不能归因于泛化“波动”。以合并基线 6d430d5 建立独立 Release worktree，与当前分支交替执行相同 profile-simulation 1000；保留全部轮次和 checksum，先定位阶段。目标普通核心路径差异约 ±1%，未达标不得宣称完成。所有测量前台运行，其它 UI profile 不同时运行。

## 非目标

- 不合并 Macro Editor，不实现 Stock/Flow 与 Aux/Data/Lookup 的互转。
- 不在本阶段实现视图投影拖放；该设计与类型切换独立。
- 不增加兼容旧对话框类的适配层，不改变仿真数值语义或 QDS 格式。

## 验收

- 单一 ModelElementEditorDialog 完成 Aux/Data/Lookup 创建、编辑和类型切换，无旧编辑器平行入口。
- 切换前后 EntityId、引用和布局稳定；破坏性操作经用户确认且可完整撤销。
- 所有正式断言通过；核心编译/仿真 checksum 和调用次数不变，异常耗时按相同负载和环境复核。
- 完成后停止等待用户审核，不自动提交、合并或推送。

## 实施与当前结果

- 完成 Document 同 ID 原子替换、Controller applyDefinition 和统一 ModelElementEditorDialog；Stock/Flow 禁止转换，Macro 保持独立。
- Model 面板统一 Edit/Delete/Lock，双击定位，分类为 Stocks/Flows/Variables/Lookups/Data/Macros；只有 Macro 分类新建。
- MDL 导入吸附、2px Variable 选中虚线、SeriesTable 行号菜单和删除后当前行均已实现并有正式测试。
- 类型切换覆盖无损失、确认丢弃、取消、undo/redo、QDS、只读和自动扩大；公式区伸缩使用实际窗口放大场景。
- 菜单测试使用 10 秒最终关闭保护，避免永久模态卡住；1 秒看门狗在高负载下误关正常编辑器的场景已修正。
- Release 真实 Windows 串行 32/32 通过，SeriesTable 原生菜单用例单独通过；Debug offscreen 32/32 通过，原生菜单函数明确跳过，不改生产菜单结构。核心 A/B 详情见 docs/profile/simulation.md：多数路径约 ±1%，RK4 中位数仍 +3.37%，该项尚未通过性能门禁，不能将计划标为完成。

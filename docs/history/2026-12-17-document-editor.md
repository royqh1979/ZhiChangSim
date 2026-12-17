# DocumentEditor 统一编辑、历史与文件生命周期重构计划

创建时间：2026-12-17 21:52:16 +0800

状态：阶段 A（DocumentEditor）和阶段 B（AI 编辑 app/modeling skill）已实施；组合 Release、Debug 全量 CTest 均为 62/62，专项 Profile 已记录。阶段 C 迁移计划已建立，尚未实施。当前权威设计见 [DocumentEditor 与 GUI Controller 职责设计](../design/document-editor.md)。

## 1. 背景与问题

AI 原生 headless app 需要创建、打开、编辑和保存 QDS。当前 DocumentController 持有 Document、编辑事务、QUndoStack 和双 revision，MainWindow 另持有 dirty、当前文件和保存协调，Core Document 又可被独立修改。直接复用 GUI 会引入 Widgets，AI 直接操作 Document/IO 则会复制事务、历史和文件状态。

讨论已否定 AI 专用 editRevision、AI 直连 Document、AI 链接 GUI Controller 和 Core 反向依赖 IO。目标是在新的 QDS::Document 层建立 QObject DocumentEditor，统一 Document/Workspace 所有权、原子 ChangeSet、可选 undo/redo、dirty、双 revision 和文件生命周期；IO 仍负责格式读写。

## 2. 整体目标

- Document 只有一个运行期写入口：DocumentEditor。
- 所有 Document 持久状态变化都能由完整 ChangeSet 表达并重新应用。
- definitionRevision/planRevision 由 Editor 按每次实际事务唯一推进。
- Editor 统一 dirty、undo 保存点、nativePath/sourceToken 和 create/load/save/import/export 协调。
- Editor 提供 Qt 信号；GUI 默认启用 undo 历史，AI 构造时可禁用历史，其它语义一致。
- GUI Controller/MainWindow 不再拥有 Document、revision、dirty、历史或 native 文件平行状态。
- Core 不依赖 IO，IO 不依赖 Editor，QDS::Document 不依赖 Widgets。

## 3. 范围

### 3.1 阶段 A：DocumentEditor 结构迁移

- 建立 src/document、完整 ChangeSet/EditRequest/EditResult 和 QObject DocumentEditor。
- 迁移元素、投影、Layer/View、复制粘贴、级联、宏、断言和全部 Document 设置。
- 迁移初次编辑、undo/redo 分组、dirty 保存点、replaceDocument 和双 revision。
- 迁移空白创建、QDS load/save、MDL/XMILE import/export 协调；IO 格式实现保持独立。
- 原生 load 与外部 import 分离，不再由 DocumentFile::open 隐式承担所有格式。
- 迁移 GUI Action、信号、窗口 dirty/file 状态，删除旧权威和旁路。
- 保持 GUI 用户行为、QDS 和 Run/Plan 语义不变。

### 3.2 阶段 B：AI 编辑垂直切片

- 在独立 src/ai 可执行程序中实现 MCP stdio 和 documentId。
- 每会话使用 undoEnabled=false 的 DocumentEditor，实现打开/读取/编辑/校验/保存。
- 不暴露 undo/redo、Run 或第三 revision，不复制 dirty/sourceToken。
- 实现真实 QProcess 验收和 Profile。

### 3.3 阶段 C：建模 Skill

- 新增 zhichangsim-modeling skill，覆盖新建模型、修改既有模型和制作示例。
- 以真实 tools/list/call 和固定端到端场景校验，不复制完整 Schema。

## 4. 非目标

- 不为 AI 增加 editRevision/expectedRevision。
- 不把 QUndoStack、QPointF、QFont、Widgets 或文件 I/O 移入 Core。
- 不用大量功能开关把活动画布、自动保存、最近文件或路径授权塞进 Editor。
- 不在阶段 A 实现 AI app、Run、Monte Carlo 或 Sensitivity。
- 不顺带修改公式、仿真、布局或持久化业务语义。
- 不保留旧 Controller/MainWindow 与新 Editor 两套可用权威。

## 5. 方法与步骤

1. 评审 DocumentEditor、AI 顶层和协议草案，确认对象权威和阶段边界。
2. 用现有 Editor/Controller 测试及同场景 Profile 固定行为与性能基线。
3. 扩展完整 ChangeSet，迁移 Editor Apply/revision/历史和 dirty 保存点。
4. 垂直迁移 native 文件生命周期与 GUI，再删除旧 Document/revision/QUndoStack/m_dirty 路径。
5. 验证启用/禁用历史、Qt 信号、undo/redo、保存点、文件冲突、QDS 和 Run/Plan。
6. Release 后 Debug 全量回归、同场景 Profile、自我审核，停止等待阶段 A 审核。
7. 阶段 A 批准后才开始 AI app；后续阶段分别评审，不自动连做。

## 6. 验收边界

- 全部既有 GUI/Core/IO/仿真测试保持有效，不删除合法场景。
- 新增 DocumentEditor 测试覆盖全部 ChangeSet、revision、历史开关、dirty、文件生命周期和信号。
- GUI 集成测试证明 undo/redo、关闭提示、活动 View/Layer 和用户可观察行为不变。
- 静态搜索确认无平行 Document、revision、dirty、nativePath、历史或直接写入旁路。
- 同场景 Profile 记录编辑、通知、历史复制和分配变化；AI 禁用历史不得改变事务成本语义。
- Release、Debug 全量 CTest 通过后等待用户审核，不自动提交、合并或推送。

## 7. 设计修正记录

- 初始 AI 协议曾提出会话 editRevision；经评审认定为过度设计，删除。语义双 revision 归 DocumentEditor，AI 不建第三套计数。
- 曾使用 DocumentSession 名称；统一更名为 DocumentEditor。
- 初稿曾把 Editor 放在 Core 并把 dirty/load/save 留给前端；经生命周期评审，调整为独立 QDS::Document 层。Editor 协调 IO 并统一 dirty/nativePath/sourceToken，Core/IO 职责不倒置。
- 初稿曾保留 GUI QUndoStack；为统一 dirty 保存点与 undo/redo，历史归入 Editor。构造选项允许 AI 禁用历史，Qt 信号始终保留。
- 实施核对历史通知后，将当前编辑 View/Layer 上下文也归 Editor；它不是 Scene 选择状态，GUI/AI 共用可避免通知与操作各持一份上下文。

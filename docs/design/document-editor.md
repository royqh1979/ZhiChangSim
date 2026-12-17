# DocumentEditor 与 GUI Controller 职责设计

状态：阶段 A 已实施：QDS::Document、完整 ChangeSet、可配置历史、dirty/保存点、双 revision、Qt 信号和 native 文件生命周期均已迁移；Release、Debug 全量 CTest 均为 61/61。AI app 与协议属于后续阶段。本文是 [AI Headless App](ai-headless-app.md) 的前置架构；迁移计划见 [DocumentEditor 重构计划](../history/2026-12-17-document-editor.md)。目标是建立 GUI 与 AI 共用的唯一 Document 编辑和生命周期权威。

## 1. 当前问题

当前 DocumentController 同时拥有 Document、编辑命令、QUndoStack、活动 View/Layer、ChangeNotification 和 definitionRevision/planRevision；MainWindow 另持有 m_dirty、当前文件名和保存协调。Core Document 可被独立修改，IO 则由各前端直接调用。

如果 AI 直接调用 Document，会绕过事务和 revision；如果 AI 链接 GUI Controller，则引入 Widgets 和活动画布。若 dirty、保存点和 undo 历史继续分属不同对象，也会产生相互不同步的权威。AI 专用 editRevision 或平行 AI Controller 均不采用。

## 2. 目标分层

```text
QDS::Core
  Document、ChangeSet、EditEffects、Validation
        ↑
QDS::IO
  DocumentFile、MdlFile、XmileFile、Workspace 等格式对象
        ↑
QDS::Document
  DocumentEditor（QObject，QtCore only）
  Document/Workspace 所有权、唯一写入口、原子事务
  可选 undo/redo 历史、dirty、双 revision
  空白创建、load/save/import/export 生命周期协调
        ↑
 ┌──────────────┴──────────────┐
GUI DocumentController      AI Document Service
画布选择/锁定、QAction       MCP documentId、路径授权
QPointF/QFont 适配            JSON 与强类型请求转换
文件对话框、最近文件          不复制 dirty/文件状态
```

依赖方向保持单向：Core 不依赖 IO，IO 不依赖 DocumentEditor，QDS::Document 不依赖 Widgets。

## 3. Core 与 IO 的职责

### 3.1 Core::Document

Document 负责模型数据与局部不变量：元素、公式、名称、维度、Lookup、Data、宏、断言、设置、View/Layer/Projection，以及 capture/apply/restore。

Document setter 不负责跨记录事务、revision、dirty 或文件状态。导入器、测试和生成器可在 Editor 外构造 Document；一旦由 Editor 持有，外部只获得 const Document 引用。

Core ChangeSet/EditEffects 是 Editor 的语义基础。ChangeSet 必须扩展为完整 Document 事务表示，覆盖元素、投影、Layer/View、宏、断言和全部 Document 设置，不能继续让部分编辑走捕获 Controller 的 lambda 命令。

### 3.2 IO 对象

IO 对象只负责格式编解码和实际读写：

- DocumentFile：原生 QDS ZIP/XML 打开与原子保存。
- MdlFile/XmileFile：各自格式的导入或导出。
- Workspace：QDS 工作区数据表示。
- ExternalData：分析数据加载，不属于文档 native load/import。

IO 不决定当前文档是否替换、dirty 是否清除、历史是否重置或 nativePath 是否变化。

## 4. DocumentEditor

`qds::DocumentEditor` 位于新 `src/document/`、`QDS::Document` 目标，继承 QObject，只依赖 QtCore、Core 和 IO。它拥有当前 Document 与 IO Workspace，是二者对外保存时的唯一组合权威。

### 4.1 编辑与 revision

- 持有当前编辑 View/Layer 上下文并提供强类型编辑操作，不接受 JSON 或 std::function 命令。该上下文同时服务 GUI 与 AI，不是 Scene 选择集合；历史通知需要同一上下文，避免 GUI/AI 各保存一份。
- 每次操作形成完整 ChangeSet，原子执行直接和间接变化。
- 初次编辑、undo、redo 共用同一 Apply 路径。
- 每次实际事务统一计算 EditEffects，并分别最多推进一次 definitionRevision/planRevision。
- no-op、读取、校验和保存不推进；replace/load/import 使旧 Plan/Run 失效。
- 参数数值、Lookup Current choice、Range 和布局继续遵守现有分类，没有 AI 专用 revision。

EditResult 使用值对象携带实际变化、ID 和诊断，不持有 Document 内指针。

### 4.2 可配置 undo/redo

构造选项：

```cpp
struct DocumentEditorOptions {
    bool undoEnabled = true;
};
```

配置在构造时固定，运行中不切换：

- GUI 默认 undoEnabled=true，Editor 保存 ChangeSet 历史、分组、命令标签和保存点。
- AI 可设置 undoEnabled=false；编辑事务完全相同，但成功后释放历史 ChangeSet，canUndo/canRedo 永远 false，undo()/redo() 返回不可用。
- 关闭历史不关闭 Qt 信号、dirty、双 revision、原子回滚或任何模型能力。
- 首版只为此明确差异增加选项。活动画布、自动保存、最近文件、路径授权等不是 Editor 的可选功能，而应留在各自前端。

### 4.3 Dirty 与保存点

dirty 由 Editor 唯一维护：

- 新建空白文档和成功 load QDS 后 clean。
- 实际编辑后 dirty；no-op、读取、校验不改变。
- 只有原生 QDS save/saveAs 成功才把当前历史位置记为保存点并 clean；失败保持原状态。
- 启用历史时，undo/redo 回到保存点会恢复 clean，离开保存点会变 dirty。
- 禁用历史时没有 undo 返回保存点，dirty 从实际编辑起保持到成功原生保存或重新 load/create。
- Import MDL/XMILE 后是未保存的原生文档，nativePath 为空且 dirty=true。
- Export 不改变 dirty、保存点或 nativePath。
- 纯 viewport 等现有非修改状态不制造 dirty；不能借统一职责改变既有关闭提示行为。

GUI 不再另设 m_dirty 或 QUndoStack clean 权威，AI 也不复制 dirty。

### 4.4 空白创建、load/save/import/export

DocumentEditor 协调生命周期，IO 完成格式工作：

| Editor 操作 | 协调职责 | 实际格式工作 |
| --- | --- | --- |
| createBlank | 新 Document/Workspace、清历史、重置文件状态、初始 clean | 无 |
| load | 调用 QDS Reader，成功后替换 Document/Workspace、设置 nativePath/sourceToken、清历史、clean | DocumentFile |
| save/saveAs | 调用原生 Writer；仅成功后更新 nativePath/sourceToken 和保存点 | DocumentFile |
| importDocument | 调用指定格式 Reader；成功后替换模型、清历史、清 nativePath、dirty | MdlFile/XmileFile |
| exportDocument | 以 const Document 和显式 View 等参数调用 Writer，不改变编辑状态 | XmileFile 等 |

原生 load 与外部 import 必须在 Editor API 上分开，不能继续依赖 DocumentFile::open 隐式识别所有格式。Export PNG 等画布渲染仍归 GUI。

路径授权、文件对话框和覆盖提示由前端决定；Editor 负责 sourceToken 和实际生命周期状态。AI 的 workspace-root 限制不能塞进通用 Editor。

### 4.5 Qt 信号

Editor 至少提供：

```cpp
void documentChanged(const ChangeNotification &notification);
void workspaceChanged();
void dirtyChanged(bool dirty);
void filePathChanged(const QString &nativePath);
void canUndoChanged(bool available);
void canRedoChanged(bool available);
void undoTextChanged(const QString &text);
void redoTextChanged(const QString &text);
```

- load/import/createBlank 通过 documentChanged(documentReset) 和相关状态信号发布。
- save 只发布实际变化的 dirty/file 状态，不伪造 documentChanged 或 revision。
- 同步操作以 EditResult/FileResult 返回错误，不另用 error 信号替代返回值。
- 信号在状态完整提交后发射；失败回滚不发布虚假的中间状态。
- 禁用 undo 时历史查询始终不可用，不为了 AI 禁止其它信号。

## 5. GUI DocumentController 与 MainWindow

DocumentController：

- 持有 DocumentEditor，委托 document、Workspace、dirty、revision 和历史查询。
- 维护画布锁定、占位和选择；活动 View/Layer 直接委托 Editor，不保存第二份编辑上下文。
- 将 QPointF/QFont 转为 Core Vec2/FontStyle，将 Editor 信号适配给现有 Scene/Dialog。
- 用普通 QAction 连接 Editor undo/redo，不再拥有 QUndoStack。
- UI 撤销分组和标签仍由 GUI 发起，但历史存储与保存点归 Editor。

MainWindow：

- 负责文件对话框、最近文件、未保存提示、窗口标题和导出 PNG。
- 调用 Editor 的生命周期操作，不再直接 DocumentFile::open/save、setClean 或维护 m_dirty/nativePath 平行状态。
- 根据 Editor 的 dirty/filePath/documentChanged 信号更新界面和 SimulationController。

原有 Controller 的 m_document、m_definitionRevision、m_planRevision、QUndoStack 及直接写入旁路必须删除。

## 6. AI Document Service

AI 服务为每个 documentId 创建一个 undoEnabled=false 的 DocumentEditor：

- 只负责 MCP 句柄、workspace-root 路径授权、JSON 转换和客户端生命周期。
- 直接读取 Editor 的 document、Workspace、dirty、nativePath、sourceToken 和双 revision。
- 调用 createBlank/load/edit/validate/save/import/export，不自行实现格式或状态变化。
- 首版不暴露 undo/redo 工具；Editor 的 Qt 信号仍可用于统一状态发布和测试。
- 不增加 AI editRevision/expectedRevision，不复制 dirty/sourceToken。

## 7. 生命周期与线程

- DocumentEditor 的 QObject parent 拥有其寿命；Document/Workspace 与 Editor 同寿命。
- EditResult、ChangeSet 和历史记录是值对象，不持有 Document 指针。
- Editor 具有普通 QObject 线程亲和性，GUI 和首版 AI 都在所属主线程使用；Worker 不直接修改 Editor。
- create/load/import/replace 和关闭会话使旧外部指针/快照失效，历史 Run 保持值语义。
- GUI Controller 和 AI documentId 不得比其 Editor 长寿。

## 8. 迁移边界

1. 先建立 QDS::Document、DocumentEditor 和完整 ChangeSet，迁移全部编辑、历史、dirty、revision 和 native 文件生命周期；此阶段不实现 AI app。
2. GUI 用户行为、QDS、Run/Plan 缓存和现有公开 Core Document 构造能力保持不变，删除 Controller/MainWindow 旧权威。
3. 迁移审核完成后，AI app 基于 DocumentEditor 实现首版协议。
4. 协议和 skill 是 Editor 的前端适配，不反向决定 Core/IO。

发现无法统一表达的状态时先补设计并复审，不保留 GUI 直写 Document 或 AI 特例。

## 9. 验收场景

- 现有 GUI 全部编辑、撤销分组、复制粘贴、Add to View、Layer/View、宏/断言/设置通过。
- 启用/禁用历史两种构造下，同一 EditRequest 得到相同 QDS、EditResult 和双 revision；仅历史可用性和存储不同。
- dirty 保存点覆盖编辑、undo/redo 回保存点、分支、no-op、save 失败、saveAs、load、createBlank、import/export。
- Qt 信号顺序、次数和最终状态正确，失败无中间泄露，对象销毁顺序安全。
- QDS/MDL/XMILE 各 IO 仍由对应测试验证；Editor 验证协调而不复制解析测试。
- QDS 重开、历史 Run、Plan 缓存、Live/Interactive 和既有 Profile 不回归。
- 搜索确认无 Controller/MainWindow/AI 平行 Document、revision、dirty、nativePath 或历史权威。

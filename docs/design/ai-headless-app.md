# AI 原生 Headless App 设计

状态：编辑闭环、普通 Run/What-if、Monte Carlo、Sensitivity 和模型解释均已实施；真实 Service/QProcess MCP 测试与各阶段 Profile 完成，最终 Release、Debug 全量 CTest 均为 62/62。范围已按讨论调整为新建/打开、结构化编辑、校验和保存 QDS，让 AI 能直接创建和维护正式示例；仿真、Monte Carlo、Sensitivity 和结果读取按 [AI 仿真与后续分析实施计划](ai-simulation.md) 分阶段实施。唯一写入口与双 revision 遵循 [DocumentEditor 顶层职责设计](document-editor.md)，其实施先于 AI app。本文与 [AI 编辑协议](ai-editing-protocol.md) 共同定稿后才编写 app、skill、测试和 Profile。

## 1. 产品定位

`zhichangsim-ai` 是独立的本地无界面可执行程序，以 AI 为主要调用者。它不内嵌大模型、不解释自然语言、不创建传统窗口，也不提供主程序的 `--headless` 分支。外部 AI 负责理解用户意图和规划工作，app 负责确定的模型事实、编辑语义、诊断和持久化。

首个用户闭环：

```text
AI 新建或打开 QDS
  → 读取模型、元素和工作区事实
  → 以完整对象进行结构化编辑
  → 静态检查或编译校验
  → 显式保存/另存为
  → 现有 GUI、Core/IO 和示例测试可以直接使用文件
```

首版即可用于编写业务示例：模型元素、数组维度、公式、Model Parameters、Lookup 备选表、Data、宏、断言、仿真/Monte Carlo 设置、默认 View 中的投影、Chart 和 Parameter Panel 均使用正式 Core 表示。AI 可用宿主自身的文件工具编写 README 和 CSV 伴生文件，app 不提供通用文本文件写入能力。

## 2. 三个配套交付物

1. **协议说明**：`docs/design/ai-editing-protocol.md` 定义工具、JSON 对象、脏状态、错误、保存冲突和安全边界。领域协议与 MCP 生命周期分离。
2. **headless app**：`src/ai/` 生成 `zhichangsim-ai`（Windows 为 `zhichangsim-ai.exe`），使用 `QCoreApplication`，依赖 QtCore 和 QDS::Document，不依赖 Widgets、Charts 或 MainWindow；Core/IO 由 DocumentEditor 层统一组合。
3. **AI skill**：仓库根目录的 `skills/zhichangsim-modeling/SKILL.md` 是随产品分发的通用 Agent Skill，供使用者安装到任意支持该格式的 AI/MCP 宿主，不属于本项目的 Kimi Code 私有配置。它指导 AI 完成新建模型、修改既有模型和制作示例的工作流，不复制完整 JSON Schema，以 `tools/list` 返回的 Schema 为调用权威。

协议、app 与 skill 必须表达同一语义。协议变更先改文档，再同步工具描述、skill 和端到端测试，不允许只在 prompt 中补救 app 的歧义。

## 3. 架构与职责

```text
AI Host / Client
    │ MCP over stdio
    ▼
MCP Transport Adapter
    │ 版本、JSON-RPC、工具 Schema、结构化错误
    ▼
AI Document Service
    │ 句柄、路径授权、JSON 转换；不复制文件/dirty 状态
    ▼
DocumentEditor（undoEnabled=false）
    │ 唯一写入口、原子 ChangeSet、Qt 信号、dirty/sourceToken、双 revision
    ▼
Core Document / Validation        IO DocumentFile / ExternalData
```

### 3.1 不复用 GUI Controller 的理由

迁移后的 `DocumentController` 仍负责活动 View/Layer、画布政策和 GUI 类型转换。AI app 首版不提供 undo/redo 工具，不需要活动画布，也不应链接 Widgets；直接复用整个 Controller 会把无界面协议耦合到 GUI 生命周期。AI 改为构造禁用历史的 DocumentEditor，但保留其 Qt 信号和全部模型/文件生命周期语义。

AI app 通过 DocumentEditor 使用 Document、Snapshot 和 ChangeSet；Editor 统一组合 Validation 与 IO 文件生命周期。改名、公式/Chart 引用同步、原子事务和双 revision 均由 Editor 执行，AI 层不得另写公式替换、文件状态或 revision 算法。GUI 与 AI 对同一强类型 EditRequest 必须得到相同结果。

### 3.2 编辑事务不等于 undo/redo

每次 `edit_document` 只接受一个完整变更，调用必须满足：

- 全部输入、目标、引用和路径预检通过后才提交；
- DocumentEditor 保证失败时不留下半个元素或半次改名；
- 成功且内容实际变化后由 DocumentEditor 统一更新 dirty；AI 构造时禁用历史，不保留 undo/redo 记录；
- 成功响应后释放历史 ChangeSet，失败事务不改变 Document 或双 revision；
- 事务必须覆盖 Core 改名引起的公式、Lookup 配置和 Chart 引用变化，不能只处理目标元素。

不提供跨工具调用事务、undo、redo 或编辑日志回放。AI 需要修改策略时读取最新状态并发出新的完整对象。

## 4. 文档会话与持久化

- 服务允许一个 stdio 客户端同时持有多个显式 `documentId`。句柄是进程内不透明 UUID，不是 EntityId、文件路径或长期能力。
- 每个会话拥有一个 undoEnabled=false 的 DocumentEditor；Editor 拥有 Document 和 IO Workspace，Document 只能经 Editor 修改。Core/IO 返回的指针只在当前调用栈使用，不进入协议句柄或长期容器。
- `dirty` 只表示当前内存内容是否有未保存修改，由 Editor 统一维护。实际编辑成功后置 true，no-op、读取和校验不改变它，成功原生保存后置 false；AI 不复制该状态。
- 首版只有一个 stdio 客户端串行调用自己的会话，不引入 AI 专用 editRevision、expectedRevision 或第三个模型版本号。磁盘并发修改由 sourceToken 处理，内存状态由调用顺序和完整对象读写确定。
- 现有 `definitionRevision`/`planRevision` 只承担 Run 过时和 Plan 重编语义，不用于 dirty、分页或 AI 并发。AI 的 DocumentEditor 从编辑阶段起就按同一规则推进它们，但首版协议不把计数暴露为并发令牌；后续 Run 直接复用，布局变化不能错误地使 Run 过期。
- DocumentEditor 在打开和保存时维护不透明 `sourceToken`。保存前磁盘文件与 token 不一致时默认报 `file_changed`，只有显式 `overwrite=true` 才覆盖外部变化。
- 保存通过现有 `DocumentFile::save` 原子写 QDS；内存 Document 在序列化或写盘失败时保持不变。
- 不自动保存、不写 `.qdsrun`、不改变 GUI RunCatalog。进程退出或客户端断开不会替 AI 保存脏文档。
- 关闭脏文档默认拒绝，调用者必须显式选择放弃未保存修改或先保存。

## 5. 首版编辑范围

### 5.1 已包含

- 新建空 Document、打开现有 QDS、读取摘要/元素/投影/设置、关闭会话。
- 使用完整 ElementSnapshot 新建或替换 Stock、Variable、Flow、Lookup、Data、Cloud、Connector、Comment、Loop Identifier、Chart、Parameter Panel。
- 公式、Stock 初值、数组维度和逐元素公式、单位、注释、Boundary Check、Model Parameter/range、Lookup alternatives/choice、Data raw/derived/external 定义。
- 添加、更新和移除已有 View 中的投影；首版可编辑所有既有 View，但不在首版创建/删除 View 或 Layer。
- SimulationSettings、MonteCarloSettings、NOISE SEED、Workspace。
- 新建 Dimension；宏和 Conditional Assertion 的新建/更新/删除。
- `validateDocument` 静态检查及显式编译校验；编译校验可加载授权工作区内的外部 Data，但不执行 Run。

### 5.2 明确非目标

- AI undo/redo 工具、跨调用事务、GUI 活动选择、交互式画布操作；Editor 构造时禁用历史，但信号和其它语义保持启用。
- 普通 Run、Live/Interactive、Monte Carlo/Sensitivity 执行和结果查询。
- 新建/复制/删除 View 或 Layer、自动布局算法、图片渲染。
- XMILE/MDL 导入导出、通用文件写入、任意代码/命令执行、网络服务、LLM API、凭据管理。
- 多客户端协同、跨进程文档恢复、长期句柄持久化。

现有文件中的未支持编辑对象仍在打开/保存时原样保留；不能因为协议首版没有对应写操作而丢弃。

## 6. MCP 与进程边界

- 使用 MCP stdio，stdout 只写协议规定的换行分隔 UTF-8 JSON-RPC 消息；日志、Qt 警告和诊断写 stderr。
- 传输适配层支持现代 `2026-07-28` 与 legacy `2025-11-25` 两个明确版本。现代路径使用 `server/discover` 和逐请求 `_meta`；legacy 路径使用 `initialize`/`notifications/initialized`。二者共享同一工具注册表和领域 Schema，不实现其它历史版本。
- 工具列表顺序稳定。`list_help_topics` 与 `get_help` 通过内嵌 `docs/ai-help` 的只读 AiHelpLibrary 提供版本化双语言目录、搜索和 Markdown 块分页，不需要 documentId，也不访问工作区文件或修改会话；当前其它 inputSchema/outputSchema 仍为通用占位，完整逐工具契约按 [AI 领域 Help、工具 Schema 与可发现性设计](ai-domain-help.md) 阶段 B 实施。业务结果使用 `structuredContent`，同时提供序列化 JSON TextContent 兼容旧客户端。
- JSON-RPC 结构错误与可恢复的领域错误分离，详细规则见协议文档。
- 首版编辑和校验在 QCoreApplication 主事件循环中同步完成，不引入 Worker。请求帧、元素数量、分页大小和编译时间必须有限制；后续长时间仿真不能沿用阻塞读取循环，需要单独设计取消和异步生命周期。
- stdin EOF、客户端退出和未初始化进程终止均释放全部会话；不弹出提示，不写文件。

## 7. 工作区与安全

启动时必须显式传入一个已存在的 `--workspace-root`。所有打开和保存路径相对于其规范化根目录解析：

- 已存在路径使用 canonicalPath；新文件校验规范化父目录和最终文件名。
- 拒绝 `..`、符号链接或其它规范化后越出根目录的路径，拒绝目录冒充 QDS。
- 外部 Data 同样不能通过 QDS 来源路径读取根目录外文件。
- 首版不监听网络、不执行公式文本之外的代码、不提供 shell/SQL/ODBC 工具。
- 保存已有文件默认依据 sourceToken 检测冲突；覆盖和放弃脏文档都必须是显式参数。
- 单请求和单页输出限制防止上下文及内存失控；大模型通过分页读取，不把完整 JSON 反复写入 skill prompt。

## 8. Skill 工作流

`zhichangsim-modeling` 在以下任务触发：创建或修改 QDS、用知常仿真表达业务模型、制作正式示例、修复模型结构或公式。核心规则：

1. 先 open/create、describe 和 list/get，使用实际 `elementId`/`nameKey`，不猜内部 ID。
2. 新建元素提供完整定义和必要投影；修改前先 get，put 是全量替换，不能省略字段来猜测默认值。
3. 修改前先读取最新完整对象；分页后继续编辑会使旧 cursor 失效，此时重新 list/get，不盲目沿用旧摘要。
4. 先建立维度、元素和连接，再设置分析配置；不得为绕过校验而删除合法失败场景。
5. 保存草稿可以保留错误，但交付正式示例前必须完成 compile 校验，并用现有测试或后续 Run 工具验证预期结果。
6. 不默认覆盖磁盘外部变化，不自动保存，不声称已保存直到 save 成功返回。
7. 示例必须同时具有业务背景、QDS 和 README 操作说明；伴生文本/CSV 由宿主文件工具写入同一授权工作区。

## 9. 验证与 Profile

### 9.1 自动化验证

新增独立 `test-ai`，按 Qt Test 分项接入 CTest，不链接 Widgets：

- 领域 JSON 与 Core 快照双向转换：全部首版元素、数组、Unicode、NA、Lookup alternatives、Data、Chart/Panel 和设置。
- 原子编辑：目标预检失败、创建后投影失败、替换失败、改名间接引用回滚；成功后无隐式 undo 记录。
- DocumentEditor 双 revision/no-op、Editor dirty/sourceToken、分页 cursor 失效、外部文件冲突、显式覆盖和原子保存。
- 路径逃逸、符号链接、未知/过期句柄、脏关闭、EOF 和不同销毁顺序。
- 静态与编译诊断、外部 Data 授权、无 Run/文件写入副作用。
- 真实 QProcess MCP 客户端分别走现代和 legacy 生命周期，覆盖 tools/list/call、结构化错误、stdout 纯净和完整新建→编辑→校验→保存→重开。
- 用协议生成含 Stock/Flow/Lookup/Chart/Panel 的正式小模型，再由现有 IO/Core 打开、编译和执行，证明不是仅能序列化的假模型。
- 在 QTemporaryDir 中修改既有示例副本，验证原文件不变、保存副本保留未编辑的 View/Layer/Run 配置。

Skill 不依赖在线大模型做单元测试；通过静态审查和上述固定 MCP 场景验证其步骤与真实工具一致。

### 9.2 Profile

新增 `profile-ai-editing`，Release 前台运行并记录：

- open/describe/edit/validate/save 分阶段耗时、实际文件读写次数、QDS 序列化次数、事务快照数和分配；
- 小模型与较大示例、成功与失败回滚、带外部 Data 和不带外部 Data 场景；
- MCP 帧数、请求/响应字节数和分页次数，区分传输成本与 Core 编辑成本；
- 保存前不得出现重复写盘，读取/校验不得保存 Document，no-op 不得产生完整事务分配或 revision 增长。

只有热点证据证明重复序列化、快照或遍历成为问题后才评审优化，不在首版预设极限耗时门槛。完成后执行 Release 后 Debug 全量回归并停止等待审核。

## 10. 参考

- [MCP 2026-07-28 Lifecycle](https://modelcontextprotocol.io/specification/2026-07-28/basic/lifecycle)
- [MCP 2026-07-28 Transports](https://modelcontextprotocol.io/specification/2026-07-28/basic/transports)
- [MCP 2026-07-28 Tools](https://modelcontextprotocol.io/specification/2026-07-28/server/tools)
- [MCP 2025-11-25 Lifecycle](https://modelcontextprotocol.io/specification/2025-11-25/basic/lifecycle)

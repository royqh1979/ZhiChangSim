# 知常仿真 AI 编辑协议 v1

状态：首版已随 `zhichangsim-ai` 实施，Service 与真实 MCP stdio 双配置验收通过。所有写操作经由 [DocumentEditor](document-editor.md)；本文规定稳定领域协议，MCP 传输与生命周期由适配层处理。

## 1. 基本原则

- 工具名使用 `zhichangsim.` 前缀，ASCII 小写 snake_case。
- 所有领域结果包含 `protocolVersion: "qds.ai-editing/v1"`。
- `documentId`、元素/View/Layer ID 和 sourceToken 均为不透明字符串；AI 不解析、不递增、不猜测。
- `nameKey` 是 Core 稳定名称键，`displayName` 用于显示和公式表达。新元素由 Core 生成 nameKey；改名使用 Core 统一引用更新。
- 所有数值必须是有限 JSON number。Data 的 NA 使用 `null`，禁止写入 NaN、Infinity 或 Vensim NA 哨兵数值。
- put 操作是**完整对象替换**，不是 merge patch。省略必填字段就是无效请求，不能由 AI 层猜测“保留旧值”。
- 每次 edit 只包含一个 change，由 DocumentEditor 原子执行。没有 undo/redo、跨调用事务或 AI 专用 editRevision。
- 单 stdio 客户端串行调用自己的会话；dirty 表示未保存修改，sourceToken 检测磁盘外部变化。definitionRevision/planRevision 是 Core 执行语义，不用作协议并发令牌。

## 2. 通用对象

### 2.1 DocumentSummary

```json
{
  "protocolVersion": "qds.ai-editing/v1",
  "documentId": "doc_01J...",
  "path": "models/teacup.qds",
  "dirty": true,
  "sourceToken": "src_...",
  "elementCount": 12,
  "activeViewId": "1"
}
```

- 新文档 `path` 和 `sourceToken` 为 `null`。
- `sourceToken` 表示最近打开或成功保存的磁盘内容，不是内容语义 hash 的公开承诺。
- 不包含 AI revision、expectedRevision 或 savedRevision。

### 2.2 Issue

```json
{
  "severity": "error",
  "code": "unknown-symbol",
  "message": "Unknown symbol 'sales'",
  "elementId": "8",
  "elementNameKey": "demand",
  "symbolName": "sales",
  "span": { "start": 4, "length": 5 }
}
```

`severity` 为 `note|warning|error`。span 使用 QString 字符位置；无位置时为 `null`，不映射 UTF-8 字节。

### 2.3 ElementSnapshot

JSON 与 Core `ElementSnapshot` 一一对应，按 kind 使用字段：

| 字段 | 适用范围与规则 |
| --- | --- |
| `kind` | `stock|variable|flow|lookup|data|cloud|connector|comment|loop|chart|parameter_panel` |
| `displayName` | ModelElement 名称；Cloud/Comment/Chart 等按 Core 规则可空 |
| `equation` / `initialEquation` | 普通公式/Stock 初值；Data 可为 raw、derived 或 external 定义 |
| `dimensions` / `elementEquations` | 维度 nameKey 与逐元素公式；下标采用逻辑行主序 |
| `unit` / `comment` | 单位与说明字符串 |
| `lookup` / `lookupAlternatives` | 内联 Lookup 或独立 Lookup 的完整命名备选表、choiceKey/defaultChoiceKey |
| `modelParameter` / `parameterRange` | 参数角色和 min/max/step；由 Core 校验 Literal 约束 |
| `boundaryCheck` | 完整 Boundary Check；Literal 的 Core 默认/清理规则不变 |
| `dataInterpolation` / `rawSeries` | Raw/Hold/插值方式与原始序列；NA 样本为 null |
| `flowEndpoints` / `from` / `to` | Flow 与 Connector 的端点 elementId |
| `polarity` / `delayMark` | Connector 标注 |
| `content` | Comment 文本 |
| `loopKind` / `loopDirection` / `loopName` | 环类型、方向和用户名；序号由 Core 连续重排 |
| `chartData` / `parameterPanelData` | 完整 Chart 或 SliderGroupDefinition::Data 语义 |

输出还包含 `elementId` 和实际 `nameKey`。输入创建时不提供 elementId/nameKey，替换已有元素时必须使用路径参数中的 elementId，对象内重复 ID 不允许。

### 2.4 Projection、View 与 Workspace

- Projection 对应 `ElementViewSnapshot`：`viewId`、位置、Layer、FontStyle、Route、锁定和投影状态。
- View/Layer 摘要包含稳定字符串 ID、名称、顺序、默认 Layer 和 visible/selectable/locked。
- Workspace 对应 IO `Workspace`：activeViewId、viewport 和 Run 目录设置。首版只整体读写，不推导像素布局。
- 打开后未被协议编辑的 View/Layer/Workspace 原样保留。

## 3. 工具列表

`zhichangsim.list_help_topics` 与 `zhichangsim.get_help` 使用独立 `qds.ai-help/v1`，不属于文档会话。前者接受 en/zh-CN、可选 query 和 1–50 的 limit；后者按 topicId/language/cursor 返回不超过 12000 个 QString 字符的 Markdown 块页。错误使用 `unknown_help_topic`、`stale_cursor` 或 `invalid_arguments`，完整协议见 [AI 领域 Help、工具 Schema 与可发现性设计](ai-domain-help.md)。

### 3.1 `zhichangsim.create_document`

输入为空对象。创建带默认 View/Layer 和默认设置的内存 DocumentEditor，构造时设置 undoEnabled=false；Qt 信号、dirty、双 revision 和文件生命周期保持启用。

```json
{}
```

返回 DocumentSummary。新文档尚未修改时 dirty=false；第一次实际编辑后 dirty=true。

### 3.2 `zhichangsim.open_document`

```json
{ "path": "examples/lookup-demand.qds" }
```

只接受授权工作区内的 `.qds`。成功后返回 DocumentSummary；格式、ZIP/XML 和路径错误不产生半初始化句柄。相同路径可被不同会话打开，保存冲突由 sourceToken 防护。

### 3.3 `zhichangsim.describe_document`

```json
{ "documentId": "doc_01J..." }
```

返回 DocumentSummary，以及：

- SimulationSettings、InteractiveSimulationSettings、MonteCarloSettings、noiseSeed；
- Dimensions、Macro/Assertion 摘要；
- View/Layer 摘要和 Workspace；
- 是否有 path、外部 Data 来源摘要，不返回完整元素数组。

只读，不改变 dirty、双 revision 或磁盘。

### 3.4 `zhichangsim.list_elements`

```json
{
  "documentId": "doc_01J...",
  "kind": "variable",
  "cursor": null,
  "pageSize": 100
}
```

`kind` 可空；pageSize 默认 100，范围 1–200。返回稳定 Core 遍历顺序的摘要：

```json
{
  "protocolVersion": "qds.ai-editing/v1",
  "items": [
    {
      "elementId": "2",
      "kind": "stock",
      "displayName": "Inventory",
      "nameKey": "inventory",
      "unit": "Widget"
    }
  ],
  "nextCursor": null
}
```

cursor 绑定 documentId、kind、筛选和原始位置。任何实际编辑都会使该文档旧 cursor 失效并返回 `stale_cursor`；这是分页游标失效，不需要公开 revision。AI 应重新列出。

### 3.5 `zhichangsim.get_element`

```json
{ "documentId": "doc_01J...", "elementId": "2" }
```

返回完整 ElementSnapshot 和全部 projections。用于 put 前读取，不以先前 list 摘要拼装完整定义。

### 3.6 `zhichangsim.edit_document`

通用输入：

```json
{
  "documentId": "doc_01J...",
  "change": {
    "type": "put_element",
    "element": { "kind": "variable", "displayName": "Demand", "equation": "100" },
    "projections": [
      { "viewId": "1", "x": 80, "y": 60 }
    ]
  }
}
```

成功响应：

```json
{
  "protocolVersion": "qds.ai-editing/v1",
  "documentId": "doc_01J...",
  "changed": true,
  "dirty": true,
  "result": {
    "elementId": "13",
    "nameKey": "demand"
  }
}
```

no-op 返回 changed=false，dirty 保持原值。任何失败均不改变 Document、dirty 或 Core 双 revision。

支持的 change：

| type | 关键输入 | 语义 |
| --- | --- | --- |
| `put_element` | 完整 element；新建时可有初始 projections | 新建或全量替换定义。已有元素不得通过本操作隐式重排全部投影；kind 转换遵循 Core replaceDefinition 约束 |
| `remove_element` | elementId、allowCascade | 删除定义及 Core cascade；默认不允许级联超出目标，响应列出实际删除 ID |
| `put_projection` | 完整 projection | 新建/替换一个 View 投影，不复制定义 |
| `remove_projection` | viewId、elementId、allowCascade | 删除投影；若 Core 会进一步删除定义，必须显式允许级联并返回实际结果 |
| `set_simulation_settings` | 完整 settings | 校验并替换仿真设置 |
| `set_monte_carlo_settings` | 完整 settings | 替换数值/Lookup 分布配置，不执行实验 |
| `set_workspace` | 完整 workspace | 替换 IO Workspace，不修改模型定义或双 revision |
| `set_noise_seed` | seed 或 null | 设置/清除固定默认随机流种子 |
| `define_dimension` | displayName、size 或 elements | 只创建新 Dimension；首版不更新/删除 |
| `put_macro` | 完整 MacroDefinitionData | 新建或按签名更新宏 |
| `remove_macro` | 完整 MacroSignature | 删除宏 |
| `put_assertion` | 完整 ConditionalAssertionData | 新建或按 nameKey 更新断言 |
| `remove_assertion` | nameKey | 删除断言 |

首版没有 `create_view/delete_view/create_layer/delete_layer`。需要这些能力的模型先由 GUI 创建，AI 可编辑其已有投影和定义。

### 3.7 `zhichangsim.validate_document`

```json
{
  "documentId": "doc_01J...",
  "mode": "compile"
}
```

- `static`：调用 `validateDocument`，不加载外部文件。
- `compile`：在静态检查成功后，通过正式外部 Data/编译路径校验结构和输入；不执行 SimulationRunner。

返回 `valid`、错误/警告计数和 Issue 数组。Warnings 不自动等于 invalid；编译失败或 Error 使 valid=false。校验不修改 Document、dirty、双 revision 或 QDS。

### 3.8 `zhichangsim.save_document`

```json
{
  "documentId": "doc_01J...",
  "path": "examples/new-example.qds",
  "overwrite": false
}
```

- 原路径保存可省略 path；新文档或另存为必须提供工作区内 `.qds` 路径。
- 原路径保存时，磁盘 sourceToken 变化返回 `file_changed`；另存到已存在文件默认返回 `file_exists`。
- overwrite=true 才允许覆盖上述已有/已变化文件，但不绕过路径或 QDS 序列化校验。
- 保存允许 Warning，也允许用户显式保存含 Error 的草稿；协议不把 validate 伪装成隐式 Run。
- 成功后更新 path/sourceToken 并设置 dirty=false，Core 双 revision 不变；响应返回最新 DocumentSummary。
- 序列化/写盘失败保持原文件和内存状态，使用现有原子保存能力。

### 3.9 `zhichangsim.close_document`

```json
{
  "documentId": "doc_01J...",
  "discardChanges": false
}
```

脏文档且 discardChanges=false 时返回 `unsaved_changes`。成功后释放会话和所有句柄；进程退出等价于放弃未保存内存状态，绝不隐式保存。

## 4. 身份、脏状态与游标规则

1. 每个 edit 在当前调用中读取并修改最新 DocumentEditor，不携带 AI 并发版本号。
2. 实际内容变化使 dirty=true；no-op、读取和校验保持原 dirty，save 成功后 dirty=false。
3. elementId 由 Core 分配，创建后在该 Document 内稳定；AI 不把另一文档的 ID 混入当前调用。
4. 改名后 nameKey 及引用由 Core 同步；响应包含实际变化，AI 后续查询使用最新 get/list 结果。
5. 实际编辑使旧分页 cursor 失效；读取、no-op、校验和保存不影响 cursor。
6. 磁盘文件是否被其它进程修改只由 sourceToken 判断，不使用模型双 revision 猜测。

## 5. 错误协议

### 5.1 JSON-RPC / MCP 错误

未知工具、malformed JSON-RPC、Schema 外层结构错误和不支持的 MCP 版本使用协议错误。现代版本按规范返回 UnsupportedProtocolVersionError；legacy 使用对应 initialize 协商错误。不得把这类错误包装成模型诊断。

### 5.2 工具执行错误

路径、参数值、句柄、游标、Core 校验、保存冲突和 I/O 失败使用 `isError=true`，同时返回：

```json
{
  "protocolVersion": "qds.ai-editing/v1",
  "error": {
    "code": "file_changed",
    "message": "The QDS file changed after it was opened.",
    "details": { "path": "examples/lookup-demand.qds" },
    "retryable": true
  }
}
```

首版稳定 code：

- `invalid_arguments`、`unknown_document`、`unknown_element`、`unknown_view`、`unknown_layer`；
- `stale_cursor`、`unsupported_change`、`cascade_required`；
- `invalid_path`、`path_outside_workspace`、`file_not_found`、`file_exists`、`file_changed`；
- `invalid_document`、`validation_failed`、`save_failed`、`unsaved_changes`；
- `limit_exceeded`、`internal_error`。

`message` 面向调用者，`details` 使用结构化数据。Core Issue 保留在 details.issues，不把多个诊断拼成只能解析的文本。`internal_error` 不泄露凭据或任意堆栈；日志写 stderr。

## 6. MCP 表示

- `tools/list` 按工具名固定排序。统一 AiToolRegistry 为全部 28 个工具提供独立 JSON Schema 2020-12 inputSchema/outputSchema，嵌入共享 `$defs`、必填字段、枚举和示例；不再保留通用 object 占位。静态规范与示例检查见 `scripts/docs/check_ai_schemas.py`，真实 MCP 全工具响应检查见 `tests/ai/check_mcp_schemas.py`。
- 正常业务结果放入 `structuredContent`；同时以序列化 JSON 放入一个 TextContent，兼容只读取 content 的客户端。
- 工具执行错误同样包含结构化 error 和 TextContent，并设置 isError=true。
- 现代 `2026-07-28` 结果携带 `resultType` 和该版本要求的缓存元数据；legacy `2025-11-25` 不伪造现代字段。
- 首版工具集合固定，不声明 listChanged，不实现 Roots、Sampling、Logging 或服务器发起的 LLM 请求。
- 单帧最大 1 MiB，list 最大 200 项；超限返回稳定错误。stdout 除 JSON-RPC 帧外不得出现任何字符。

## 7. 正式示例流程

```text
create_document
  → edit define_dimension（可选）
  → edit put_element（定义 + 默认 View 投影）
  → edit put_element（Flow/Connector/Chart/Parameter Panel）
  → edit set_simulation_settings / set_monte_carlo_settings
  → validate compile
  → save 到 examples/<name>.qds
  → 宿主文件工具写 README/CSV
  → 现有 example-generator/TestExamples 或后续 Run 协议验收
```

修改既有示例时必须 open→describe/get→edit→validate→save；不能用 create_document 假装更新了原文件。保存成功不等于业务结果正确，skill 必须明确这一边界。

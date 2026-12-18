# AI 领域 Help、工具 Schema 与可发现性设计

状态：阶段 A/B 均已实现，专项、真实 MCP Schema 校验及 Release/Debug 各 63/63 全量回归通过。目标是让未预读项目内部设计的 AI 也能通过 MCP 自发现元素、公式和分析语义，再经示例与校验闭环正确建模。当前 modeling skill 只描述工作流程；`McpServer::emptySchema()` 仍返回通用 object，不能承担工具契约。人类文档与 AI Help 不强求 prose 相同，人类站点见 [双语离线文档与 Help 入口](user-documentation.md)。

## 1. 四层职责

1. **Modeling skill**：open/get/edit/validate/save 工作流、错误处理、上下文预算和“遇到陌生概念先查 Help”。
2. **工具 JSON Schema**：每个工具独立的输入/输出契约、必填字段、枚举、ID 与示例，不用通用 object 冒充。
3. **AI Domain Help**：按主题、分页、可查询的领域语义，回答“这个元素做什么、字段怎么填、公式为什么这样写”。
4. **Examples + Validation**：示例展示完整组合，结构化诊断验证最终结果；Help 不替代真实编译和 Run。

本设计分两个独立实施阶段：阶段 A 为 AI Help，阶段 B 为完整工具 Schema。每阶段分别评审、测试和提交，不在阶段 A 顺带重写全部编辑协议。

## 2. AI Help 内容源与边界

新增 `docs/ai-help/`，只保存面向 AI 的精简主题，不嵌入人类 HTML，也不把内部 C++ 设计文档直接作为提示词：

```text
docs/ai-help/
├── topics.json
├── en/
│   ├── elements-stock.md
│   ├── formula-expressions.md
│   └── ...
└── zh-CN/
    ├── elements-stock.md
    ├── formula-expressions.md
    └── ...
```

`topics.json` 是导航元数据而非第二份语义文档：每个主题含稳定 ASCII `topicId`、双语言文件、标题、摘要、关键词、relatedTools 和 relatedExamples。Markdown 是内容唯一来源。主题至少覆盖：

- Document/View/Projection/Workspace 与 ID/nameKey/sourceToken；
- Stock、Variable、Flow、Cloud、Connector、Lookup、Data；
- Chart、Parameter Panel、Model Parameters；
- 表达式、名称、Literal、单位、NA、时间与积分设置；
- 数组/Dimension/下标/归约、宏、Assertions；
- 全部内置函数的分类、签名、参数、限制和小例；
- Run/What-if、Monte Carlo、Sensitivity、模型解释；
- 常见诊断、非法结构和正确修复方式。

人类手册可以写背景、截图和完整教程；AI 主题优先契约、约束、最小示例和反例。两者共享正式 examples 与经过测试的函数事实，不要求段落、目录或语言长度一致。中英文 topicId 必须一致，允许自然语言表达不同。

## 3. 内置只读 AiHelpLibrary

新增独立 QtCore `AiHelpLibrary`：

- 构建时把 `topics.json` 与 Markdown 嵌入 `qds-ai` Qt Resource，AI exe 单独复制仍可查 Help，不依赖 MSI docs 目录或开发源码路径。
- 构造时一次性读取、校验并建立不可变主题索引；请求不重复解析全部 Markdown，不访问网络或任意文件路径。
- 主题内容发布后不可变，按主题/语言保存共享 const 文档；Help 调用不需要 documentId，不修改 Document、dirty、revision、Run 或分析状态。
- `protocolVersion` 为 `qds.ai-help/v1`，响应带 `helpVersion`（完整应用版本），避免把其它版本手册当成当前工具事实。

## 4. MCP 工具协议

### 4.1 `zhichangsim.list_help_topics`

输入：

```json
{
  "language": "en",
  "query": "random uniform",
  "limit": 20
}
```

- language 为 `en` 或 `zh-CN`，默认 en；AI 根据用户语言显式选择，不继承 GUI 或系统区域设置。
- query 可空；空查询返回稳定顺序的主题目录，非空查询搜索 ID、标题、摘要、关键词和正文，返回相关片段。
- limit 默认 20，范围 1–50。排序按标题/关键词命中、正文命中和稳定 topicId，不引入不透明的机器学习排名。

返回：

```json
{
  "protocolVersion": "qds.ai-help/v1",
  "helpVersion": "0.9.0.123",
  "items": [
    {
      "topicId": "functions.random-uniform",
      "title": "RANDOM UNIFORM",
      "summary": "...",
      "snippet": "...",
      "relatedTools": ["zhichangsim.edit_document"],
      "relatedExamples": ["lookup-demand.qds"]
    }
  ],
  "total": 1
}
```

### 4.2 `zhichangsim.get_help`

输入：

```json
{
  "topicId": "elements.stock",
  "language": "en",
  "cursor": null
}
```

返回 title、topicId、language、format=`markdown`、content、nextCursor、relatedTools/Examples 和 helpVersion。

- 单页最多 12,000 个 QString 字符，并优先在 Markdown block 边界结束，不截断 UTF-16 surrogate、代码围栏或表格行。
- 超过一页时返回不透明 cursor；cursor 绑定 helpVersion/topic/language/块位置，非法或失效使用稳定 `stale_cursor`。
- 未知主题使用 `unknown_help_topic`，非法语言/limit 使用 `invalid_arguments`，不把文件路径错误暴露给调用者。
- 首版不增加第三个 search 工具；list_help_topics 的 query 已承担发现。MCP Resources、站点搜索和全文 BM25 不在本期重复实现。

## 5. 完整工具 Schema（阶段 B）

新增 `src/ai/schemas/` 的 JSON Schema 2020-12 文件并嵌入资源，按工具分别提供 input/output。McpServer 的工具目录、描述和 Schema 从同一注册表读取；AiDocumentService 的实际处理名称必须与注册表一一对应。

- 通用 ID、ChangeNotification、ElementSnapshot、SimulationSettings 等使用共享 `$defs`，不散落复制。
- `edit_document` 按 change type 与 element kind 描述完整对象替换、required、enum、nullable 和示例；省略字段不能由 Schema 暗示“保留旧值”。
- Schema 是对外契约，Core/Editor 仍是业务校验权威，不在 AI 层新增第二套公式或模型验证器。
- 现有空 Schema 只作为迁移前现状，不为兼容而保留 `emptySchema()` 平行出口。迁移不改工具名称和已有合法调用。

## 6. Skill 与使用流程

Skill 只增加以下规则，不复制整本手册：

1. 先 tools/list 获取当前 Schema；陌生元素/函数先 list_help_topics，再 get_help。
2. 只引用当前 helpVersion 的签名，不凭 Vensim 记忆补未支持功能。
3. 根据 relatedExamples 查找完整组合；无法访问安装 examples 时明确说明，不猜文件路径。
4. 修改后必须 validate/Run 验证；Help 成功读取不等于模型正确。
5. 大主题分页读取，不把全部 Help 或人类手册一次放入上下文。

首版不新增 examples 复制/导入工具；relatedExamples 只提供稳定名称。后续是否允许从内置示例创建工作区副本另行评审。

## 7. 验证与 Profile

- 内容：双语言 topicId 一致、文件/示例引用存在、全部函数名称覆盖、无空主题、无机器路径、无未支持能力承诺。
- 单元：目录、空/非空 query、大小写、中英文、未知主题、页边界、代码块、Unicode、cursor 失效和 Help 无副作用。
- MCP：legacy initialize 与现代 server/discover 后均能 list/get，结构化错误、stdout 纯净、页大小和工具总数正确。
- Schema（阶段 B）：所有工具唯一且有非空契约，共享 `$defs` 可解析；代表性合法请求实际成功，缺字段/错误枚举实际失败，不能只验证 JSON 文件语法。
- Profile：记录嵌入主题数/字符数、首次索引耗时、1000 次 query、1000 次分页读取、峰值分配和重复解析计数；首次索引之后不得每次重读全部文件。Release 直接运行，随后按项目门禁执行 Release/Debug 回归。
- 人类站点字体、导航和安装器语言不属于 AiHelpLibrary 测试，分别由文档站点和 NSIS 验收覆盖。

非目标：任意文件/网络检索、AI 自动执行 Help 中的代码、MCP Sampling、由大模型生成工具 Schema、让人类 prose 与 AI prose 逐句一致。实现完成后停止等待审核，不自动提交、合并或推送。

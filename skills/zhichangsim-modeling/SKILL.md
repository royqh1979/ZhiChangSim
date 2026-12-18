---
name: zhichangsim-modeling
description: 使用知常仿真 AI MCP 工具创建、读取、修改、校验和保存原生 QDS 模型，执行普通 Run/What-if、Monte Carlo、Sensitivity 与模型解释，输出 View 模型图 PNG/JPEG，或制作带业务背景和操作说明的正式示例。适用于 .qds 建模、公式/Lookup/Data/参数/Chart/Parameter Panel 编辑、示例生成和普通仿真分析；不用于 GUI 画布鼠标操作。
---

# 知常仿真建模

通过 `zhichangsim-ai` 的 MCP 工具操作正式 DocumentEditor。不要猜内部 ID、不要直接改 ZIP/XML，也不要把保存成功当作业务结果已经验证。

## 1. 连接与事实来源

- 服务以 `zhichangsim-ai --workspace-root <已授权目录>` 启动，使用 MCP stdio。
- 工具名以 `zhichangsim.` 开头。先用 `tools/list` 获取当前 inputSchema/outputSchema；本 skill 不替代实时 Schema。
- 遇到陌生元素、字段或函数时，先用 `zhichangsim.list_help_topics` 按用户语言选择 `en` 或 `zh-CN` 查询，再用 `zhichangsim.get_help` 分页读取。只采用当前 `helpVersion` 的签名，不凭 Vensim 记忆补未支持功能。
- `relatedExamples` 只提供稳定示例名称；无法访问安装 examples 时明确说明，不猜文件路径。Help 读取成功不等于模型正确，修改后仍须 validate/Run。
- 只操作工作区内路径。遇到 `path_outside_workspace`、`file_changed` 或 `file_exists` 时不得绕开授权或默认覆盖。
- 服务提供 `qds.ai-editing/v1`。每个文档使用返回的不透明 `documentId`，元素使用实际 `elementId/nameKey`。

## 2. 新建模型

按以下顺序工作：

1. `zhichangsim.create_document`。
2. `zhichangsim.describe_document` 确认默认 View/Layer 和设置。
3. 如需数组，先用 `edit_document` 的 `define_dimension`。
4. 用 `put_element` 创建完整模型定义和初始 projection。先建 Stock/Variable/Lookup/Data，再建依赖它们的 Flow/Connector、Chart 和 Parameter Panel。
5. 用 `set_simulation_settings`、`set_monte_carlo_settings`、`set_noise_seed` 等明确配置。
6. `validate_document` 使用 `mode: "compile"`；保留并解释所有合法错误，不通过删除场景制造通过。
7. `save_document` 到明确目标路径，确认成功返回且 `dirty=false`。

`put_element` 是完整对象替换，不是局部 patch。新元素不需要 `elementId`；已有元素必须先 `get_element`，修改完整对象后写回，且不要通过 `put_element` 附带 projections 隐式重排投影。投影使用 `put_projection/remove_projection`。

## 3. 修改既有模型

1. `open_document` → `describe_document` → `list_elements`。
2. 对目标调用 `get_element`，读取完整 ElementSnapshot 和 projections。
3. 编辑后执行 compile 校验，再保存。修改副本时使用明确的另存路径，不假装原文件已更新。
4. 分页后继续编辑会使旧 cursor 失效；出现 `stale_cursor` 时重新 list/get。
5. 关闭脏文档前必须保存，或由用户明确允许 `discardChanges=true`。

改名、公式引用、Lookup alternatives、Data、数组和 Chart/Panel 校验由 Core 决定。不要在 prompt 中另写公式替换算法，也不要通过直接编辑 document.xml 绕过模型规则。

## 4. 制作正式示例

每个示例至少包含：

- 明确业务背景、变量含义和用户要观察的问题；
- 可打开的原生 `.qds`；
- 操作入口与预期可观察结果；
- 需要的相对路径伴生资源。

QDS 由本服务创建。README、CSV 等文本伴生文件可使用宿主提供的文件工具写入同一工作区。正式交付前：

- compile 校验通过；
- 用项目现有 TestExamples/仿真工具或后续 AI Run 能力验证预期数值；
- 图表、Parameter Panel 和 Model Parameters 指向真实元素；
- 不声称“已运行”除非实际执行过 Run。

## 5. 错误处理

- `unknown_document`：重新打开或创建文档。
- `unknown_element/view/layer`：重新读取当前模型，不猜替代 ID。
- `stale_cursor`：重新分页。
- `cascade_required`：说明实际级联范围，只有用户任务允许时才设 `allowCascade`。
- `validation_failed`：返回结构化 Issue，保留 elementNameKey/code/span。
- `unsaved_changes`：先保存或取得明确丢弃授权。
- `file_changed/file_exists`：比较目标并请求或遵循已有覆盖授权，不默认 `overwrite=true`。

## 5. 普通 Run 与 What-if

- `run_simulation` 可运行未保存模型，支持临时 `settings`、`parameterValues`、`lookupChoices`、`randomSeed`、`assertionsEnabled` 和 `targets`；覆盖不修改 QDS/dirty。
- 基线与 What-if 保持相同积分方法、步长和随机种子，除研究变量外不隐式改变其它输入。
- 保存返回的 `runId`，先读 `describe_run` 摘要，再用 `get_run_series` 按目标分页。不要把大数组一次性倒入上下文。
- `list_runs` 的 `outdated=true` 表示模型定义已变化，不能作为当前模型结果解释；参数值-only 变化按现有语义不会使 Run 过期。
- 取消使用 MCP `notifications/cancelled` 关联原请求；取消没有部分 Run。结果不再需要时显式 `delete_run`。
- Run 成功不等于业务结论正确；必须保留诊断、单位、外部数据和随机性边界。

## 6. Monte Carlo 分布计算

- `run_monte_carlo` 使用当前 QDS 的 MonteCarloSettings，可覆盖 `sampleCount/settings/designSeed/runSeed/targets`。N 是总 Case 数，不执行基准 Run。
- 结果先读 `summaries` 的 count/mean/stddev/分位数；需要时间变化时用 `describe_monte_carlo` 指定 target，逐 Case 输入/种子/状态用 `get_monte_carlo_cases` 分页。
- 固定 designSeed/runSeed 的相同配置可复现；普通单次 Run 不能代替分布结论，分位数带不是置信区间。
- 保留 successfulCases/failedCases 和 Issue，不把失败 Case 当零值。结果不再需要时 `delete_monte_carlo`。

## 7. Sensitivity 与模型解释

- `run_sensitivity` 需要显式 targets，数值 Literal 使用 lower/upper，Lookup 参数逐非基准备选表执行；结果含五种既有指标和 runCount。
- `describe_sensitivity` 只读已保存结果，不重跑。解释 Lookup 时使用 baseChoiceKey/scenarios，不伪造数值上下界。
- `analyze_causes` 支持 causes/uses 树，`analyze_causal_chain` 读取最短因果链，`analyze_loops` 返回路径/极性/截断，`check_units` 返回结构化 Issue。
- 这些分析显式传 nameKey，不依赖画布选择；空 Loop 只表示当前来源和范围内没有回路。

## 8. 模型图 PNG/JPEG

- `render_model_image` 使用当前 documentId，可指定 viewId/elementIds、png/jpeg、工作区内 path、scale/width/height 和 overwrite。
- 只输出静态 QDS View：不包含选择、网格、编辑器或临时高亮；Chart 不含 Run 曲线，Panel 只显示当前参数。
- 不提供结果曲线、统计图或因果分析图片。不要把模型图说成仿真结果图。
- 默认不覆盖已有文件，扩展名必须与格式匹配。成功返回后核对 width/height/byteCount/path；渲染不修改 dirty 或 QDS。

不提供 AI undo/redo、Live/Interactive。不要把普通单次 Run 描述成分布/敏感性分析，也不要把 Outdated 结果当作当前模型事实。

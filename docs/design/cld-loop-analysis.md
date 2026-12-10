# 无公式 CLD 的 Sketch 回路分析详细设计

状态：已定稿。功能定位见 [模型分析与验证工具设计](model-analysis.md) §7 和 [Loop 分析详细设计](loop-analysis.md) 的后续候选。目标是让只画因果图、尚未填写公式的模型也能得到真实回路分析，而不是把空结果误当成“没有回路”。

## 1. 用户价值与范围

- 纯 CLD 使用 Connector 拓扑和声明极性分析反馈回路，复用现有结果列表、R/B/?、scope、结果上限和画布定位。
- 含公式模型可以显式在 Equations 与 Sketch 两种视图之间切换，比较“计算语义中的回路”和“图面声明中的回路”。
- 两种数据源只共用图表示和枚举算法，不合并成双边图、不互相补边，也不改变公式是仿真因果语义权威、Connector 是图面声明的既有边界。

## 2. 数据源与链接语义

### 2.1 Equations 模式

完全保持当前行为：

- 使用 `analyzeDocument()` 的公式依赖和 Flow→Stock 动态关系，不读取 Connector 拓扑。
- 公式推断极性、Stock 流入为正/流出为负、宏/数组 Unknown 等规则不变。
- Stock 初值依赖不进入运行期回路。

### 2.2 Sketch 模式

- 只读取普通 `ElementKind::Connector` 的 `from → to`，两端必须都是 ModelElement。Comment/LoopIdentifier 不是合法端点，Cloud、Flow 物料管线和手工 Loop Identifier 不作为 Sketch 链接。
- `ConnectorPolarity::Positive` 映射 Positive，Negative 映射 Negative，None 映射 Unknown。Delay 记号只表示时间特性，不翻转符号，也不自动把 Unknown 变成已知。
- Document 已保证同一 from→to 至多一条 Connector 且禁止直接自连接，实现不另建重复/自环兼容语义；合法多节点回路仍完全支持。
- Sketch 不调用 `analyzeDocument()`，不解析公式，也不推断 Stock/Flow 动态关系。公式存在与否不影响 Sketch 拓扑。
- 同一 SCC/Tarjan、Johnson、selected 子图、结果上限、路径规范化和 R/B/? 乘积规则与 Equations 共用。无符号边仍参与回路枚举，只是相关回路为 Unknown。

## 3. 共享内部图表示与 Core API

内部 `CausalGraphLink` 不再只保存 Stock/Flow 的整数符号，改为内部枚举：

```cpp
enum class CausalLinkPolarity { Inferred, Positive, Negative, Unknown };

struct CausalGraphLink {
    EntityId source;
    EntityId target;
    CausalLinkPolarity polarity = CausalLinkPolarity::Inferred;
};
```

- `Inferred` 仅用于 Equations 的公式边，继续经 `inferCausalPolarities()` 求值；Positive/Negative 用于 Stock/Flow 或 Sketch 已知声明；Unknown 用于 Sketch 无符号声明。
- 内部图构建拆成 `buildCausalGraph(document, analysis)` 和 `buildSketchCausalGraph(document, viewId)`，共享邻接去重与稳定排序收尾，不复制两套排序/图收尾代码。
- 公开 API 增加数据源参数，默认 Equations 以保持现有调用语义：

```cpp
enum class LoopAnalysisSource { Equations, Sketch };

LoopAnalysisResult analyzeLoops(const Document &document,
    EntityId selected = 0, int resultLimit = 50,
    LoopAnalysisSource source = LoopAnalysisSource::Equations);
```

- 返回值继续使用同一 ModelLoop/LoopLink，不保存 Document、Connector 或 AST 指针，不新增平行结果类型。
- selected、无效 ID、空图、截断和 `enumeratedLoops` 工作量语义与现有实现一致。

## 4. 对话框

- LoopAnalysisDialog 顶部增加 **Source** 下拉框：`Equations`、`Sketch`，与 Scope、结果数量和 Refresh 位于同一设置区。
- 打开时检查 Document 是否存在任何非空公式（普通 equation、Stock initialEquation 或 element equation）：完全无公式时默认 Sketch，否则默认 Equations。用户随时可显式切换，切换立即针对当前 Document 重算。
- 标题或设置区始终能看出当前数据源；空结果只表示当前来源没有回路，不推广到另一来源。示例提示为 `No loops found in the sketch.` / `No loops found in the equations.`
- 结果列表、scope、截断、双击/右键后续扩展规则不变。Sketch 的链接对应真实 Connector，但本期仍不自动选中/高亮或创建任何元素。

## 5. 非目标

- 不根据 Connector 极性执行仿真，不把 Sketch 回路当作计算稳定性或回路增益证据。
- 不把公式边和 Sketch 边合并去重，不自动同步两种模式，不修改 Connector 或 Loop Identifier。
- 不在本期实现 CLD 高亮覆盖层、缺失连接投影、从结果创建环标记、短回路或机制归类。
- 不改变图-方程一致性检查和 Connector 极性交叉校验的现有规则。

## 6. 测试与 profile

- Core：纯 CLD 正/负/未知回路、无符号边、Delay、Comment/Cloud/Flow/Loop Identifier 排除、selected、无效 ID、空图、结果上限与截断。
- 混合模型：Equations 与 Sketch 可得到不同且各自正确的结果，证明没有双边合并；默认参数仍走 Equations。
- App：无公式默认 Sketch、含公式默认 Equations、手动切换、两种空状态文案、scope/Refresh 和现有对话框生命周期。
- Profile：在现有 500 元素方程负载外建立同规模纯 Connector 图，记录 Sketch 图构建、完整/selected 枚举、返回回路数和 checksum；确认 Sketch 不调用 analyzeDocument、不遍历公式 AST，并复用 SCC/Johnson。
- 完成后先 Release 后 Debug 全量回归，同步 NEWS、model-analysis 状态和 profile 索引。

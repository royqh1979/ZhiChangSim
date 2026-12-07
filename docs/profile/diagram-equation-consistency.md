# 图-方程一致性检查性能与验证

## 范围与方法

- 负载：500 个变量、750 条公式依赖边、500 条普通 Connector；同时存在一致连接、缺失连接和多余连接。
- 工具：`profile-consistency [iterations]`，默认 50 次；Release 直接运行完整 `analyzeDocument()`。
- 输出依赖边、Connector、Warning、Note 和累计诊断 checksum，确保计时覆盖有效工作。当前负载每次产生 250 条 `connector-not-in-equation` 和 500 条 `equation-reference-not-connected`。

运行：

```bash
cmake --build <RELEASE_BUILD_DIR> --target profile-consistency --parallel
QT_FORCE_STDERR_LOGGING=1 <RELEASE_BUILD_DIR>/tests/profile/profile-consistency.exe 50
```

## 结果

环境：MinGW GCC 8.1.0，Qt 5.15.18 静态 Release，Windows 11。

| 操作 | 次数 | 总耗时 ms | 每次 μs | 依赖边 | Connector | Warning | Note |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 完整公式与图一致性分析 | 50 | 41.613 | 832.264 | 750 | 500 | 250 | 500 |

## 结论

- 每次完整分析约 0.83 ms，包含既有公式 AST 解析、宏依赖处理和新增集合对照，不能把诊断数量当作额外 AST 遍历次数。
- 实现只在 `AnalysisBuilder::finish()` 中复用已完成的依赖图：Connector 变量对和 dependent→references 反向邻接各构造一次，没有逐变量调用 `AnalysisReport::references()` 扫描全图，也没有第二次公式解析。
- 当前规模下无需增加缓存或平行依赖表示；后续扩大模型规模时沿用本 profile 复查完整分析时间和边数。

# Loop 分析性能与验证

## 范围与方法

- 固定 500 个模型元素：497 个普通变量、1 个 Stock、2 个 Flow；包含长依赖链、3 个普通变量回路和 2 个 Stock/Flow 回路。
- 正确性校验：完整结果恰好 5 条回路，其中 Reinforcing=2、Balancing=2、Unknown=1；Stock scope 返回 2 条；上限 2 时保存 2 条、检查 3 条并设置 truncated。
- 工具：`profile-loop-analysis [iterations]`，默认 100 次；Release 前台直接运行。输出操作、次数、总毫秒、每次微秒、返回回路数和 checksum。

```bash
cmake --build <RELEASE_BUILD_DIR> --target profile-loop-analysis --parallel
QT_FORCE_STDERR_LOGGING=1 <RELEASE_BUILD_DIR>/tests/profile/profile-loop-analysis.exe 100
```

## 结果

环境：MinGW GCC 8.1.0，Qt 5.15.18 静态 Release，Windows 11。

| 操作 | 次数 | 总耗时 ms | 每次 μs | 返回回路数 | checksum |
| --- | ---: | ---: | ---: | ---: | ---: |
| AnalysisReport 构建 | 100 | 49.179 | 491.789 | 0 | 50000 |
| 完整 Loop 分析 | 100 | 2398.640 | 23986.400 | 5 | 18245100 |
| Stock scope Loop 分析 | 100 | 2395.300 | 23953.000 | 2 | 18005700 |
| 全部变量极性映射 | 100 | 9.665 | 96.652 | 0 | 733202300 |
| 上限 2 的截断分析 | 100 | 77.171 | 771.714 | 2 | 122400 |

## 热点与结论

- 极性映射直接遍历现有 Formula AST；没有重新解析公式。完整 Loop 分析每次只调用一次 `analyzeDocument()`，CausalAnalysis 与 LoopAnalysis 共用同一因果图构建入口，没有第二套 Stock/Flow 拓扑。
- 主要时间位于 Johnson 搜索的逐起点遍历，而不是依赖分析或极性映射。当前 selected scope 仍复用同一枚举并过滤，因此本负载中与完整分析耗时接近。
- 结果上限有效：找到额外匹配回路后停止，截断场景不再无界生成全部结果。
- 本轮只记录热点，不据此改变搜索算法或扩大功能范围。后续若立项优化，应优先评估 SCC 剪枝和 selected 的子图收缩，并使用同一负载比较修改前后结果与 checksum。

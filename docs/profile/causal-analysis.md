# 因果树、使用树与因果链性能与验证

## 范围与方法

- 负载：25×25 分层变量，共 500 个；每个非首层变量引用上一层同列变量。对第一列执行 25 节点 Causes/Uses 树和 25 节点最短链。
- 工具：`profile-causal-analysis [iterations]`，默认 50 次；Release 直接运行公开 Core API。
- 输出结果节点数和路径长度，确保 BFS 和两棵树都覆盖完整目标路径。跨列无路径的边界由 Core 测试覆盖，不用错误路径充当性能负载。

运行：

```bash
cmake --build <RELEASE_BUILD_DIR> --target profile-causal-analysis --parallel
QT_FORCE_STDERR_LOGGING=1 <RELEASE_BUILD_DIR>/tests/profile/profile-causal-analysis.exe 50
```

## 结果

环境：MinGW GCC 8.1.0，Qt 5.15.18 静态 Release，Windows 11。

| 操作 | 次数 | 总耗时 ms | 每次 μs | 结果节点 | 路径长度 |
| --- | ---: | ---: | ---: | ---: | ---: |
| Causes Tree | 50 | 40.093 | 801.866 | 25 | — |
| Uses Tree | 50 | 40.357 | 807.148 | 25 | — |
| Causal Chain（单条最短） | 50 | 38.727 | 774.530 | — | 25 |
| Causal Chains（全部简单路径） | 50 | 40.077 | 801.538 | 1 | 25 |

## 图形场景与 PNG

另以 `profile-causal-graph 20` 测量限定深度为 4/5 的场景重建和完整 PNG 渲染：

| 操作 | 次数 | 总耗时 ms | 每次 μs | 图像尺寸 |
| --- | ---: | ---: | ---: | --- |
| 深度修改与场景重排 | 20 | 36.610 | 1830.515 | — |
| 完整场景 PNG 渲染 | 20 | 190.329 | 9516.475 | 1152×152 |

深度修改会按新上限重建对应树并重新布局，PNG 导出只读取场景一次，不包含视口缩放、文件对话框或剪贴板等待；没有证据要求引入额外图形缓存。

## 结论

- 每次调用包含一次完整 `analyzeDocument()`，因此耗时不能解释为单纯 BFS 或树遍历 self-time。
- 邻接图和下游反转每次只构造一次；BFS 已访问集合防止重复入队，路径前驱表只保存必要状态。树递归仅沿祖先路径判断环，不缓存失效的 Document 指针。
- 当前没有证据要求跨调用缓存 AnalysisReport 或引入平行依赖图；后续优化应先单独剖析公式分析与图遍历占比。

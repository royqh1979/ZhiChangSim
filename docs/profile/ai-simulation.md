# AI 普通 Run Profile

## 工具与目的

`profile-ai-simulation [count]` 覆盖共享 RunCoordinator 连续两次参数覆盖 Run，以及 AI 重复 What-if 和序列查询。输出编译、外部分析、Data 准备次数和 JSON 字节，不只记录墙钟时间。

```bash
cmake --build <RELEASE_BUILD_DIR> --target profile-ai-simulation --parallel
<RELEASE_BUILD_DIR>/tests/profile/profile-ai-simulation.exe 50
```

## 2026-12-18 结果

| 阶段 | 次数 | 总 ms | 每次 us | 编译 | 外部分析 | Data 准备 | JSON 字节 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| shared_coordinator_two_runs | 2 | 3.5079 | 1753.950 | 1 | 2 | 1 | 0 |
| ai_what_if_runs | 50 | 15.4856 | 309.712 | 0 | 0 | 0 | 12050 |
| ai_series_queries | 50 | 1.3951 | 27.902 | 0 | 0 | 0 | 30450 |

- 共享协调层两次普通 Run 只编译一次；每次新分析仍分别加载外部数据，无外部文件且仅参数值变化时不重复准备 Data。
- AI 50 次 What-if 均发布独立不可变 Run；随后 50 次序列查询只读取最后一个 Run，没有增加编译、外部分析或 Run 数。
- 查询响应按 20 个样本分页，未为每页复制完整 Run。当前热点主要是执行和协议生命周期，不需要增加查询缓存或并发 Runner。

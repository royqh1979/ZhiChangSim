# AI Monte Carlo Profile

## 工具与目的

`profile-ai-monte-carlo [samples]` 使用 AI Document Service 执行固定种子的 Uniform 分布实验，再读取目标统计/Time bands 和 Cases 宽表。run_count 同时用于确认查询没有隐式重跑。

```bash
cmake --build <RELEASE_BUILD_DIR> --target profile-ai-monte-carlo --parallel
<RELEASE_BUILD_DIR>/tests/profile/profile-ai-monte-carlo.exe 200
```

## 2026-12-18 结果

| 阶段 | 调用数 | 总 ms | 每次 us | Run/Case 数 | JSON 字节 |
| --- | ---: | ---: | ---: | ---: | ---: |
| monte_carlo_execute | 1 | 21.1986 | 21198.6 | 200 | 410 |
| monte_carlo_describe | 1 | 0.6675 | 667.5 | 200 | 35247 |
| monte_carlo_cases | 1 | 0.4727 | 472.7 | 200 | 28735 |

- 200 个样本对应 200 个 Case，没有额外基准 Run。
- describe 和 Cases 查询均保留原 run_count，不增加实验或外部分析。
- 统计/Time bands 与 Cases 按需读取，执行响应只返回摘要，避免把全部样本默认塞进上下文。

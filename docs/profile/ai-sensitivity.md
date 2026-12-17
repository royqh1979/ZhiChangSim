# AI Sensitivity 与模型解释 Profile

## 工具与目的

`profile-ai-sensitivity [count]` 重复执行单目标/单 Literal Sensitivity（基准 + lower/upper），再读取存储结果；另以同次数执行 Causes、Loops、Units 三种只读分析。

```bash
cmake --build <RELEASE_BUILD_DIR> --target profile-ai-sensitivity --parallel
<RELEASE_BUILD_DIR>/tests/profile/profile-ai-sensitivity.exe 20
```

## 2026-12-18 结果

| 阶段 | 次数 | 总 ms | 每次 us | Run 数 | JSON 字节 |
| --- | ---: | ---: | ---: | ---: | ---: |
| sensitivity_execute | 20 | 17.8229 | 891.145 | 3/次 | 0 |
| sensitivity_describe | 20 | 0.1851 | 9.255 | 3 | 543 |
| model_explanation_triple | 20 | 0.4015 | 20.075 | 0 | 0 |

- 每次 Sensitivity 为基准加两个扰动 Run，目标数量不增加 Run 数。
- describe 不重新执行分析，run_count 保持为 3。
- 因果树、Loop 和单位分析均不触发仿真；无隐藏 Named Run 或文件写入。

# 单位分析性能与验证

## 范围与方法

- 负载：500 个带 `kg*m/s^2` 声明单位的变量，每个公式包含前序引用、乘法和带 TIME STEP 的 DELAY。
- 工具：`profile-unit-analysis [iterations]`，默认 100 次；Release 直接运行完整 `validateUnits()`。
- 输出变量数和诊断 checksum；本负载无合法单位错误，checksum 必须为 0。

运行：

```bash
cmake --build <RELEASE_BUILD_DIR> --target profile-unit-analysis --parallel
QT_FORCE_STDERR_LOGGING=1 <RELEASE_BUILD_DIR>/tests/profile/profile-unit-analysis.exe 100
```

## 结果

环境：MinGW GCC 8.1.0，Qt 5.15.18 静态 Release，Windows 11。

| 操作 | 次数 | 总耗时 ms | 每次 μs | 变量数 | 诊断 checksum |
| --- | ---: | ---: | ---: | ---: | ---: |
| 完整单位检查（含 SI 定义展开） | 100 | 56.766 | 567.664 | 500 | 0 |

每次检查约 0.57 ms，包含 AST 遍历和单位表达式处理。公式 AST 直接复用 ModelElement 持有对象，声明单位在一次检查内按 EntityId 缓存，不重复解析单位字符串；没有增加第二次公式解析或平行公式图。

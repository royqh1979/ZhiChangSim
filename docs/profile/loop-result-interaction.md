# Loop 结果高亮与真实选择性能

## 范围与方法

- 固定 500 个变量、500 条分析边、250 条真实 Connector 和 250 条缺失连接投影。
- 每次高亮应包含 1000 个覆盖图元；真实选择应包含 500 个变量和 250 个 Connector，共 750 个图元。
- `profile-loop-interaction [iterations]` 默认 100 次，Release 前台直接运行；输出操作、次数、总毫秒、每次微秒、图元数和 checksum。

```bash
cmake --build <RELEASE_BUILD_DIR> --target profile-loop-interaction --parallel
QT_FORCE_STDERR_LOGGING=1 <RELEASE_BUILD_DIR>/tests/profile/profile-loop-interaction.exe 100
```

环境：MinGW GCC 8.1.0，Qt 5.15.18 静态 Release，Windows 11。

## 结果

| 操作 | 次数 | 总耗时 ms | 每次 μs | 图元数 | checksum |
| --- | ---: | ---: | ---: | ---: | ---: |
| 高亮创建/替换 | 100 | 1329.960 | 13299.600 | 1000 | 100000 |
| 高亮清理并重新创建 | 100 | 12302.500 | 123025.000 | 1000 | 0 |
| 整环真实选择 | 100 | 16710.700 | 167107.000 | 750 | 75000 |

## 结论

- 综合校验确认覆盖图元数、真实选择数、缺失链接不可选状态和 undo 命令数均正确；高亮与选择没有调用 `analyzeLoops()`，没有修改 Document。
- 高亮清理并重新创建以及大批量真实选择的耗时明显高于单次图元构造，涉及 QGraphicsScene 删除、选择和通知路径。保留该热点证据，不在本功能中追加优化。
- 缺失连接只创建分析专用 `QGraphicsPathItem`，不进入 `m_items`、真实选择或持久化；文档重置时在 Scene 变更入口先清理覆盖层，避免二次释放。

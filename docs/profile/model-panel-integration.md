# Model 面板与 View 集成 Profile

## 场景与命令

```bash
cmake --build <RELEASE_BUILD_DIR> --target profile-model-panel-integration profile-views --parallel
<RELEASE_BUILD_DIR>/tests/profile/profile-model-panel-integration.exe 100
<RELEASE_BUILD_DIR>/tests/profile/profile-views.exe 3
```

`profile-model-panel-integration` 固定 100 个节点及 99 条未选 Connector、100 次迭代。节点计划与 Add/undo 必须精确添加 10000 个节点投影、0 个 Connector；Flow Show/undo 必须精确添加 100 个 Flow 和 100 个 Cloud、0 个 Connector。

| 操作 | 总耗时 ms | 每次 µs | 计划/实际新增 | 自动 Cloud | 未选 Connector | checksum |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 100 节点 Plan | 2.703 | 27.032 | 10000/10000 | 0 | 0 | 10000 |
| 100 节点 Add + undo | 62.460 | 624.595 | 10000/10000 | 0 | 0 | 10000 |
| Flow Show + undo | 1.098 | 10.978 | 100/200 | 100 | 0 | 200 |

热点审查：Plan 只做一次选择和目标状态预检，不修改 Document；Add 不再扫描并隐式加入 Connector。Flow Show 只搜索自动 Cloud 的非重叠位置，未引入全模型依赖遍历。每个操作均有一个 undo 组，checksum 证明没有额外投影。

2026-12-18 `documentReset` 面板重建修复后复跑同一 Release Profile：Plan 0.5007 ms、Add + undo 14.0928 ms、Flow Show + undo 0.2690 ms；三项请求数、新增集合、自动 Cloud、Connector 和 checksum 均保持上述固定值。新增清空只发生在文档重置通知，普通增量刷新仍复用节点，未增加隐式投影或遍历。连续打开两个 QDS 的 GUI 回归单独验证旧 EntityId 不再残留。

原 `profile-views` 的 `copy_to_view` 场景已改为 `add_to_view`，显式选择全部 100 节点和 500 Connector，继续验证 600 个精确投影。修改前基线为 1.431 ms、5817 次分配、551472 字节；修改后同场景为 6.709 ms、5817 次分配、591528 字节，checksum 均为 4626124860715421767，不变量通过。

本轮系统负载明显异常：scene_switch 从 4.846 ms 变为 27.373 ms，delete/duplicate 等未改路径也同步变慢，不能把 add_to_view 墙钟比值直接归因于新实现。分配次数没有增加；新增字节来自显式预检和计划容器。未基于该异常轮次追加优化。新功能自身的固定负载与精确集合以 `profile-model-panel-integration` 为准。

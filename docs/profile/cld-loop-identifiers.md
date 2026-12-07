# CLD Loop Identifier 性能与验证

## 范围与方法

- 负载：500 个带名称的 Loop Identifier，按 25 列网格布置；类型修改在实际 DocumentController/DiagramScene 上执行，绘制使用正式 Item 和 QPainter 路径。
- 工具：`profile-loop-identifiers [count]`，默认 count=500；Release 前台运行，不在调试器中计时。
- 分阶段测量 Core 创建、500 Item 一次性 Scene 同步、20 次类型修改及对应重排/Item 刷新、10 次全场景绘制。`scene_items` 同时作为每阶段实际处理对象数，避免只记录空操作耗时。

运行：

```bash
cmake --build <RELEASE_BUILD_DIR> --target profile-loop-identifiers --parallel
QT_FORCE_STDERR_LOGGING=1 QT_QPA_FONTDIR=C:/Windows/Fonts \
  <RELEASE_BUILD_DIR>/tests/profile/profile-loop-identifiers.exe 500
```

## 结果

环境：MinGW GCC 8.1.0，Qt 5.15.18 静态 Release，Windows 11。

| 操作 | 次数 | 总耗时 ms | 每次 μs | Scene Item 数 |
| --- | ---: | ---: | ---: | ---: |
| Core 创建 | 500 | 0.729 | 1.458 | 0 |
| Scene 同步 | 1 | 1.234 | 1233.700 | 500 |
| 类型修改、整组重排和 Item 刷新 | 20 | 13.165 | 658.255 | 500 |
| 全场景绘制 | 10 | 332.838 | 33283.830 | 500 |

## 结论

- 类型修改包含原组/新组扫描与排序以及被重排 Item 的通知刷新，20 次均实际处理 500 个场景对象；当前每次约 0.66 ms，未出现重复 Scene 重建。
- 全场景绘制是本负载的最大阶段，每次约 33.28 ms；该阶段包含 500 个弧路径、箭头和文本栅格化，不能与 Core 重排耗时相加解释。
- 当前数据只表明大批量绘制值得后续在出现交互性能问题时单独分析；本功能没有据此修改生产代码或增加缓存。径向线修正通过显式弧起点消除 `arcTo()` 的自动连接线，不引入额外绘制通道。

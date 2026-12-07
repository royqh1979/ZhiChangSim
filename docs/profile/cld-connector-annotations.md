# CLD Connector 标注性能与验证

## 范围与方法

- 负载：500 条带极性和 Delay 记号的 Connector，以及它们的 1000 个端点变量；Scene 共 1500 个 Item。
- 工具：`profile-connector-annotations [count]`，默认 count=500；Release 前台运行，不在调试器中计时。
- 分阶段测量 Core 创建、Scene 同步、100 次标注修改及 Item 刷新、10 次全场景绘制。`scene_items` 记录每阶段实际对象数，避免把空操作当成有效负载。

运行：

```bash
cmake --build <RELEASE_BUILD_DIR> --target profile-connector-annotations --parallel
QT_FORCE_STDERR_LOGGING=1 QT_QPA_FONTDIR=C:/Windows/Fonts \
  <RELEASE_BUILD_DIR>/tests/profile/profile-connector-annotations.exe 500
```

## 结果

环境：MinGW GCC 8.1.0，Qt 5.15.18 静态 Release，Windows 11。

| 操作 | 次数 | 总耗时 ms | 每次 μs | Scene Item 数 |
| --- | ---: | ---: | ---: | ---: |
| Core 创建已标注 Connector | 500 | 2.463 | 4.926 | 0 |
| Scene 同步 | 1 | 17.326 | 17325.700 | 1500 |
| 标注修改及 Item 刷新 | 100 | 152.524 | 1525.244 | 1500 |
| 全场景绘制 | 10 | 816.430 | 81643.030 | 1500 |

另对 60 个 SVG 图标执行 100 轮渲染，共 6000 次，总耗时 879.814 ms，每次 146.636 μs。

## 结论

- 标注修改每次约 1.53 ms，包含 ChangeSet、单项 Item 刷新和既有依赖路径遍历；没有触发全 Scene 重建，1500 个 Item 在整个阶段保持存在。
- 全场景绘制是最大阶段，每次约 81.64 ms，覆盖正式曲线路径、箭头、极性文本和双 Delay 线段；不能把 inclusive 绘制耗时与 Core/通知耗时相加。
- 当前 profile 没有证明需要额外缓存或变更路径算法，因此本功能不做附带性能优化。后续若大规模标注编辑出现交互问题，应先对依赖路径遍历做热点分析，再单独决策。

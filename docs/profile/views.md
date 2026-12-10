# 多 View 核心与 Scene 生命周期 Profile

日期：2026-12-10。环境：Windows、MinGW GCC 8.1、Qt 5.15.18 静态 Release；直接前台运行，不在调试器中计时。

## 目的与负载

验证多 View 切换、复制、关闭/撤销及 QDS Workspace 恢复没有隐藏编译、Run 或非活动 Scene 工作，并审查重复重建和分配。

固定负载由程序确定生成：100 个共享 Variable、500 条共享 Connector、5 个 View；每 View 600 个投影，总计 3000 个投影。活动 Scene 含 600 个 DiagramItem 和 2 个 SceneLayer/AssistLayer 容器。无私有 Comment/Loop、无数组、无 Simulation Run。

```bash
export PATH="/d/qt/mingw64/bin:/d/qt/qt5-static-64/bin:$PATH"
cmake --build /r/build-qdynamic-simulator-qt5-release --target profile-views --parallel 4
QT_FORCE_STDERR_LOGGING=1 QT_QPA_FONTDIR=C:/Windows/Fonts \
  /r/build-qdynamic-simulator-qt5-release/tests/profile/profile-views.exe 3
```

参数为每种操作的轮数；每轮 Scene 切换遍历 5 个 View。临时 QDS 位于系统临时目录，QSettings 使用独立组织/应用并关闭自动保存，退出时清理。

输出为 CSV：操作、次数、总毫秒、每次微秒、全局 new/new[] 次数与字节、Document/Active/Reset 通知数、Scene 图元数、活动 View 投影数和稳定校验和。分配计数包含 Qt/Scene，用于识别重复工作，不作为 self-time。校验和按 View 顺序、语义名称/端点、Layer 名称和布局计算，不依赖加载时可重映射的 ID。

## 基线

| 操作 | 次数 | 总 ms | 每次 us | 分配次数 | 分配字节 | Doc/Active/Reset |
| --- | ---: | ---: | ---: | ---: | ---: | --- |
| scene_switch | 15 | 76.083 | 5072.220 | 125531 | 11253256 | 0/14/0 |
| duplicate_view | 3 | 23.715 | 7905.167 | 33501 | 2777880 | 3/3/0 |
| close_view | 3 | 22.788 | 7595.933 | 31215 | 2585352 | 3/3/0 |
| close_undo | 3 | 21.865 | 7288.467 | 33192 | 2770032 | 3/3/0 |
| close_redo | 3 | 22.583 | 7527.600 | 31131 | 2583024 | 3/3/0 |
| qds_save_workspace | 1 | 15.890 | 15890.100 | 652 | 26008 | 0/0/0 |
| qds_parse_file | 1 | 13.436 | 13435.800 | 5585 | 500832 | 0/0/0 |
| qds_open_workspace | 1 | 29.619 | 29619.500 | 22069 | 2068512 | 1/1/1 |

纯 View 操作的 simulationRevision、compilationRevision 均不变，Run 数为 0；校验和为 4626124860715421767。

热点证据：纯 QDS 解析仅 13.436 ms / 5585 次分配，完整打开却为 29.619 ms / 22069 次分配。调用路径显示 `documentReset` 已由 Scene 完整重建，随后 MainWindow 的 `activeViewChanged` 又调用一次 `rebuildActiveView()`。差额约两次 Scene 创建，而不是 XML 解析本身。

## 去除重复 Reset 重建后

修改仅让 `documentReset` 后的活动 View 通知恢复选择/视口，不再第二次重建 Scene；普通 View 切换仍重建，通知数量、持久化和校验和不变。

第一轮：

| 操作 | 次数 | 总 ms | 每次 us | 分配次数 | 分配字节 | Doc/Active/Reset |
| --- | ---: | ---: | ---: | ---: | ---: | --- |
| scene_switch | 15 | 75.511 | 5034.087 | 125531 | 11253256 | 0/14/0 |
| duplicate_view | 3 | 22.987 | 7662.267 | 33501 | 2777880 | 3/3/0 |
| close_view | 3 | 22.779 | 7592.967 | 31215 | 2585352 | 3/3/0 |
| close_undo | 3 | 21.819 | 7272.967 | 33192 | 2770032 | 3/3/0 |
| close_redo | 3 | 23.866 | 7955.167 | 31131 | 2583024 | 3/3/0 |
| qds_save_workspace | 1 | 16.074 | 16074.000 | 652 | 26008 | 0/0/0 |
| qds_parse_file | 1 | 13.028 | 13028.100 | 5585 | 500832 | 0/0/0 |
| qds_open_workspace | 1 | 22.924 | 22923.700 | 15854 | 1369112 | 1/1/1 |

第二轮：

| 操作 | 次数 | 总 ms | 每次 us | 分配次数 | 分配字节 | Doc/Active/Reset |
| --- | ---: | ---: | ---: | ---: | ---: | --- |
| scene_switch | 15 | 73.830 | 4922.020 | 125531 | 11253256 | 0/14/0 |
| duplicate_view | 3 | 22.454 | 7484.600 | 33501 | 2777880 | 3/3/0 |
| close_view | 3 | 21.711 | 7237.067 | 31215 | 2585352 | 3/3/0 |
| close_undo | 3 | 21.438 | 7145.900 | 33192 | 2770032 | 3/3/0 |
| close_redo | 3 | 22.393 | 7464.367 | 31131 | 2583024 | 3/3/0 |
| qds_save_workspace | 1 | 15.617 | 15617.400 | 652 | 26008 | 0/0/0 |
| qds_parse_file | 1 | 16.827 | 16826.600 | 5585 | 500832 | 0/0/0 |
| qds_open_workspace | 1 | 23.594 | 23594.200 | 15854 | 1369112 | 1/1/1 |

两轮完整打开平均 23.259 ms，相对基线减少约 21.5%；分配从 22069 固定降至 15854，减少 28.2%。修复后“完整打开－纯解析”的差额约一次 Scene 重建及 UI 恢复，不再有第二次重建的分配证据。其它操作只有正常时间波动，分配数与通知数不变。

结论：保留单次 Reset 重建修复；本阶段没有证据支持进一步加缓存、索引或后台 Scene。纯 View 切换、Duplicate、Close/undo 均无额外编译或 Run；QDS 打开作为文档重置仅推进一次仿真/编译修订。

# Layer 与 AssistLayer 性能

## 用途与输入

对应 `tests/profile/LayerProfile.cpp`，目标 `profile-layers`。固定场景为 100 个 Layer、500 个变量、500 条真实 Connector 和 500 条 Loop 分析边；不读取外部模型，不写入结果文件。

输出 CSV 列：操作、调用次数、阶段总毫秒数、每操作 self-time 微秒、图元数、Layer 数和分析图元数。末尾校验 document reset 次数、SceneLayer 数、真实选择数和两次高亮替换后的图元数。程序在语义校验失败时返回非零。

依赖为应用 Release 构建及 Qt Widgets；直接前台运行，不在 gdb 下计时：

```bash
cmake --build <RELEASE_BUILD_DIR> --target profile-layers --parallel 4
QT_FORCE_STDERR_LOGGING=1 QT_QPA_FONTDIR=C:/Windows/Fonts \
  <RELEASE_BUILD_DIR>/tests/profile/profile-layers.exe
```

## 2026-12-10 Release 结果

环境：本机 Qt 5.15.18 静态 Release、MinGW GCC 8.1.0。连续三次结果：

| 阶段 | 调用/规模 | 第 1 次 ms | 第 2 次 ms | 第 3 次 ms |
| --- | ---: | ---: | ---: | ---: |
| Layer Visible 关闭+开启 | 200 命令 / 1000 图元 | 164.741 | 169.282 | 166.995 |
| Layer 重排 | 100 命令 / 1000 图元 | 82.997 | 82.383 | 83.293 |
| 全量真实选择 | 1000 图元 | 49.821 | 48.731 | 49.403 |
| AssistLayer 连续替换两次 | 每次 1000 分析图元 | 8.956 | 8.962 | 9.342 |
| AssistLayer 清理 | 1000 → 0 | 1.241 | 1.263 | 1.255 |

三次均满足：`document_resets=0`、`scene_layers=100`、`selected=1000`，两次高亮均为 1000 项，清理后为 0；仿真修订和编译修订均不增加。最终代码再次运行所得五阶段耗时依次为 165.832、81.667、49.667、9.335、1.273 ms，计数与不变量保持一致。

## 热点与冗余审查

- 显隐和重排当前都经过一次 Scene 全图元可见性/选择性刷新：200 次显隐命令约检查 20 万图元，100 次重排约检查 10 万图元。重排不需要重新解释 Layer Locked/Selectable，这是已记录的候选冗余；本功能只建立正确语义和基线，不顺带进行性能优化。
- 真实选择约 49 ms，高于其它单阶段。选择过程会反复触发 Scene 选择同步，但当前数据只证明端到端热点，未单独归因到某个回调，不据此修改生产代码。
- AssistLayer 替换没有叠加旧图元，第二次替换仍恰好 1000 项；清理约 1.25 ms，无容器重建、无分析图元泄漏。
- LayerPanel 使用 LayerId 增量复用 TreeItem；专项测试在同一行连续切换状态并复用原指针，覆盖此前全量 `clear()` 导致的删除重入崩溃。

后续若优化显隐/重排，应另建性能计划，使用本场景比较命令数、实际图元访问数、选择状态与绘制结果，不以 inclusive 阶段时间相加。

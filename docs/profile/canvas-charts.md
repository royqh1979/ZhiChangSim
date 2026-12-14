# 画布 Chart 与 Flow Run 图例 Profile

日期：2026-12-11。环境：Windows、MinGW GCC 8.1、Qt 5.15.18 静态 Release；直接前台运行，不在调试器中计时。

## 工具与固定负载

工具为 `tests/profile/CanvasChartProfile.cpp`，目标 `profile-canvas-charts`：

```bash
export PATH="/d/qt/mingw64/bin:/d/qt/qt5-static-64/bin:$PATH"
cmake --build /r/build-qdynamic-simulator-qt5-release --target profile-canvas-charts --parallel 4
QT_FORCE_STDERR_LOGGING=1 QT_QPA_FONTDIR=C:/Windows/Fonts \
  /r/build-qdynamic-simulator-qt5-release/tests/profile/profile-canvas-charts.exe 10 200 100
```

程序在系统 QTemporaryDir 中生成并载入 200 个真实 `.qdsrun`，每个 Run 有 101 个样本，随后通过 MainWindow 的独立 Canvas Chart 动作创建 10 张真实画布 Chart。总计 2000 个 Run 勾选框、10 个 QGraphicsProxyWidget；每张图初始显示全部 200 条序列。退出时自动清理临时目录。

输出为 CSV：操作、次数、总毫秒、每次微秒、全局 new/new[] 次数与字节、序列重建数、图例条目数、代理数、独立缩放手柄数和校验和。分配计数包含 Qt Charts/Widgets，不能当作 self-time。

各阶段：

- `create_charts`：连续创建 10 张图，记录全部已有图是否被重复重建。
- `toggle_one`：取消第一张图的一个 Run，断言第一张图重建一次、第二张图零重建。
- `reflow_one`：改变第一张图宽度，断言两张图都零曲线重建。
- `resize_one`：通过八向缩放最终命令同时改变第一张图尺寸和中心，记录单图重建与撤销恢复。
- `rename_run`：重命名一个 Run，10 张活动图各重建一次。
- `view_restore`：切到空 View 后返回，恢复 10 张图及其会话。
- `style_points_one`：只把第一张图切换为 Points，记录全场景序列重建范围。
- `type_causes_strip_one`：只把第一张图切换为 Causes Strip，记录全场景序列重建范围。

## 基线证据

首轮未去除新增图重复刷新时：

| 操作 | 总 ms | 每次 μs | 分配次数 | 分配字节 | 曲线重建 |
| --- | ---: | ---: | ---: | ---: | ---: |
| create_charts | 2704.725 | 270472.540 | 11692188 | 529021888 | 110 |
| toggle_one | 4632.617 | 4632616.900 | 3721606 | 131526784 | 1 |
| reflow_one | 20.565 | 20564.600 | 43933 | 988480 | 0 |
| rename_run | 494.593 | 494592.600 | 1381702 | 63833248 | 10 |
| view_restore | 196.523 | 196522.500 | 1164043 | 51013664 | 10 |

创建 10 张图的 110 次重建来自：每次 Document added 都刷新所有已有 Chart，Canvas Chart 动作随后又显式刷新一次，即 `2 × (1 + ... + 10)`。这是确定的重复工作，不是计时猜测。单图勾选首轮还包含创建阶段留下的延迟析构；后续测量在阶段间显式排空 DeferredDelete，不把前阶段清理成本归入切换。

## 去除重复刷新后的五轮结果

| 轮次 | create ms / 重建 | toggle ms / 重建 | reflow ms / 重建 | rename ms / 重建 | view restore ms / 重建 |
| --- | --- | --- | --- | --- | --- |
| 1 | 298.296 / 10 | 53.526 / 1 | 9.412 / 0 | 478.572 / 10 | 189.629 / 10 |
| 2 | 370.865 / 10 | 53.654 / 1 | 9.284 / 0 | 488.617 / 10 | 214.427 / 10 |
| 3 | 322.389 / 10 | 318.731 / 1 | 9.370 / 0 | 533.278 / 10 | 190.700 / 10 |
| 4 | 622.653 / 10 | 53.703 / 1 | 9.498 / 0 | 482.599 / 10 | 215.898 / 10 |
| 5 | 265.526 / 10 | 53.243 / 1 | 8.996 / 0 | 491.876 / 10 | 202.876 / 10 |

第 3、4 轮之间及第 4、5 轮之间各有 2 秒冷却。第 3 轮单图切换和第 4 轮创建出现系统负载尖峰，全部保留，不选择性平均。各操作校验和分别为 10200100、10200101；图例条目始终 2000，代理始终 10。

分配在稳定轮次一致：

| 操作 | 分配次数 | 分配字节 | 中位总 ms |
| --- | ---: | ---: | ---: |
| create_charts | 1176684 | 51605432 | 322.389 |
| toggle_one | 116039 | 5409568 | 53.654 |
| reflow_one | 43617 | 920584 | 9.370 |
| rename_run | 1381700 | 64083408 | 491.876 |
| view_restore | 1164043 | 51013664 | 202.876 |

创建阶段从确定的 110 次降为 10 次重建；中位总耗时相对首轮基线低约 88.1%，但该比例同时受系统负载影响，主要验收依据是消除 100 次无关图重建及分配数量级下降。新增图不再刷新旧图已有正式 UI 断言。

## 独立创建入口修正后复测

Graph 恢复为分析结果入口、Canvas Chart 拆为独立动作后，按同一负载复测一轮：创建 265.225 ms / 1176688 次分配 / 10 次重建，单图勾选 51.937 ms / 1 次重建，Flow 重排 8.856 ms / 0 次重建，Run 改名 479.952 ms / 10 次重建，View 恢复 192.405 ms / 10 次重建。图例仍为 2000 项、代理仍为 10 个，校验和不变；入口修正没有引入新的重复重建路径。

## 设置与双类型修订后的冗余证据

新增 Chart Settings、Causes Strip 和样式后，同一负载复测一轮：创建 343.375 ms / 10 次重建，单图勾选 95.943 ms / 1 次，Flow 10.553 ms / 0 次，Run 改名 896.797 ms / 10 次，View 恢复 265.409 ms / 10 次。Graph 与 CausesStripWidget 都常驻使分配基数较此前上升，不能与早期轮次只按墙钟直接比较。

单图切 Points 为 990.089 ms / 11 次重建，单图切 Causes Strip 为 2916.052 ms / 11 次重建。调用路径显示：Scene 对目标 Chart 的 `setDefinition()` 重建一次，MainWindow 又对全部 10 图执行 `setRunSelection()`；同时 CanvasChartWidget 每次刷新 Graph 和 Causes Strip，未显示类型也重建。这里的 11 次和双类型路径是确定证据，尚未据此修改生产代码或把本轮结果称为最终性能验收。

用户批准限定修正后，单图设置只刷新目标 Item，隐藏 Graph/Causes Strip 页面不再随当前页重建。复测一轮的计数为：创建 10、单图勾选 1、Flow 0、Run 改名 10、View 恢复 10、Points 设置 1、Causes Strip 设置 1。对应 Points 分配从 2158847 降为 286279 次，Causes Strip 设置从 2948743 降为 328557 次；正式 UI 断言同时保证另一张图零重建。该轮系统负载较高，创建 1350.683 ms、勾选 317.897 ms、Run 改名 3197.019 ms，样式/类型设置仍分别为 1270.443/1431.391 ms，原始高耗时全部保留，不用早期低值替代；本轮验收依据是重建范围和分配数量级，而非宣称绝对耗时改善。

## 热点结论

- 当前创建、Run 改名和 View 恢复的主要成本是实际 Qt 图表序列、2000 个勾选框及代理创建，不是 Run 文件读取；这些阶段均零文件解析。
- 单图勾选只重建当前图，另一张图计数不变；宽度重排只执行布局，零序列重建。两条关键隔离语义由 profile 断言和 Qt Test 同时保证。
- Flow 重排约 9 ms、约 4.4 万次分配，仍有 Qt 布局/字体成本，但没有证据支持增加第二套虚拟图例或缓存。2000 个真实条目在当前负载可用。
- Run 改名和 View 恢复会重建活动图，符合当前实现；非活动 View 不在后台重绘。后续优化必须先取得更细 self-time 证据，不在本阶段顺带实施。

## 八向缩放与统一光标复审

同一 10 Chart × 200 Run 负载新增 resize_one：23.286 ms、128942 次分配、1 次序列重建，图例 2000 项和代理 10 个不变；undo 同时恢复尺寸和中心位置。该轮 Points 与 Causes Strip 设置仍各 1 次重建，创建/勾选/Flow 保持 10/1/0 次。八向命中、对边或对角固定、多选禁用及移动/复制/缩放光标由真实控件测试覆盖，未引入新的后台刷新路径。

## 独立子手柄重构复测

ChartItem 本体 shape 与手柄命中完全分离后，同一负载固定为 80 个 ChartResizeHandle 和 10 个 Proxy。创建 250.641 ms / 10 次重建，单图勾选 53.628 ms / 1 次，Flow 19.381 ms / 0 次，Run 改名 494.336 ms / 10 次，View 恢复 171.017 ms / 10 次。resize_one 为 23.778 ms / 128944 次分配 / 1 次重建，Points/Causes Strip 设置仍各 1 次重建；全部校验和不变。相比上一版主要结构收益是删除选择相关 shape 和 pending/hover 回退，不以本轮墙钟波动宣称额外性能优化。

## 时间范围与边距复审

Graph 空图改用当前 Simulation Settings，Run 图使用 Run 保存时间范围并集后，同一负载复测：创建 10 次、勾选 1 次、Flow 0 次、resize 1 次、样式/类型设置各 1 次重建，80 手柄与 10 Proxy 不变。resize_one 24.211 ms，校验和保持 10200100/10200101。Proxy 左/右/底部几何断言均为 4，空图 X 轴和缺失变量的 Run X 轴有专门回归。

## 创建工具与不透明背景复审

一次激活 AddChart、连续十次真实点击放置的 create_charts 为 213.463 ms，固定 10 个实际 Chart、10 Proxy、80 手柄、2000 图例项和 10 次序列重建；后续勾选/Flow/resize 仍为 1/0/1 次，校验和不变。预览仅属于 Scene，不计入 Document 或 profile 实际 Chart。正式测试覆盖连续创建、Select 退出、Loop 后工具顺序、不透明 Base 背景和菜单顺序。

## 空绑定创建与 Live 空刷新复审

创建语义改为始终空绑定后，profile 的 create_charts 只测空图创建，随后在非计时夹具阶段逐图显式设置 `stock1`，再执行原有 200 Run 操作。空图创建一轮为 47.715 ms、10 次重建、0 图例项，10 Proxy 和 80 手柄不变；夹具绑定后图例恢复 2000 项，后续 checksum 不变。

同轮首次测量发现 Run 改名和 View 恢复各 20 次重建：MainWindow 的命名 Run 刷新已经重建当前 Live 状态，随后 `setLiveRun(nullptr, true)` 又重复刷新。给相同 Run 指针和可见状态增加短路后，改名从 20 次/2489209 次分配降为 10 次/1426184 次，View 恢复从 20 次/2116585 次降为 10 次/1059547 次；对应墙钟为 801.851→521.647 ms 和 387.977→178.055 ms，仅作本轮记录，主要依据是确定计数。正式测试同时断言 Run 改名每张图只重建一次。toggle/reflow/resize/style/type 分别保持 1/0/1/1/1 次，最终 checksum 均为 10200100 或 10200101。

## 2026-12-12 共享 CanvasWidgetItem 复核

Slider Group 提取共享几何后，前台复测：create_charts 48.836 ms，toggle_one 59.816 ms，reflow_one 10.043 ms，rename_run 547.419 ms，view_restore 188.754 ms，resize_one 24.460 ms，style_points_one 241.360 ms，type_causes_strip_one 256.985 ms。重建计数保持 10/1/0/10/10/1/1/1，图例 2000 项、Proxy 10、手柄 80，checksum 不变。ChartItem 与 SliderGroupItem 共用外框、代理和八向手柄，没有平行 resize 路径。

## 2026-12-12 RunPresentation 与默认尺寸复核

前台运行同一 `profile-canvas-charts 10 200 100`：create_charts 176.239 ms，toggle_one 55.777 ms，reflow_one 9.894 ms，rename_run 528.775 ms，view_restore 186.636 ms，resize_one 25.627 ms，style_points_one 257.209 ms，type_causes_strip_one 267.556 ms。重建计数依次为 10/1/0/10/10/1/1/1，图例始终 2000 项，Proxy 10 个、手柄 80 个，checksum 保持 10200100/10200101。

MainWindow 和 CanvasChartWidget 的颜色副本已删除，图表统一查询 RunCatalogEntry 的 RunPresentation；没有新增第二套目录遍历或隐藏类型重建。缩小默认尺寸后 QStackedWidget 不再用 minimumSizeHint 撑出 body，Proxy 几何和 240×180 最小尺寸仍由正式测试验证。绝对耗时不与不同代码阶段直接归因比较，本轮以重建范围、对象数和校验和为验收依据。

## 2026-12-14 View 私有对象删除修正复核

本次只改变纯非模型选择是否进入删除偏好/模型删除提示，不改变 Chart 重建、序列或 Run 会话。前台 `profile-canvas-charts 10 200 100` 全部校验通过：create_charts 58.544 ms、toggle_one 59.454 ms、reflow_one 14.334 ms、rename_run 530.217 ms、view_restore 197.633 ms、resize_one 25.045 ms、style_points_one 247.229 ms、type_causes_strip_one 261.420 ms。重建计数保持 10/1/0/10/10/1/1/1，图例 2000、Proxy 10、手柄 80，checksum 保持 10200100/10200101；绝对耗时只作同场景记录，不据此宣称性能变化。

正式回归覆盖纯 Chart 在 Ask 偏好下不出现局部/全局删除对话框、Remove from View 删除定义、模型变量保留及 undo 恢复；右键菜单仍无 Delete from Model。

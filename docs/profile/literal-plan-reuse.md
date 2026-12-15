# 标量 Literal 输入与 Plan 复用 Profile

> 当前功能名称已统一为 Model Parameters。历史输出 `simulation_literal_*` 对应当前 `simulation_model_parameter_*`，`update_literal` 对应 `update_parameter`；本文保留历史记录原名。最新同场景结果见 [Model Parameters](model-parameters.md)。早期 revision 语义也已由 [Model Definition / Plan Revision](model-definition-revisions.md) 重构，本文旧计数仅作历史记录。

## 场景与不变量

使用 Windows、MinGW GCC 8.1.0、Qt 5.15.18 静态 Release，直接运行：

```bash
cmake --build <RELEASE_BUILD_DIR> --target profile-simulation profile-editor --parallel
<RELEASE_BUILD_DIR>/tests/profile/profile-simulation.exe 1000
<RELEASE_BUILD_DIR>/tests/profile/profile-editor.exe 1000
```

核心模型包含 `start_value=2`、`rate=3/4` 两个无维度普通标量 Literal，Stock 初值引用 `start_value`，Flow 引用 `rate`，Euler 运行 2 步。完整路径每轮执行 XML 副本、完整编译和 Run，共 1000 轮；复用路径只编译一次，每轮建立新值表和独立 Run。两路径必须得到相同 checksum=9000，并分别输出实际完整编译次数。

编辑器 profile 在真实 MainWindow 中先选中 Literal 再进入 Lock，通过 DocumentController 公共路径执行 1000 次数值更新，并保持画布 Slider 参与刷新；另执行 1000 次 Lock/Unlock 切换。数值更新必须保持 compilationRevision 不变，最终公式值正确；Lock 切换不得创建模型命令或改变既有 Run。

## 基线与首轮结果

| 操作 | 基线总耗时 | 首轮实现总耗时 | 归一化结果 |
| --- | ---: | ---: | ---: |
| simulation_literal_full_cycle，1000 次 | 281.141 ms | 271.385 ms | 281.141 / 271.385 μs/次；编译 1000 次 |
| simulation_literal_reused_cycle，1000 次 | — | 10.3388 ms | 10.3388 μs/次；编译 1 次 |

复用路径相对基线减少约 96.3% 的总耗时，相对同轮完整路径减少约 96.2%。完整路径自身约 3.5% 的差异只作为环境波动，不作为优化结论。两路径 checksum 均为 9000。

该轮多个未修改场景同步出现约数倍耗时增长，说明存在明显系统负载；这些轮次不用于判断其它函数或积分路径的收益/回退。复用收益有直接编译调用次数（1000→1）和分阶段测量支持，不只依据墙钟时间。

## 编辑器结果

两轮完整 `profile-editor 1000` 均通过全部场景和综合校验：

| 操作 | 第一轮总耗时 | 第二轮总耗时 | 两轮归一化 |
| --- | ---: | ---: | ---: |
| scalar_literal_slider_updates，1000 次 | 758.156 ms | 780.700 ms | 758.156 / 780.700 μs/次 |
| editing_lock_toggles，1000 次 | 81.2194 ms | 83.0008 ms | 81.2194 / 83.0008 μs/次 |

两轮 Slider 的 compilationRevision 增量均为 0。范围/步长设置、数值写回和 Lock 切换均保持模型语义；重复切换从 Locked 开始，1000 次后仍为 Locked。其它 UI 场景在该机不同时段有明显整体负载差异，不与历史不同负载数据直接比较。

## 最终核心复测

在相同较低负载环境下连续两轮结果如下：

| 操作 | 第一轮总耗时 | 第二轮总耗时 | 两轮归一化 |
| --- | ---: | ---: | ---: |
| simulation_literal_full_cycle，1000 次 | 44.2946 ms | 44.7486 ms | 44.2946 / 44.7486 μs/次；编译 1000 次 |
| simulation_literal_reused_cycle，1000 次 | 1.9533 ms | 2.0262 ms | 1.9533 / 2.0262 μs/次；编译 1 次 |

同轮复用分别减少约 95.6% 和 95.5% 的总耗时，与较早高负载轮次约 96% 的比例一致。两轮 checksum 均为 9000，完整编译次数均从 1000 降为 1。较早基线、首轮和最终轮次全部保留，不选择性删除高负载数据。

## Constants 表格、画布 Slider 与 Simulation range

同一 `profile-editor 1000` 增加真实 MainWindow 场景：Slider 当前值更新 1000 次、Range 编辑 1000 次、模型面板选择 1000 次及 Stock 诊断 1000 次。全部通过综合校验，编译修订增量均为 0。

| 操作 | 总耗时 | 每次耗时 |
| --- | ---: | ---: |
| scalar_literal_slider_updates | 1547.13 ms | 1547.13 μs |
| scalar_literal_range_edits | 1459.29 ms | 1459.29 μs |
| model_panel_selection | 877.212 ms | 877.212 μs |
| stock_diagnostic_compile | 452.563 ms | 452.563 μs |

这些数值用于发现表格重建、范围通知和画布代理创建异常，不作为积分性能门槛。Range 的 QDS/MDL 往返、非法值、undo/redo、reset 和只读行为由单元与集成测试验证。

## Diagram 通知分类与 Range 职责复核（历史）

最终两轮 `profile-editor 1000` 均验证 `scalar_literal_diagram_updates=0` 和编译修订不增加。数值更新、Range 编辑的原始结果如下：

| 操作 | 第一轮 | 第二轮 |
| --- | ---: | ---: |
| scalar_literal_slider_updates | 1584.01 ms | 277.759 ms |
| scalar_literal_range_edits | 1542.11 ms | 259.675 ms |
| scalar_literal_diagram_updates | 0 次 | 0 次 |
| scalar_literal_compilation_revisions | 0 次 | 0 次 |

第一轮系统负载较高，第二轮多个未修改场景同步大幅缩短，不据此计算优化比例。调用次数直接证明纯 Literal/Range 更新没有进入 Scene 的 diagramUpdated 刷新路径。无显式 Range 的变量由公式编辑器确认生成 Range 后才显示 Slider；wfinv 真实鼠标测试同时验证手柄移动和 min/max 不变。

## 当前通知语义与夹具修复复测

实时仿真增加画布 Literal 当前数值行后，上述“Literal 更新零 diagramUpdated”不再是有效目标。当前不变量拆分为：1000 次数值更新产生 1000 次 `scalar_literal_diagram_updates`，1000 次 Range 编辑产生 0 次 `scalar_literal_range_diagram_updates`，两者编译修订增量均为 0。模型面板选择保留 Workbench，不再把最后一次树选择当作分析变量。

同时修复三处过期 profile 夹具：诊断列表从 `issuesDock` 内获取，避免误取 Layer 列表；普通 Connector 的 `lineStyleChecksum` 按当前 SolidLine 校验为 1000；ModelPanel 选择循环前显式设置 Workbench=output，并验证 1000 次选择后不变。

前台 `profile-editor 1000` 完整通过：数值更新 584.976 ms、Range 编辑 528.791 ms、ModelPanel 选择 9.3628 ms、Stock 诊断 70.1306 ms；两项 diagram 计数为 1000/0，编译修订为 0。该轮同时通过全部既有综合校验，未放宽其它断言。

## 2026-12-12 Range 自动维护复核与异常轮次

`Document::setEquation()` 复用刚设置的 Formula AST 判断 Literal 和维护 Range，只增加常量次分类与一次 ID 查找，不重新解析公式或遍历文档；MDL 导入在恢复后复用已解析公式。一次 `profile-editor 1000` 被执行环境切到后台，完整功能校验返回 0，`scalar_literal_diagram_updates=1000`、`scalar_literal_range_diagram_updates=0`、编译修订增量为 0，但该轮计时不采用。随后前台重跑时窗口失去响应且无完整 CSV 输出，已终止，不记为通过，也不引用任何耗时。本批因此没有新的有效完整前台 editor profile 计时；上述后台轮次只作为通知和编译次数的辅助证据。


## 2026-12-13 Constants Dock 移除后的夹具修复

`d6f20a8` 移除 Constants Dock 后，`profile-editor` 仍查找已不存在的 `constantValue` NumericSpinBox，并在 Literal 场景返回 72。修复不恢复旧 Dock，也不新增平行控件：场景先选中 Literal 再 Lock，保留真实画布 Slider，通过当前 `DocumentController::setScalarLiteralValue()` 公共路径执行原有 1000 次数值更新。Range、通知次数、编译修订和 Lock 综合断言保持不变。

前台 `profile-editor 10` 和 `profile-editor 100` 均完整通过全部场景；随后标准前台 `profile-editor 1000` 完整通过。标准轮次的相关结果为：

| 操作 | 总耗时 | 每次耗时 / 校验 |
| --- | ---: | ---: |
| scalar_literal_slider_updates，1000 次 | 406.466 ms | 406.466 μs |
| scalar_literal_range_edits，1000 次 | 386.729 ms | 386.729 μs |
| editing_lock_toggles，1000 次 | 288.801 ms | 288.801 μs |
| scalar_literal_diagram_updates | — | 1000 次 |
| scalar_literal_range_diagram_updates | — | 0 次 |
| scalar_literal_compilation_revisions | — | 0 次 |

本次只修复测量夹具，没有修改生产代码。上述耗时用于记录修复后的同场景结果，不与已移除 NumericSpinBox 路径的历史耗时计算收益。

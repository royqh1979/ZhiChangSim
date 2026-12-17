# Lookup 命名备选表 Profile

日期：2026-12-17。环境：Windows、MinGW GCC 8.1、Qt 5.15.18 静态 Release；直接前台运行，不在调试器中计时。基线为阶段 B 提交 `214e591`，当前工作区在相同 Release 构建目录增量构建。

## 1. 命令与负载

```bash
export PATH="/d/qt/mingw64/bin:/d/qt/qt5-static-64/bin:$PATH"
cmake --build /r/build-qdynamic-simulator-qt5-release --target profile-lookup-state -j 4
/r/build-qdynamic-simulator-qt5-release/tests/profile/profile-lookup-state.exe 1000 1000
```

保留既有 Lookup/Time/State 对照。新增 `single_*` 与 `alternatives_*` 使用同一默认 High 表、1000 个实际步、同一原始 Data 和派生公式；后者仅多保存 Base/Middle 两张未选择表。每轮 1000 Run：

- `*_prepare` 只执行 `prepareSimulationLookupValues` 并读取固定默认表，检验选择解析成本。
- `*_derived_run` 每次重新准备 LookupValues，再执行含普通 Lookup 调用和派生 Data 的完整 Run，检验 Run DataInitializer 与选择解析的总成本。

## 2. 基线与当前原始结果

| 场景 | baseline-A 总 ms | current-B 总 ms | current-C 总 ms | 分配/字节（每轮） |
| --- | ---: | ---: | ---: | ---: |
| lookup_definition | 14.575200 | 8.339800 | 5.378400 | 79 / 2608 |
| lookup_formula | 178.606500 | 72.490600 | 80.439700 | 91 / 6328 |
| time_formula | 89.187500 | 33.571500 | 27.353500 | 92 / 6360 |
| state_reference | 66.564000 | 20.368600 | 19.746800 | 92 / 6360 |
| lookup Run | 977.559500 | 502.958600 | 490.097000 | 3000 / 256000 |
| time Run | 911.115300 | 456.571200 | 457.776300 | 3000 / 256000 |
| state_read Run | 1103.437100 | 571.232200 | 539.408500 | 3000 / 328000 |

既有 checksum 全部一致，分配次数和字节不变。未修改的 Time/State 场景在两轮间同样波动，Lookup Run 的墙钟差异不作优化或回退归因。

| 新场景 | current-B 总 ms | current-C 总 ms | checksum | 分配/字节（每轮） |
| --- | ---: | ---: | ---: | --- |
| single_prepare | 0.430400 | 0.558900 | 10 | 2000 / 32000 |
| alternatives_prepare | 0.471700 | 0.421700 | 10 | 2000 / 32000 |
| single_derived_run | 569.011500 | 607.727900 | 20 | 25000 / 2272000 |
| alternatives_derived_run | 605.006000 | 609.533400 | 20 | 25000 / 2272000 |

## 3. 热点与结论

- 单表和三备选表的选择解析均为每 Run 2 次分配、32 字节；未选择表不进入 SimulationLookupValues，也不增加运行期 Lookup 调用工作。
- 两种完整 Run 均为每 Run 25 次分配、2272 字节，checksum 和样本数相同。备选表数量不改变 DataInitializer 分配或积分结果。
- 两轮 prepare 的 single/alternatives 大小关系反转，完整 Run 的相对差异也不稳定；最终轮次所有场景相对早先轮次又整体大幅变化。因此不根据这些墙钟宣称性能收益或回退。
- 当前实现消除的是 Document 中平行单表权威，而不是增加每步分派；Plan、LookupLayout 和运行期固定下标保持不变。后续 Lookup Model Parameter/Live 仍须复测选择解析、DataInitializer 和完整重算。

## 4. 最终验证

- `example-generator` 已重新生成正式示例；`lookup-demand.qds` 含 Base/High 两组表且默认 Base 的数值结果不变，全部 13 个示例打开、运行和 QDS 往返通过。
- Release `all-test-targets`、`all-profile-targets` 构建成功，完整 CTest 60/60 通过。
- Debug `all-test-targets` 构建成功，完整 CTest 60/60 通过。首次复测因新 shell 未设置 Debug Qt DLL 的 `PATH`，全部进程在启动前以 `0xc0000135` 退出；按标准环境修正后得到上述结果，未修改生产代码或测试规避。
- 最终自审将默认表替换收敛为 `LookupAlternatives::withDefaultDefinition` 单一值操作，保留类型切换丢弃确认、编辑器/复制/删除撤销和重复嵌套 QDS 拒绝回归。没有实现 Lookup Model Parameter、Live 下拉、LookupShock 或分类实验。

## 5. Lookup Model Parameter 与定义/设置 UI（第 1 步）

同一 Release 环境扩展 `profile-editor`，固定三张备选表，执行 100 次 Definition Editor 构造、Current choice 切换/提交，以及 100 次 Model Parameters 页 load/apply。命令：

```bash
export QT_QPA_PLATFORM=windows QT_QPA_FONTDIR=C:/Windows/Fonts QT_FORCE_STDERR_LOGGING=1
/r/build-qdynamic-simulator-qt5-release/tests/profile/profile-editor.exe 100
```

| 操作 | current-B 总 ms | current-B μs/次 | current-C 总 ms | current-C μs/次 | 结构计数 |
| --- | ---: | ---: | ---: | ---: | --- |
| lookup_alternative_editor_choices | 1890.45 | 18904.5 | 1841.75 | 18417.5 | 100 次，Plan/definition 增量均为 0 |
| lookup_parameter_settings_applies | 29.7383 | 297.383 | 29.0485 | 290.485 | 100 次，Plan/definition 增量均为 0 |
| lookup_parameter_settings_controls | — | — | — | — | 两轮均为 100，即每次 load 后恰好 1 个 ComboBox |

- 编辑器 self-time 只含 Lookup 对话框构造、切换和 Accept，不把同一循环中的 Data/Macro 对话框算入；既有 MacroEditor 重复 Accept 的 revision 行为不属于本功能，也不纳入 Lookup 不变量。
- 初次小规模 Profile 发现重复 load 后遗留多个 ComboBox。修复为 clear 前显式移除旧单元格编辑器，并在正式 Qt Test 中保留重复 load 后控件数仍为 1 的断言。
- 两轮墙钟接近但不据此宣称优化；有效结论是重复控件已消除、选择只推进运行输入而不推进双 revision，且设置页没有重复模型写入。

第 1 步最终验证：Release `all-test-targets`/`all-profile-targets` 构建及 CTest 60/60 通过；Debug `all-test-targets` 构建及 CTest 60/60 通过。`lookup-demand.qds` 已声明 Lookup Model Parameter，Base/High 普通 Run 与全部示例 QDS 往返通过。未实现 Parameter Panel、Live 下拉、Run Apply/Compare 或分类实验，未自动提交。

## 6. 混合 Parameter Panel 与 Live（第 2 步）

同一 Release 环境执行两轮：

```bash
export QT_QPA_PLATFORM=windows QT_QPA_FONTDIR=C:/Windows/Fonts QT_FORCE_STDERR_LOGGING=1
/r/build-qdynamic-simulator-qt5-release/tests/profile/profile-slider-groups.exe 10 20 100
/r/build-qdynamic-simulator-qt5-release/tests/profile/profile-live-simulation.exe 30 2000
```

面板固定为 10 个实例、每实例 10 个数值参数和 10 个 Lookup 参数。两轮均保持 200 个逻辑控件、100 个 Slider、100 个 ComboBox、80 个缩放手柄和完整 QDS 绑定。100 次数值更新与 100 次 Lookup 更新分别只刷新 1000 个目标实例，非目标刷新均为 0，Plan revision 不变。

| 操作 | 第一轮总 ms / μs/次 | 第二轮总 ms / μs/次 | 分配（每轮两种更新相同） |
| --- | ---: | ---: | --- |
| create_panels | 492.469 / 49246.950 | 465.902 / 46590.240 | 57657 / 57659 |
| update_parameter | 47.989 / 479.893 | 28.747 / 287.465 | 6610，172240 字节 |
| update_lookup | 47.587 / 475.869 | 46.632 / 466.319 | 17320，555360 字节 |
| resize_one | 1.182 / 1182.000 | 1.020 / 1019.800 | 无面板或成员重建 |
| view_restore | 280.209 / 280209.400 | 235.808 / 235807.800 | 恢复 200 个目标类型控件 |
| qds_roundtrip | 533.462 / 533461.800 | 487.066 / 487065.600 | 绑定 checksum 200 |

最终真实下拉鼠标回归发现拖动过滤误覆盖 ComboBox 弹出子视图；修正后同场景复测：create_panels 505.304 ms、55657 次分配，update_parameter 31.260 ms、update_lookup 49.212 ms，view_restore 257.486 ms，qds_roundtrip 438.346 ms。两类更新仍分别为 1000/0 目标/非目标刷新，分配 6610/17320，所有控件数、Proxy/手柄数和 checksum 不变。创建/恢复分配较前两轮下降，与不再给 100 个弹出容器的拖动过滤建立无效事件处理相符，不作为独立性能优化宣称。

Lookup 更新分配高于数值更新，因为每个目标 ComboBox 在 Document 通知后重建两个命名项；没有证据表明非目标面板或 Worker 被重复刷新，本阶段不增加长期选项缓存或虚拟控件。代理计数为 110，其中 10 个是面板 Proxy，另外 100 个对应 ComboBox 的 Qt 弹出容器；不以旧纯 Slider 场景的 10 作为混合场景预期。

Live 新模型同时让普通公式和派生 Data 依赖 Base=2/High=3 的选择。两轮及最终交互修正后复测的 `lookup_choice_controller` 均为 30 次启动、30 次发布、31 次 Data 准备、1 次编译、1 次外部分析、0 次文件读取，checksum 均为 16024008；最终轮总 79.454 ms、每次 2.648 ms、P95 3.155 ms。第一轮总 56.947 ms、每次 1.898 ms、P95 2.289 ms；第二轮总 81.862 ms、每次 2.729 ms、P95 3.404 ms。未修改的 Literal 对照第二轮也整体变慢，因此不把墙钟差异归因于 Lookup；有效结论是每次实际选择都建立自己的派生 Data，Plan 和外部分析保持不变。

示例验收另外发现并修复了含 NOISE SEED 的 QDS 在恢复模型 UID 顺序变化后，Parameter Panel 仍保留原始 parameter 数字引用的问题；现统一经 UidMap 映射，并有独立 IO 回归和真实 MainWindow 混合控件验收。多 View IO 套件额外连续 5 轮通过，避免恢复顺序碰巧不变造成假阳性。

第 2 步最终门禁：Release `all-test-targets`/`all-profile-targets` 构建成功，Windows CTest 60/60，两轮通过耗时 170.58 秒和最终测试代码复测 165.65 秒；Debug `all-test-targets` 构建成功，Windows CTest 60/60，通过耗时 131.62 秒。Debug offscreen 首轮为 59/60，唯一失败是新增真实 ComboBox 弹出列表鼠标选择；同一 Debug 可执行文件在 Windows 插件下专项及全量均通过，未跳过场景或改用信号模拟。翻译 862 finished、0 unfinished。未实现 Run Apply/Compare、LookupShock 或分类实验，未自动提交。


## 7. Run 选择持久化、Apply 与 Compare Parameters（第 3 步）

固定 Release 场景执行两轮 `profile-run-catalog 200 1000`，并执行一轮标准 `profile-editor 100`。每个 `.qdsrun` 除 1001 个标量/数组样本外还保存一条 Lookup choice；混合 Apply 使用 100 个数值参数与 20 个 Lookup 参数，Compare 使用 Values A/B 两个 Current Run。

| 操作 | 第一轮总 ms / μs/次 | 第二轮总 ms / μs/次 | 结构计数 |
| --- | ---: | ---: | --- |
| apply_values | 1991.972 / 1991.972 | 1958.093 / 1958.093 | 每轮 120 个实际变化、1000 次求值通知、0 次定义通知 |
| apply_noop | 41.996 / 41.996 | 42.077 / 42.077 | 0 新命令/通知，候选匹配仍需执行 |
| compare_parameters | 250.727 / 250.727 | 244.843 / 244.843 | 1000 reset，120 行×4 列，编译 1，文件读取 0 |

两轮 Apply 分配均为 812010 次、29848944 字节，no-op 为 10010 次、4128944 字节；Compare 的全局 new/new[] 计数均为 10 次、944 字节，checksum 12005。该分配计数不包含 Qt 内部所有 `malloc`，只用于同工具同场景复核，不能解释为整个 Compare 的总分配。Compare 在 reset 时按当前 Document 构造 120 行并解析两个 Run 的单元格，paint 不重新扫描 Document；没有读取 Lookup 文件、复制完整备选表集合或生成 Difference。

`.qdsrun` 初始 200 文件总计 5245800 字节，载入后 choiceKey、样本和数组校验完整。`profile-editor 100` 的 `runs_compare_bind` 为 0.1696 ms，Compare 绑定和结果界面完整通过。非标准 `profile-editor 2` 在结果窗口/Compare 标记之前触发既有小计数 QVector 越界；Debug 插桩确认尚未进入本功能路径，临时标记已移除，标准 100 次负载通过，不在本功能中顺手修改该夹具。该夹具问题随后按第 8 节单独修复。

第 3 步最终门禁：Release `all-test-targets`/`all-profile-targets` 构建成功，Windows CTest 60/60，通过耗时 102.96 秒；Debug `all-test-targets` 构建成功，Windows CTest 60/60，通过耗时 80.03 秒。翻译 867 finished、0 unfinished。未实现 LookupShock 或分类实验，未自动提交。

## 8. Editor Profile 小计数夹具修复

`profile-editor 2` 的越界根因是 Comment 场景固定读取 `ids[5]`，而命令行契约允许 count 最小为 2，小计数主模型不保证含 Comment。现从实际生成元素中查找 Comment；只有主模型没有 Comment 时才补充一个独立 Comment 夹具。标准大负载仍使用原有主模型元素，QDS 往返断言改为比较加载文档与保存源文档的实际元素总数，不再用固定下标和元素数量公式隐式假定夹具形状。

修复后 Release 和 Debug 的 `profile-editor 2` 均完整执行全部场景并正常返回，覆盖 1000 次 Comment 编辑、结果窗口和 Compare Parameters；Release 标准 `profile-editor 100` 也完整通过，`comment_content_edit=1000`、`runs_compare_bind=100`，其余综合校验保持有效。小计数只用于功能回归，不引用其墙钟作为性能结论；本次未修改生产代码。最终 Release `all-test-targets`/`all-profile-targets` 构建及 CTest 60/60 通过（113.54 秒），Debug `all-test-targets` 构建及 CTest 60/60 通过（76.28 秒）。

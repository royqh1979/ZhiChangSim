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

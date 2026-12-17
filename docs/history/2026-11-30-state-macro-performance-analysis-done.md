# 状态宏与直接 INTEG 性能差异分析计划

创建时间：2026-11-30 23:30:20 +0800

分支：`perf/state-macro-analysis`。

## 1. 目标与范围

仅分析 `VSMOOTH(input,2)` 与 `INTEG((input-output)/2,input)` 在现有 `profile-integrated-state 100 1000 16` 中约 18%～34% 的运行差异。不得修改生产代码，不预设“展开一定慢”或“分配一定是根因”。

保持数值结果、采样时点、展开变量语义、历史记录、Euler/RK4、数组布局、错误和取消行为不变。分析结果应区分：

- 展开后必然增加的变量求值；
- 可以归因的数组分配/复制；
- Stock/INTEG 状态推进与阶段复制；
- 仅由测量工具或测试辅助产生的成本。

## 2. 固定基线

环境为 Windows 11、MinGW GCC 8.1.0、Qt 5.15.18、Release。普通 Release 三轮均值：

| 场景 | 直接 INTEG ns/元素步 | 状态宏 ns/元素步 | 变化 |
| --- | ---: | ---: | ---: |
| 标量 Euler | 381.599 | 451.685 | +18.4% |
| 16 元素 Euler | 717.936 | 960.676 | +33.8% |
| 标量 RK4 | 1331.749 | 1592.862 | +19.6% |
| 16 元素 RK4 | 2873.605 | 3847.931 | +33.9% |

每侧 checksum 一致。标量每 100 Run 的分配为直接 101100/401100（Euler/RK4），宏 101600/401600；数组分别为 3605000/14405000 和 3906100/15606100。

## 3. 方法

1. 复跑普通 Release，保留原始轮次和 checksum，确认基线稳定。
2. 在独立构建目录启用 `QDS_PROFILE_SIMULATION_TIMING`，给现有 IntegratedStateProfile 增加分阶段输出，比较 Setup、Initialization、Evaluation、Rates、History、Advance 的 cycles；不把 inclusive 子阶段相加。
3. 在另一独立 `-O3 -g -pg` 构建中运行标量/数组过滤场景，读取 gprof 的 self-time 和调用次数，重点检查数组发布、ArrayData、公式求值、状态复制和名称/ID 查找。
4. 对照展开后的变量数、每阶段公式数、数组输出分配数和 Run 历史记录，解释各阶段差异。必要时增加只位于测试/profile 的计数器，不修改生产路径。
5. 记录哪些差异属于当前语义必需工作，哪些属于可另行设计的冗余；只给修改建议，不实施优化。

## 4. 验收与收尾

- 普通 Release 至少三轮稳定结果，分阶段和插桩证据能解释主要差异，而非只列总耗时。
- 形成 `docs/profile/state-macro-performance-analysis.md`，包含原始数据、根因、未证实项及按优先级排序的建议。
- 更新本计划的实际过程与结论；不标记为优化完成，不自动提交、合并或推送。
- 删除本任务专用临时构建、插桩和结果目录，保留标准 Release/Debug 构建目录与正式文档。

## 5. 实际结果与结论

- IntegratedStateProfile 已增加分阶段 cycles 输出、场景/数组过滤和 `smooth_manual` 对照；没有修改生产代码。
- 普通 Release 同批三轮中，宏相对直接 INTEG 的增幅为标量 Euler +23.1%、16 元素 Euler +35.1%、标量 RK4 +19.8%、16 元素 RK4 +34.9%。宏与手工展开只差 -1.1%～+1.8%，checksum 完全一致。
- gprof 证明每阶段每元素恰好增加三次公式求值，Euler 数组每步增加三个 ArrayValue 构造，RK4 每四个阶段对应增加 12 个。标量没有同类数组分配增长。
- 稳定分阶段数据表明：Evaluation 是主要增量，Rates 因额外 time 引用小幅增长，RK4 Advance 因更大的全局阶段区增长。History 小于 0.6 cycles/元素步，不是主要因素，已纠正此前“历史记录是主要原因”的初步推测。
- 全量插桩曾出现全场景同步和个别场景独立慢化，未机械平均；改为逐场景三轮隔离采集。异常轮次保留在正式分析说明中。
- 最终报告为 `docs/profile/state-macro-performance-analysis.md`，包含三轮原始值、分阶段数据、调用次数和后续设计建议。本轮不实施优化，不自动提交、合并或推送。

# Monte Carlo 分布计算实施计划

创建时间：2026-12-12 13:18:04（Asia/Shanghai）

## 背景与决定

用户重新评估全参数网格的价值：如果只是执行 Cartesian 并展示巨大 Run 表或全部曲线，价值有限。记录结论为：网格只在实时仿真发现兴趣区域后，用于一维/二维指标曲线、热图、行为分类和边界分析；点击局部 Case 回到 Live，不优先做全参数网格 UI。拉丁方属于分布计算而非网格寻优。

下一项改为 Monte Carlo 分布计算，复用已完成的执行器，不实现自动优化。用户最初明确默认总样本数 10000 并要求进度条；看到 N=10000 的实测性能后，复审决定将默认值调整为 50000。

## 目标与范围

在 `feature/monte-carlo-analysis` 完成一个垂直功能：

- 每个常量独立 Fixed 或指定随机分布，所有参数共享 N=50000 个样本行，共 N 个 Run；种子自动产生且不在界面显示。设计复审取消基准 Run：单点对照没有统计意义，模型含随机函数时单次实现不能作为参考。
- 复用 Plan、取消和 generation；在 UI 线程同步循环，每个 Run 后更新标准模态 QProgressDialog 并处理事件，不新增 Worker/QThread；取消不发布部分结果。
- 新增独立分布投影：最终值均值/样本标准差/标准误/极值/P05/P25/P50/P75/P95、直方图、箱线图，以及随时间的均值和分位数带。
- 模态对话框包含全参数表、目标勾选、Start/Cancel、Summary/Histogram/Box plot/Time bands 和成功/失败诊断；目标切换不重跑。用户复审后决定打开期间保留完整 Case/Run，关闭时释放结果，轻量配置保留。
- Export... 由独立 I/O 层导出 Case 宽表、目标摘要和时间带三个 UTF-8 CSV，不导出完整 Case 时间序列；失败目标留空并覆盖写入，报告具体文件错误。
- 完整单元测试、真实 UI 测试、N=50000 profile、Release 后 Debug 全量回归。

详细权威规则见 `docs/design/monte-carlo-analysis.md`。

## 非目标

不做 LHS、模型内随机重复、Sobol、参数相关性、联合分布、网格 UI、优化、实验持久化、Case 自动命名 Run 或 Python 集成。

## 步骤与验收

1. 记录网格定位并定稿 Monte Carlo 设计。
2. 先写分布统计、进度和执行/UI 失败测试。
3. 实现独立分布投影、同步进度和模态对话框，复用现有执行器。
4. 验证取消、失败、reset、重复启动、销毁顺序和 RunCatalog/Live 隔离。
5. 前台 N=50000 profile 后执行 Release 后 Debug 全量回归，自审并停止等待用户审核。

未经明确授权不提交、合并或推送。

## 实施与验收记录

- 完成 Core 分布描述、抽样、分布统计和时间带，复用既有执行器；Monte Carlo/LHS 不执行基准 Run，确定性模式语义不变。同步 UI 入口只通过返回值交付结果，Live 按既有规则抢占，不创建 Worker/QThread。
- 完成模态配置/结果对话框、逐参数全字段表、标准进度对话框、Summary/Histogram/Box plot/Time bands。默认 N 经复审由 10000 调整为 50000；打开期间保留完整 Case/Run，关闭时通过结果代数忽略迟到结果并释放数据，轻量配置保留。
- 完成独立 I/O 的三类 CSV 导出，执行配置随结果冻结；覆盖 Unicode、逗号、双引号、换行、失败空值、覆盖和打开失败。直方图误用未排序首尾值的问题由真实随机 UI 测试定位，改为使用统计极值并保留回归断言。
- Core 15/15、I/O 导出 4/4、Monte Carlo UI 9/9、同步 Live 抢占专项通过；翻译 687 条全部 finished。测试覆盖 N=1、同值、全部 Case 失败、非法配置、多目标、重复 Start、取消/reset/关闭和 Controller 销毁。
- Release profile 使用 `profile-experiment 3 100 2 2 10000` 和 `1 100 2 2 50000`，记录矩阵、Case、摘要、分布聚合、通知数、checksum 和结果序列规模。N=50000 总执行 inclusive 约 5.31 秒，分布聚合约 2.49 秒；用户知悉成本后保留默认值和完整结果表示，不做流式优化。插桩开关已恢复 OFF。
- 最终 Release 全量为 49/51：`editor-commands` 与 `editor-sensitivity-dialog` 中既有 Windows 剪贴板断言因 `OpenClipboard` COM 错误失败；新增实验、I/O、Monte Carlo、图标、菜单和翻译检查全部通过。单独复跑剪贴板场景仍失败，未修改无关测试或强制静态 Qt 使用 offscreen。
- 最终 Debug 全量 51/51 通过。当前仍有 Release 环境验收阻塞，未提交、未合并、未推送，保留工作区等待用户审核。

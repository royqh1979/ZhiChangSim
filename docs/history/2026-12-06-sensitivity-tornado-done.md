# 敏感度分析与龙卷风图实施计划

创建时间：2026-12-06 16:42:18 +0800

## 目标与范围

实现 Sensitive2All 风格的单目标全 Scalar Literal 扰动和水平龙卷风图。首版仅 Mean absolute deviation，独立扰动、Range 截断、排序、取消和不可变结果；不实现 Payoff、联合扰动、数组目标或普通历史 Run 混入。

## 方法

1. 固化 Core 指标、输入输出、错误/NA 和时间轴不变量。
2. 实现同步 Core 执行器及独立 test-sensitivity。
3. 复用 SimulationController 的 Plan 缓存和 Worker 生命周期，增加敏感度请求/结果通道，不复制线程框架。
4. 实现非模态 Qt Charts 对话框、工具栏入口、取消及销毁测试。
5. 建立 profile-sensitivity，前台 Release 测量，Release 后 Debug 全量回归，自审后停止等待审核。

## 验收边界

- `1+2N` 次独立 Run、相同 Plan、无 Document 写入、无 named-run 污染。
- 零值、负数、Range、排序、NA、失败、取消、过期回调和销毁顺序均有验证。
- 图表方向、实际扰动输入和指标可核对；无结果/失败不显示虚假柱状图。
- 核心与 UI 数值语义不因性能处理改变；不设置超出当前需求的极限性能门槛。
- 未经用户明确批准不提交、合并或推送。

## 设计修订：多目标与表格龙卷风图

- 使用 Ctrl+左键切换画布多选。分析前对话框列出所有选中的 ModelElement，排除 Comment/Cloud/Connector；可分析项默认勾选，不支持项禁用并说明原因。
- 结果内通过目标下拉框查看不同对象；所有目标共享一次基准和每个 Literal 的两次扰动，Run 数保持 `1+2N`，不得随目标数重复运行。
- 显示协议扩展为 Mean absolute differences、Sum of squares error、Difference in variance、Average Value（时间加权平均 Payoff 百分比）和 Final value（FINAL TIME Payoff 百分比）。同一批 Run 保存全部指标，切换不重跑。
- 龙卷风图改为表格内 QStyledItemDelegate 直接绘制，不使用 Qt Charts。Copy report 提供 HTML 表格和 TAB 纯文本供 Word 粘贴。
- Payoff 的零基准分母明确报错；前三种指标非负，Payoff 保留符号，排序统一使用两方向绝对值的均值。
- 明确区分 sampleCount 与 Literal 数/Run 数。确定性模型无需随机重复；含随机性时使用共同批次种子覆盖基准和扰动 Run，不修改 Document，也不增加 Monte Carlo 负载。
- 用户提供 Vensim PLE 对 WFINV Inventory 的实测参考，time to adjust workforce=3：lower/upper=2.7/3.3；MAD=11.1832/11.0941，SSE=16557.6/16370.6，DIV=-702.374/776.743，AV=6.07258%/-6.02419%，FV=10%/-10%。该结果直接证明 DIV 必须保留符号，设计中的绝对值定义已修正；FV 也为百分比方向提供直接基准。
- 补充 Workforce/Productivity=1 实测：lower/upper=0.9/1.1；MAD=15.4015/12.6013，SSE=24469.1/16380.2，DIV=96.1634/-71.15，AV/FV=11.1111%/-9.09091%。该反向影响目标验证 Payoff 符号必须由实际结果计算，不能由扰动方向猜测。
- 补充 Workforce/time to adjust workforce=3 实测：lower/upper=2.7/3.3；MAD=0.148515/0.148515，SSE=25.0242/21.9845，DIV=-0.18414/0.176191，AV=0.107143%/-0.107143%，FV=0/0。AV 非零而 FV 为零，证明积分平均和最终值必须独立计算。
- 补充 Production/time to adjust workforce=3：MAD=0.148515/0.148515，SSE=25.0242/21.9845，DIV=-0.18414/0.176191，AV=0.107143%/-0.107143%，FV=2.66454e-13%/-9.27036e-12%。极小非零 FV 不得因显示格式被强制归零。
- 上述修订先写入 docs/design/sensitivity.md；后续实现以修订后的协议为准，不保留旧单目标/图表平行设计。
- 公式验证先使用用户实际模型建立 tests/data/wfinv-sensitive.mdl；原 wfinv.mdl 的目标生产结构、TIME STEP 和库存修正不同，不能混用。该输入对齐后 MAD/SSE/DIV/FV 已基本匹配。
- AV 经算术平均、逐时百分比、梯形和矩形积分对照，确认其精确定义为全部保存样本的算术平均值百分比，而非时间加权积分。实现和当前设计据此修正。
- 动态参考改用 SDXorg 固定快照中的 Teacup 官方示例，以解析冷却序列覆盖持续变化的 Stock/Flow/公式变量。Rabbit 帮助模型出生率与死亡率恰好平衡，不作为动态验证。
- 补充 Teacup/Room Temperature=70 的 Vensim PLE 实测：lower/upper=63/77；MAD=4.78845/4.78845，SSE=6314.97/6314.97，DIV=106.169/-99.621，AV=-4.57119%/4.57119%，FV=-8.83331%/8.83331%。用于验证动态 Stock 的 AV/FV 符号反转。首次 RK4 对照出现约 0.2%–0.4% 差异，恢复原模型默认 Euler 后五项全部通过；独立 RK4 解析验证继续保留。
- 补充 Teacup/Characteristic Time=10 实测：lower/upper=9/11；MAD=3.01923/2.85639，SSE=2443.22/2148.42，DIV=2.47115/-10.17，AV=-2.88224%/2.72678%，FV=-2.04379%/2.26638%。与 Room Temperature 一起覆盖同目标不同参数的符号和幅值差异。
- 结果呈现修订为每个 Literal 一行：左侧显示名称、基准值和单位，中间上下显示扰动方向及实际输入，右侧绘制红/蓝等高双条并直接标注实际指标；移除七列数字和独立 Score 列。排序仍使用 score，报告继续保留可复制的完整文本数值。

## 完成记录

- 已实现多目标共享 Run、五种指标、目标选择和表格龙卷风图；Copy report 同时提供 HTML 和 TAB 文本。
- 结果区使用名称/基准值/单位、两个实际扰动输入和红蓝双条；仅 Tornado 列拉伸。异号围绕中央零轴，同正不预留负轴，同负不预留正轴，短条文字放在条外。入口使用独立 sensitivity 图标。
- Teacup 端到端回归覆盖 MDL 打开、画布选择、Worker 和表格，修复了 QDS 副本 EntityId 错绑；公开仿真接口的最终 nameKey 迁移见同日 `simulation-namekey-api` 计划。
- Core 黄金参考、真实窗口交互、取消/reset/销毁、HTML/TAB 剪贴板和三种条形布局均通过。Release 与 Debug 各 34/34 通过；profile 见 `docs/profile/sensitivity.md`。
- 尚未提交、合并或推送，等待用户审核。

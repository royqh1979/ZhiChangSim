# 敏感性分析与龙卷风图设计

Lookup 分类情景对照及每分析外部数据共享见已评审的 [Lookup 参数设计](lookup-parameters.md) 和 [分析数据生命周期设计](analysis-data-lifecycle.md)；数值 Literal 扰动按本文协议实现，Lookup 分类扩展已按本文 3.1、4.1 和 5.1 节实施，Release、Debug 全量 CTest 均为 60/60。

## 1. 范围与参考

实现 Sensitive2All 风格的、多目标可选的全 Scalar Literal 敏感性分析。以当前 Document 和当前字面量为基准，逐个独立扰动普通标量 Literal，比较用户选中的模型元素受到的影响。

参考官方 [Sensitivity Testing](https://vensim.com/documentation/sensitivity2all.html) 与 [Results tornado graph](https://vensim.com/documentation/sensitivity2all_tornado.html)。显示选项包括 Mean absolute differences、Sum of squares error、Difference in variance、Average Value（Payoff percentage integrated）和 Final value（Payoff percentage at FINAL TIME）。不实现多变量联合扰动。

## 2. 画布选择和分析目标

- Ctrl+左键点击在画布中切换元素的选中状态，保留其它已选元素；普通点击仍单选。拖动、框选、连接创建和内联编辑行为不变。
- Sensitivity to all 的入口以当前全部选中元素为输入。Comment、Cloud、Connector/Arrow 不进入目标列表；其余选中的 ModelElement 全部列出，而不是只保留当前 Workbench Variable。
- 开始分析前显示目标选择对话框。每个可分析目标默认勾选；没有标量时间序列、类型不支持或其它无法分析的项目以禁用复选框和原因说明呈现，不能勾选。
- 至少一个可分析目标被勾选后才能启动。用户取消目标选择时不编译、不运行。
- 分析结果包含目标下拉框，切换目标只改变当前结果视图，不重新编译或运行。当前目标与结果显示顺序不得因切换而混淆。

首版可分析目标为具有标量输出的 Stock、Variable 和 Flow。Lookup 没有独立数值序列；Data 和数组目标暂列禁用并显示原因，不通过空结果伪装支持。

## 3. 扰动协议

设字面量基准值为 `x`：

- 非零：`lower=x*0.9`、`upper=x*1.1`；包括负数，因此 lower/upper 按扰动方向命名，不承诺数值大小关系。
- 零：使用 `-0.1` 和 `+0.1`。
- 已保存 Simulation range 同时截断两个扰动输入到 `[minimum,maximum]`；不扩展范围，不交换方向。实际输入随结果保存，供 tooltip、表格和测试核查。
- 每个字面量独立执行 lower/upper 两次 Run，其它字面量保持请求基准值。
- **全部选中目标共享同一批 Run**：一次基准加每个字面量两次，合计 `1+2N`，与目标数量无关。不得为每个目标重复执行相同扰动。
- 所有 Run 使用同一个不可变 SimulationPlan、相同设置和独立状态。扰动不修改 Document，不写普通 named-run 历史，不使旧 Run 失效。

### 3.1 Lookup 分类情景扰动

每个独立 Lookup Model Parameter 以本次请求的 Current choice 为基准，保持其它数值/Lookup 输入不变，逐一执行每个非基准备选表。choiceKey 是执行和结果身份，displayName 只用于命名；不能把备选表映射成 lower/upper、数值索引或连续插值。

设数值参数数为 N，第 i 个 Lookup 参数的备选表数为 Aᵢ，则全部目标共享：

```text
1 + 2N + Σ(Aᵢ - 1)
```

次 Run。只有一个备选表的 Lookup 没有非基准 Run，仍可发布零影响、零情景的结果行并明确显示无其它备选表。普通公式和派生 Data 在每个情景 Run 使用同一 choice，外部分析数据不重复读取，随机批次种子与数值扰动一致。取消不发布部分结果，失败继续沿用目标隔离协议。

## 4. 显示指标

对目标序列，基准为 `B(t)`，某方向扰动为 `P(t)`，单次 Run 的保存样本数为 `sampleCount`。样本数由实际时间轴和 SAVEPER 决定，与扰动 Run 次数无关。所有 Run 的时间轴必须与基准完全一致；不一致、空序列、数组、NA 或非有限输入明确记录错误，不跳过样本。

无随机性的模型使用确定性扰动，不增加 Monte Carlo 或重复采样。含随机性的模型使用一个共同批次种子覆盖基准和全部扰动 Run，隔离字面量影响；该种子不改变 Document，也不增加 Run 数。Runner 的批次种子覆盖入口只用于本次分析，普通 Run 的固定/时钟种子规则不变。

五种指标分别为：

1. **Mean absolute differences between base run and +/-10%**

   ```text
   D = sum_t abs(P(t)-B(t)) / sampleCount
   ```

2. **Sum of squares error between base run and +/-10%**

   ```text
   D = sum_t (P(t)-B(t))^2
   ```

3. **Difference in variance between base run and +/-10%**

   使用总体方差 `var(X)=sum_t(X(t)-mean(X))^2/sampleCount`：

   ```text
   D = var(P)-var(B)
   ```

4. **Average Value（Payoff percentage integrated）**

   使用全部保存样本的算术平均值；该行为由 WFINV 的 Vensim PLE 实测结果逐项确认，不使用梯形积分或时间加权平均。设分别为 `A(P)` 和 `A(B)`：

   ```text
   D = (A(P)-A(B)) / abs(A(B)) * 100%
   ```

5. **Final value（Payoff percentage at FINAL TIME）**

   ```text
   D = (P(final)-B(final)) / abs(B(final)) * 100%
   ```

Payoff 的基准平均分母或最终值为零时明确报告 `undefined-sensitivity-percentage`，不猜测替代分母。所有指标必须有限。

每个方向的排序贡献使用指标绝对值：

```text
score(p,metric) = (abs(D(p,lower,metric)) + abs(D(p,upper,metric))) / 2
```

MAD 和 SSE 非负；DIV 与两个 Payoff 指标保留实际增减符号。同一批 Run 计算并保存五种指标，切换显示选项不重新运行。

结果按当前指标 score 降序；同分依次使用本地化不区分大小写名称、精确名称和 nameKey 保证稳定次序。公开结果只保存目标和 Literal 的 nameKey/displayName，不暴露 Plan EntityId；结果发布后不可变，Document 销毁不影响结果。

### 4.1 Lookup 情景指标、排序与结果类型

每个非基准备选表分别使用同一基准 Run 计算五种既有指标，数值公式、NA/非有限和零分母规则不变。Lookup 使用独立结果类型，不复用数值 `SensitivityBar` 的 baseInput/lowerInput/upperInput：

```text
SensitivityChoiceBar
├─ nameKey / displayName
├─ baseChoiceKey / baseChoiceDisplayName
└─ scenarios：有序非基准备选表
   ├─ choiceKey / displayName
   └─ values[五种指标]
```

Lookup 在当前指标下的 score 是其所有非基准情景指标绝对值的**最大值**，不是数值 lower/upper 的平均值。数值行与 Lookup 行按各自 score 合并降序排列，同分仍按显示名/nameKey 稳定排序。无情景 Lookup 的 score 为 0。单个情景的实际指标保留符号，不用选择名称或声明顺序推测影响方向。

### 4.2 Vensim 实测参考

使用仓库中的 `tests/data/wfinv-sensitive.mdl` 模型，目标 Inventory，字面量 time to adjust workforce=3 month，lower/upper 输入为 2.7/3.3。用户提供 Vensim PLE 实测结果如下，作为正式黄金参考；测试必须对齐模型原有积分方法和步长，不能用自建期望掩盖协议偏差。

| 指标 | lower=2.7 | upper=3.3 |
| --- | ---: | ---: |
| MAD | 11.1832 | 11.0941 |
| SSE | 16557.6 | 16370.6 |
| DIV | -702.374 | 776.743 |
| AV | 6.07258% | -6.02419% |
| FV | 10% | -10% |

同一模型的第二个参考目标为 Workforce，字面量 Productivity=1，lower/upper 输入为 0.9/1.1：

| 指标 | lower=0.9 | upper=1.1 |
| --- | ---: | ---: |
| MAD | 15.4015 | 12.6013 |
| SSE | 24469.1 | 16380.2 |
| DIV | 96.1634 | -71.15 |
| AV | 11.1111% | -9.09091% |
| FV | 11.1111% | -9.09091% |

该组反向影响场景用于验证百分比的符号不能由 lower/upper 方向直接决定，也不能仅按偏差绝对值展示实际指标。

第三个参考仍使用 Workforce，但扰动 time to adjust workforce=3，lower/upper 输入为 2.7/3.3：

| 指标 | lower=2.7 | upper=3.3 |
| --- | ---: | ---: |
| MAD | 0.148515 | 0.148515 |
| SSE | 25.0242 | 21.9845 |
| DIV | -0.18414 | 0.176191 |
| AV | 0.107143% | -0.107143% |
| FV | 0 | 0 |

这组结果要求 AV 与 FV 分开计算，不能用最终值代替时间加权平均；同时保留小百分比和精确零 FV 作为精度门禁。

第四个参考使用 Production，扰动 time to adjust workforce=3，lower/upper 输入为 2.7/3.3：

| 指标 | lower=2.7 | upper=3.3 |
| --- | ---: | ---: |
| MAD | 0.148515 | 0.148515 |
| SSE | 25.0242 | 21.9845 |
| DIV | -0.18414 | 0.176191 |
| AV | 0.107143% | -0.107143% |
| FV | 2.66454e-13% | -9.27036e-12% |

该组与上一组的 MAD/SSE/DIV/AV 相同，但 FV 为接近零的非零值。实现不得因数值很小而强制归零，报告使用可验证的科学计数法。

### 4.3 持续动态的解析参考

除趋稳的 WFINV 外，使用固定 SDXorg 快照中的官方 Teacup 示例。`Characteristic Time=10`，`Teacup Temperature=INTEG(-Heat Loss to Room,180)`，`Heat Loss to Room=(Teacup Temperature-Room Temperature)/Characteristic Time`，另加公式变量 `output=2*Teacup Temperature`。

使用 RK4、0–30、步长/保存间隔 0.125，以 `T(t)=70+110*exp(-t/τ)` 和 `Heat Loss=110/τ*exp(-t/τ)` 独立生成全部样本，再计算五种指标。lower/upper 的 τ 为 9/11。Stock、公式变量和 Flow 在整个时间范围持续变化，AV 与 FV 不同，且可直接核对动态序列而不只检查趋稳点。该场景不替代 Vensim 实测参考。

Rabbit 帮助模型中的 birth rate=0.125、average lifetime=8 恰好平衡，故不选作本项动态验证。

Teacup 另有 Vensim PLE 实测参考：目标 Teacup Temperature，Room Temperature=70，lower/upper 输入为 63/77：

| 指标 | lower=63 | upper=77 |
| --- | ---: | ---: |
| MAD | 4.78845 | 4.78845 |
| SSE | 6314.97 | 6314.97 |
| DIV | 106.169 | -99.621 |
| AV | -4.57119% | 4.57119% |
| FV | -8.83331% | 8.83331% |

该场景用于验证动态 Stock 上 AV/FV 的符号反转，并与解析冷却序列交叉核对。

同一 Teacup 目标对 Characteristic Time=10 的实测参考为，lower/upper 输入 9/11：

| 指标 | lower=9 | upper=11 |
| --- | ---: | ---: |
| MAD | 3.01923 | 2.85639 |
| SSE | 2443.22 | 2148.42 |
| DIV | 2.47115 | -10.17 |
| AV | -2.88224% | 2.72678% |
| FV | -2.04379% | 2.26638% |

这组与 Room Temperature 的符号关系不同，用于验证同一目标上不同 Literal 的方向和大小必须完全来自实际 Run，不能依赖名称或固定模式。

## 5. 结果表格与报告

- 不使用 Qt Charts 绘制龙卷风图。结果表格以参考输出组织，每个 Literal 只占一行，不将两个输入、两个方向指标和 score 拆成七列数字。
- 每个 Literal 行包含三列：名称、基准值和可选单位；`-(lower input)` 与 `+(upper input)` 上下排列的扰动标签；占据主要宽度的双条形。名称和输入列按内容确定宽度，仅 Tornado 列随窗口拉伸。score 仅用于排序，不作为额外数字列展示。
- Tornado 列由 QStyledItemDelegate 直接绘制上下两个等高条形，lower 使用红色、upper 使用蓝色，实际指标值优先标注在条形内；条形短于文字时，将文字放在条外，避免裁切或不可读。只有两个方向的实际结果异号时才使用中央零轴双向布局；同号结果仍分别显示两个方向，但正数统一从左边界向右、负数统一从右边界向左，并按当前目标全表最大绝对值确定长度。MAD/SSE 因此从左边界绘制，DIV/Payoff 按实际符号选择布局，Payoff 数值带 `%`。零值仍以文字显示，数值和排序不依赖像素宽度。
- 当前目标通过结果内下拉框选择，当前显示指标通过 Display 下拉框选择；二者切换均不重新运行。
- 工具栏入口使用独立的双向龙卷风条图标，不复用 Causes Strip 图标。
- 零影响字面量仍列出。空候选、取消、无可用目标和失败均有明确文本状态，不显示虚假条形。
- 单目标运行/数值失败记录在该目标上，其它已完成目标仍可查看；全局取消不发布部分结果。
- Copy report 提供当前目标和指标对应的 HTML 表格及 TAB 分隔纯文本，可直接粘贴到 Word。报告包含全部排序后的文字数值；视觉条形不是数值的唯一载体。系统剪贴板失败按环境错误处理，不伪造成功。

### 5.1 Lookup 单参数多情景行与报告

每个 Lookup 参数占一行，名称区域标明 **Base: choice displayName**；扰动标签和条形区域按备选表声明顺序为每个非基准情景设置一条等高结果带，直接显示 choice displayName 和实际指标。行高随情景数增长，不把多情景压成 lower/upper 两条，也不显示虚构数值输入、最小值或最大值。

数值行继续使用红色 lower/蓝色 upper；Lookup 情景使用按情景位置选择的区分色，但颜色不承担身份，choice displayName 和 choiceKey tooltip 始终保留。零影响和无其它备选表均显示明确文本。排序只使用 4.1 节的最大绝对 score，绘制宽度按当前目标全表最大绝对指标归一化。

Copy report 对数值行保持既有列，对 Lookup 行输出 Parameter、Base choice、Alternative、Metric value 和 Score；HTML/TAB 均逐情景一行，不能只报告最大情景或丢失其它选择。目标/指标切换不重跑。

## 6. Core 与异步边界

- Core 提供同步多目标 `evaluateSensitivity()`，输入为 Plan、目标 nameKey 列表、以 nameKey 为键的基准字面量值表和 Range 表，以及协作式取消回调；不依赖 Widget、QObject 或 Document 写通道。
- SimulationController 复用既有 Plan 缓存、当前字面量快照、QThread、原子取消和 generation。Worker 只读取同一个不可变请求。
- 画布选中项属于源 Document，而编译 Plan 属于 QDS 运行副本，两者 EntityId 不能混用。Controller 只将选中元素转换为 nameKey；Core 通过 Plan 的公开名称元数据和 Run 的 nameKey 查询查找目标、读取序列和区分结果，不再将目标映射回 Plan EntityId。缺失映射明确报错，不静默分析其它元素；重复选中同一目标仍由 Core 按 nameKey 去重。EntityId 仅保留在 Literal 扰动值、Range 和 Runner 已有的内部执行结构中。
- 敏感性与普通 Run 共享 busy/lock 边界，运行中不能再次启动普通 Run 或敏感性；Cancel/reset/关闭使用同一停止协议。过期回调不得修改新会话，扰动 Run 不进入 namedRuns，也不自动弹出普通结果 Dock。
- 编译失败沿用源 Document 诊断映射；运行失败保留可读原因和目标/字面量身份。取消不是成功。

## 7. 验证与 profile

- 单元测试覆盖非零/负数/零值、Range 截断、五种指标、排序和同分、Payoff 零分母、失败、取消、空候选、数组拒绝和结果独立性。
- 多目标验证共享 `1+2N` 次 Run、结果内切换不重跑、失败目标隔离及目标顺序稳定。
- 集成测试覆盖 Ctrl 多选、目标勾选/禁用、画布启动、Worker 完成、取消、再次启动、文档修改、reset 和不同销毁顺序；普通 named Runs 数量不变。
- 验证同一编译 Plan 的复用，不为扰动重编译；使用解析/独立 Run 参考核对数值。
- 报告测试同时检查 HTML、纯文本和当前目标/指标；真实 Windows 覆盖复制操作，offscreen 不伪造系统剪贴板结果。
- `profile-sensitivity <iterations> <steps> <literalCount> <targetCount>` 记录总耗时、每次迭代、实际 Run 数、排序结果和 checksum；目标增加不得增加 Run 数。前台运行 Release，再执行 Release 后 Debug 全量回归。

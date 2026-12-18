# 性能 Profile 索引

所有仿真与界面 profile 使用 Release 可执行文件直接运行，不在调试器中计时。NSIS 构建 profile 由 `scripts/msys/build-static.sh --clean` 输出分阶段耗时，7z 解包链接检查使用 `python scripts/docs/check_documentation.py <PACKAGE_ROOT>`，结果见 [MinGW 静态 NSIS 与离线文档](mingw-static-build.md)。构建 `all-profile-targets`，在源码根目录执行：

```bash
cmake --build <RELEASE_BUILD_DIR> --target all-profile-targets --parallel
<RELEASE_BUILD_DIR>/tests/profile/profile-core.exe 10000
<RELEASE_BUILD_DIR>/tests/profile/profile-examples.exe 20
<RELEASE_BUILD_DIR>/tests/profile/profile-editor.exe 1000
<RELEASE_BUILD_DIR>/tests/profile/profile-editor.exe 2
<RELEASE_BUILD_DIR>/tests/profile/profile-document-editor.exe 100
<RELEASE_BUILD_DIR>/tests/profile/profile-ai-schemas.exe 1000
<RELEASE_BUILD_DIR>/tests/profile/profile-ai-help.exe 1000
<RELEASE_BUILD_DIR>/tests/profile/profile-ai-editing.exe 50
<RELEASE_BUILD_DIR>/tests/profile/profile-ai-simulation.exe 50
<RELEASE_BUILD_DIR>/tests/profile/profile-ai-monte-carlo.exe 200
<RELEASE_BUILD_DIR>/tests/profile/profile-ai-sensitivity.exe 20
<RELEASE_BUILD_DIR>/tests/profile/profile-diagram-render.exe 20
<RELEASE_BUILD_DIR>/tests/profile/profile-icons.exe
<RELEASE_BUILD_DIR>/tests/profile/profile-loop-identifiers.exe 500
<RELEASE_BUILD_DIR>/tests/profile/profile-layers.exe
<RELEASE_BUILD_DIR>/tests/profile/profile-connector-annotations.exe 500
<RELEASE_BUILD_DIR>/tests/profile/profile-route-context-menu.exe 100
<RELEASE_BUILD_DIR>/tests/profile/profile-consistency.exe 50
<RELEASE_BUILD_DIR>/tests/profile/profile-causal-analysis.exe 50
<RELEASE_BUILD_DIR>/tests/profile/profile-causal-graph.exe 20
<RELEASE_BUILD_DIR>/tests/profile/profile-recovery-layout.exe 100
<RELEASE_BUILD_DIR>/tests/profile/profile-views.exe 3
<RELEASE_BUILD_DIR>/tests/profile/profile-model-panel-integration.exe 100
<RELEASE_BUILD_DIR>/tests/profile/profile-run-catalog.exe 200 1000
<RELEASE_BUILD_DIR>/tests/profile/profile-canvas-charts.exe 10 200 100
<RELEASE_BUILD_DIR>/tests/profile/profile-live-simulation.exe 30 2000
<RELEASE_BUILD_DIR>/tests/profile/profile-slider-groups.exe 10 20 100
<RELEASE_BUILD_DIR>/tests/profile/profile-unit-analysis.exe 100
<RELEASE_BUILD_DIR>/tests/profile/profile-formula.exe 1000
<RELEASE_BUILD_DIR>/tests/profile/profile-simulation.exe 1000
<RELEASE_BUILD_DIR>/tests/profile/profile-assertions.exe 1000 1000
<RELEASE_BUILD_DIR>/tests/profile/profile-assertions-ui.exe 100
<RELEASE_BUILD_DIR>/tests/profile/profile-bidirectional-flow.exe 1000
<RELEASE_BUILD_DIR>/tests/profile/profile-interactive-simulation.exe 100
<RELEASE_BUILD_DIR>/tests/profile/profile-execution-state.exe 1000 1000
<RELEASE_BUILD_DIR>/tests/profile/profile-sensitivity.exe 10 1000 8 1
<RELEASE_BUILD_DIR>/tests/profile/profile-sensitivity.exe 10 1000 8 4
<RELEASE_BUILD_DIR>/tests/profile/profile-experiment.exe 5 1000 8 4
<RELEASE_BUILD_DIR>/tests/profile/profile-experiment.exe 1 100 2 2 50000
<RELEASE_BUILD_DIR>/tests/profile/profile-monte-carlo-model.exe 50000 <WFINV_MODEL_PATH>
<RELEASE_BUILD_DIR>/tests/profile/profile-monte-carlo-settings.exe 100 1000
<RELEASE_BUILD_DIR>/tests/profile/profile-delay.exe 100 1000 16
<RELEASE_BUILD_DIR>/tests/profile/profile-array.exe 100000 16
<RELEASE_BUILD_DIR>/tests/profile/profile-array.exe 100000 4
<RELEASE_BUILD_DIR>/tests/profile/profile-array-operations.exe 1000000 16
<RELEASE_BUILD_DIR>/tests/profile/profile-array-operations.exe 1000000 4
<RELEASE_BUILD_DIR>/tests/profile/profile-data.exe 10000
<RELEASE_BUILD_DIR>/tests/profile/profile-find-zero.exe 100 1000
<RELEASE_BUILD_DIR>/tests/profile/profile-depreciation.exe 100 1000
<RELEASE_BUILD_DIR>/tests/profile/profile-irr.exe 20 200
<RELEASE_BUILD_DIR>/tests/profile/profile-builtins.exe 1000000 16
<RELEASE_BUILD_DIR>/tests/profile/profile-builtins.exe 1000000 4
<RELEASE_BUILD_DIR>/tests/profile/profile-integrated-state.exe 100 1000 16
<RELEASE_BUILD_DIR>/tests/profile/profile-delay-batch.exe 100 1000 16
<RELEASE_BUILD_DIR>/tests/profile/profile-array-shift.exe 100 1000 16
<RELEASE_BUILD_DIR>/tests/profile/profile-output-parameters.exe 1000 1000
<RELEASE_BUILD_DIR>/tests/profile/profile-lookup-state.exe 1000 1000
<RELEASE_BUILD_DIR>/tests/profile/profile-mdl.exe 50
<RELEASE_BUILD_DIR>/tests/profile/random-samples.exe 20000 > random-samples.csv
python tests/profile/check_random_samples.py random-samples.csv
```

输出以 CSV 为主；MDL profile 另含模型元素数和 warning 数。`profile-editor` 的 count 最小为 2；小计数运行用于全场景功能冒烟，不作为大模型性能基线。核心 profile 覆盖创建、连接、ID/nameKey 查找、移动和删除；编辑器 profile 覆盖命令/Scene 创建、点击创建的跟随预览、放置/连线工具右键取消、连接、移动、撤销/重做、空格平移与窗口焦点状态重置、Cloud 轮廓与边界、贝塞尔原始路径裁剪与缓存、Run results 表格绑定与加载刷新、Qt Charts 大结果集绘制/缩放/PNG、空白 Flow 原子创建循环、Flow 双线路径、箭头、名称区域及中心边界几何、直角自动布线点属性、Connector 端点线型、ModelPanel 分类刷新、过滤与选择联动、公式/显示属性对话框、Comment 正文编辑、QDS 保存/打开、XMILE 导出/导入及 SIR 真实模型连续导入。生命周期场景覆盖真实 MainWindow 销毁、Controller/Scene 交替销毁顺序、选中连接线时文档重置和普通 Scene 中独立删除连接端点；`profile-editor 1000` 各执行 100 次。Lock/Slider 场景另执行 1000 次锁定切换、1000 次标量 Literal 更新和 1000 次 Simulation range 编辑，并验证编译修订不增加。

结果记录：

- [双语离线文档站点](user-documentation.md)：MkDocs 双语构建、23 页/79 文件、613 链接、离线浏览器与功能覆盖验收。
- [MinGW 静态 NSIS 与离线文档](mingw-static-build.md)：干净构建分阶段耗时、双语安装器、23 页站点、发行 README、Setup.exe 字节、99 文件 SHA-256 与解包 AI 验收。
- [主要功能示例](examples.md)：13 个正式 QDS 的真实打开、外部数据加载、编译、Run 次数、样本数和 checksum。
- [核心与编辑器架构基线](sfd-item-architecture.md)。
- [DocumentEditor 历史开关与文件生命周期](document-editor.md)。
- [AI 工具 Schema 注册表](ai-schemas.md)：28 工具、56 契约、资源读取计数、完整目录序列化与真实 MCP outputSchema 校验。
- [AI 领域 Help 索引与分页](ai-help.md)：16 主题、32 份资源、查询/分页吞吐、资源读取计数和驻留内容估算。
- [AI 编辑服务与 MCP 传输](ai-editing.md)。
- [AI 普通 Run 与结果查询](ai-simulation.md)。
- [AI Monte Carlo 分布与 Cases](ai-monte-carlo.md)。
- [AI Sensitivity 与模型解释](ai-sensitivity.md)。
- [AI 模型图 PNG/JPEG 渲染](ai-model-rendering.md)。
- [公式分析性能基线](formula-analysis.md)。
- [仿真设置与引擎性能](simulation.md)。
- [Simulation Assertions Core](simulation-assertions.md)：标量 Boundary/Conditional 的检查计数、Euler/RK4、违例中止与环境异常轮次。
- [多目标敏感性分析共享 Run](sensitivity.md)。
- [参数实验执行器](parameter-experiments.md)：Independent/Cartesian、Monte Carlo/LHS 的矩阵、Run、摘要和分阶段耗时。
- [标量 Literal 输入、Plan 复用与 Lock/Slider](literal-plan-reuse.md)。
- [Model Parameters 与 Plan/画布 Slider 面板](model-parameters.md)：三类固定输入的 Plan 复用、checksum 和多面板刷新计数。
- [Model Definition / Plan Revision](model-definition-revisions.md)：双 revision、Literal 值通知、普通积分与 Live latest-wins 的同场景基线和复核。
- [仿真执行结构与运行值重构](simulation-value-inputs.md)：Euler/RK4、数组、Lookup、宏、随机和状态函数积分主基线，以及 Plan 缓存和 Live 辅助计数。
- [分析数据生命周期](analysis-data-lifecycle.md)：每分析文件读取、changed/unchanged 快照准备、30 Run 共享外部分析数据及 Live 不变量。
- [Lookup 命名备选表与参数 UI](lookup-parameters.md)：单表/三备选表选择解析、派生 Data Run、分配，定义编辑器/Model Parameters 页，以及混合 Parameter Panel、Live choice、Run 持久化、混合 Apply 和 Compare Parameters 的控件、刷新、DataInitializer、revision 与外部读取不变量。
- [双向 Flow 箭头](bidirectional-flow.md)：Boundary minimum 驱动的单/双向几何、双端管线裁剪和刷新计数。
- [应用设置对话框](app-settings.md)。
- [About 对话框](about-dialog.md)：真实对话框构造、完整版本/Qt/链接校验计数及模态交互测试边界。
- [Model 定义编辑器](model-definition-editors.md)。
- [SVG 图标验证与性能](icons.md)。
- [CLD Loop Identifier 性能](cld-loop-identifiers.md)：500 个环标记的 Core 创建、Scene 同步、连续序号重排和全场景绘制。
- [Layer 与 AssistLayer 性能](layers.md)：100 Layer、1000 图元的显隐/重排/真实选择、1000 项分析投影替换与清理。
- [CLD Connector 标注性能](cld-connector-annotations.md)：500 条极性/Delay Connector 的 Core 创建、Scene 同步、标注刷新和全场景绘制。
- [布线右键菜单性能](route-context-menu.md)：100 次真实菜单打开/关闭及顶层、子菜单项数校验。
- [图-方程一致性检查性能](diagram-equation-consistency.md)：500 变量、750 依赖边和 500 Connector 的完整分析与诊断计数。
- [因果树、使用树与因果链性能](causal-analysis.md)：500 个分层变量、25 节点树和 BFS 最短链。
- [多 View 核心与 Scene 生命周期](views.md)：5 View、3000 投影、500 Connector 的切换、Duplicate、Delete/undo、QDS Workspace 和重复 Reset 审查。
- [Model 面板与 View 集成](model-panel-integration.md)：精确选择集合、Cloud 例外、无隐式 Connector、Add/Show/undo 与环境异常对照。
- [RunCatalog 与 qdsrun](run-catalog.md)：200 Run 的写盘、SHA-256 扫描、目录对账、200 行列表、单 Run 加载、外部变化 Refresh、Lookup choice、混合 Apply 和 Compare Parameters。
- [画布 Chart 与 Flow Run 图例](canvas-charts.md)：10 Chart、200 Run、2000 勾选项的创建、独立切换、Flow 重排、改名和 View 恢复；消除新增图重复重建。
- [交互式仿真画布](interactive-simulation-ui.md)：100 标量元素、200 次 Forward 的值投影、几何变化、真实 paint 和长期 ProxyWidget 审查。
- [实时仿真](live-simulation.md)：30 次串行/突发 Literal 输入、2001 样本 Live Run、活动 Chart 端到端延迟、latest-wins 发布计数和 Plan 复用。
- [画布 Parameter Panel](slider-groups.md)：10 面板×20 数值/Lookup 混合参数的创建、目标刷新、缩放、View 恢复和 QDS 往返。
- [会话恢复与布局性能](recovery-layout.md)：100 次真实打开、中心恢复和结果面板显隐检查。
- [单位分析性能](unit-analysis.md)：500 个带单位变量的完整检查、诊断计数和单位字符串缓存审查。
- [Loop 分析性能](loop-analysis.md)：500 元素的依赖分析、极性映射、Johnson 回路枚举、scope、结果截断及纯 Connector 的 Sketch 对照。
- [Loop 结果高亮与真实选择性能](loop-result-interaction.md)：500 节点、500 条分析边、缺失投影、覆盖层清理和整环选择。
- [Vensim MDL 导入性能](vensim-mdl.md)。
- [UI 对象生命周期性能与压力验证](object-lifetime.md)。
- [仿真计算热点审查](simulation-hotspots.md)。
- [共享执行状态与日志恢复](simulation-execution-state.md)：普通 Run 重构前后同场景基线、完整日志重放及第二阶段有界 Checkpoint 对照。
- [Delay 分场景热点分析](delay-hotspots.md)。
- [随机函数、统计分布与独立 SciPy 校验](random-functions.md)。
- [延迟、平滑、Fixed 与数组状态性能](delay-functions.md)。
- [Delay 输出/采样拆分性能回退分析](delay-task-split.md)。
- [QueueState 年龄分箱与查询性能](queue-state.md)。
- [DELAY CONVEYOR 连续 Level 与泄漏性能](conveyor.md)。
- [DELAY BATCH 单批次事件与守恒脉冲性能](delay-batch.md)。
- [SHIFT IF TRUE 可写数组移动与下标选择性能](array-shift.md)。
- [ArrayShift 前后 Stock/Flow 与 INTEG 对照](array-shift-integ-flow-comparison.md)。
- [数组堆句柄与元素访问性能](array-values.md)。
- [逻辑行主序与已移除 Canonical 对照](array-storage.md)。
- [ExecutionStack 固定存储性能](execution-stack.md)。
- [内置函数验证与 Profile](builtin-functions.md)。
- [公式节点与函数分派性能](function-dispatch.md)。
- [IntegratedState 验证与 Profile](integrated-state.md)。
- [输出参数与 DELAYP 性能验证](output-parameters.md)。
- [仿真固定状态 Slot 性能](state-slots.md)。
- [ValueArena 对照实验](value-arena.md)。
- [多公式宏性能验证](multi-equation-macros.md)。
- [带输出宏回退分析与输出位置映射](macro-output-overhead.md)。
- [宏引用角色重构性能记录](macro-reference-roles.md)。
- [宏静态展开正确性与性能记录](static-macro-expansion.md)。
- [宏数组参数直接赋值与 COW](macro-array-assignment.md)。
- [Euler 数组直接赋值耗时回退分析](euler-array-assignment-analysis.md)。
- [宏参数维度与 Assignment 修复](macro-argument-dimensions.md)。
- [字面宏展开与整体 Value 执行](literal-macro-expansion.md)。
- [展开公式别名优化](expanded-formula-optimizer.md)。
- [Constant Literal 源 AST 分类](constant-classification.md)。
- [时间输入与 XMILE/Vensim PULSE](time-functions.md)。
- [Lookup 操作与 WITH LOOKUP](lookup-operations.md)。
- [VECTOR ELM MAP 与 VECTOR LOOKUP](vector-map-lookup.md)。
- [VECTOR SELECT](vector-select.md)。
- [VECTOR SORT ORDER / RANK / REORDER](vector-order.md)。
- [INVERT MATRIX](invert-matrix.md)。
- [ALLOCATE BY PRIORITY](allocate-by-priority.md)。
- [ALLOCATE AVAILABLE](allocate-available.md)。
- [ALLOC P / MARKETP](alloc-p-marketp.md)。
- [DEMAND AT PRICE](demand-at-price.md)。
- [ACTIVE INITIAL](active-initial.md)。
- [依赖阶段与循环处理](dependency-phases.md)。
- [非 callback Lambda 清理对照](non-callback-lambda.md)。
- [简单 Vensim 函数与基础 INTEG 对照](simple-vensim-functions.md)。
- [NPV / NPVE 离散递推与基础 INTEG 对照](npv.md)。
- [NA 求值、广播与类型查询去重](na.md)。
- [Safe Division 标量回退专项分析](safe-division.md)。
- [Data 原始序列、派生编译与 GET DATA 查询](data.md)。
- [外部文本数据加载](external-data.md)：CSV/TAB/TXT 读取去重、取消开销、Run 零 I/O 和基础仿真对照。
- [SIMULTANEOUS 迭代任务组](simultaneous.md)：直接/间接环、Euler/RK4、迭代/求值/快照计数及普通模型对照。
- [FIND ZERO 向量求根](find-zero.md)：method 0/1、Broyden/残差/有限差分计数、向量批次和 RK4 快照。
- [DEPRECIATE 财期折旧](depreciation.md)：均匀/非均匀 schedule、财期滚动、RK 采样和分配对照。
- [INTERNAL RATE OF RETURN](irr.md)：财期历史、NPV 求根、NA 和 RK 缓存对照。
- [状态宏与直接 INTEG 性能差异分析](state-macro-performance-analysis.md)。

`profile-simulation` 在定义 `QDS_PROFILE_SIMULATION_TIMING` 时分别输出 Euler/RK4 的 Run、Initialization、Evaluation、Rates、History、Advance RDTSC 计数及 Advance 子阶段。`profile-delay` 和 `profile-integrated-state` 的前三个参数依次为运行次数、步数和数组元素数；后者可用第四个可选参数按场景名过滤，并在定义 `QDS_PROFILE_SIMULATION_TIMING` 时输出各执行阶段的 RDTSC 计数。输出编译/运行分阶段 CSV、状态数、checksum 和 C++ 分配计数。`profile-array` 的两个参数依次为求值迭代数和数组大小，分别覆盖身份读取、嵌套宏、广播、普通数组二元、单元素下标及逻辑行主序的异序二元；异序场景同时校验完整输出和分配数。`profile-array-operations` 使用相同参数，进一步测量 ArrayData 创建、句柄/variant 复制、可变访问和完整结果发布。

`random-samples` 输出 C++ 原始 MT uint32 及五种分布样本；`check_random_samples.py` 使用 NumPy `RandomState` 对照原始 MT，并以 SciPy CDF/KS 和 Poisson 卡方检验验证分布。Poisson 不使用仅适用于连续分布的 `scipy.stats.kstest` 直接判定。

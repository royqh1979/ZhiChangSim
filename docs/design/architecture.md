# 总体架构

## 当前结构

- `zhichangsim`：Qt Widgets 可执行程序，负责 SFD 画布、变量编辑和后续交互。
- `DocumentController` 与 `QUndoStack` 统一处理编辑命令，并通过 ChangeNotification 驱动 Scene 增量同步。
- `qds-core`（别名 `QDS::Core`）：独立于 UI 的核心静态库，承载稳定 ID、变量、连接、图形布局和后续仿真能力；可以使用 QtCore，容器优先采用合适的 Qt 容器。
- `qds-io`（别名 `QDS::IO`）：QtCore I/O 静态库，负责标准 XMILE XML 和 ZIP deflate 容器读写。
- `qds-document`（别名 `QDS::Document`）：QtCore 文档静态库，DocumentEditor 统一 Document/Workspace、编辑事务、可选历史、dirty、双 revision 和 native 文件生命周期，通过 Core/IO 工作。
- `qds-analysis`（别名 `QDS::Analysis`）：QtCore 分析协调库，RunCoordinator 统一 GUI/AI 普通 Run 的 Plan、外部数据、输入覆盖、Worker 和取消。
- `qds-diagram-render`（别名 `QDS::DiagramRender`）：QtGui 静态 View 绘制库，GUI 图片导出与 AI PNG/JPEG 工具共用，不依赖 Widgets/Charts。
- 结果图表使用官方 Qt Charts，仅应用层依赖；Core、I/O 与 Document 不依赖图表模块。
- 应用只能依赖核心库与 I/O 库的公开头文件，核心库不得依赖 Qt Widgets、画布对象或反向依赖应用。

## 测试执行

- `test-app` 的各 Suite 使用真实 Windows 窗口、活动焦点、键盘输入和全局弹出菜单，不得并行争抢同一桌面。`tests/app/CMakeLists.txt` 的统一注册入口为每个 Suite 设置相同的 CTest `RESOURCE_LOCK=qds_windows_gui`，使 `ctest -j` 只并行非 GUI 工作并串行执行这些 Suite；直接手工启动多个 GUI 测试进程不受 CTest 锁保护。
- GUI 测试中的可空查找必须先断言再解引用。输入或焦点失败应形成可诊断的 Qt Test 失败，不能因 `findByName(...)->...` 等空指针表达式退化为 SegFault；该断言不替代桌面串行门禁。

## 编译器诊断

- MSVC 使用 `/utf-8` 同时指定源字符集和执行字符集，确保测试中的 Unicode 转义和用户可见字符串不会按 Windows-1252 解释并产生 C4566。
- 不为项目全局关闭 C4996。仅定义 `_SILENCE_STDEXT_ARR_ITERS_DEPRECATION_WARNING`，屏蔽 MSVC 标准库自身非标准 checked/unchecked array iterator 扩展的 STL4043 弃用回显；项目继续保留其它弃用与类型诊断。该提示在 C++17 Qt/STL 内部实例化中会展开成大量模板调用上下文，不能逐条当作项目算法缺陷处理。
- 测试 lambda 按 C++17 一致规则显式捕获使用的局部 constexpr，不依赖 GCC 的宽松扩展。

## 后续模块划分

核心库内部按模型结构、方程编译、积分器、运行结果、实验分析和文件互操作划分职责。XMILE/ZIP 读写属于核心或独立 I/O 模块，不得依赖 Widgets。桌面应用后续按画布、方程编辑、元素属性对话框、结果可视化和工作区组织。

M1 先交付 SFD 建模、方程编辑、Euler/RK4、折线图和文件保存，并同步建立计算正确性验证。蒙特卡洛敏感性分析和 Vensim 导入属于后续里程碑，不在初始骨架中预设实现依赖。

## 模块设计索引

- [SFD 查看与编辑器设计](sfd-editor.md)：完整功能清单、连接线/布线子系统和实施计划。
- [SFD 核心模型与画布 Item 架构](sfd-item-architecture.md)：DocumentElement、统一 ID 与命名、Flow/Connector、ChangeSet 撤销、ChangeNotification 同步、生命周期及阀门几何。
- [DocumentEditor 与 GUI Controller 职责](document-editor.md)：独立 QDS::Document 层、QObject 唯一写入口、完整 ChangeSet、可选 undo/redo、dirty、双 revision 与文件生命周期；已实现并完成最终双配置 62/62 验收。
- [AI 原生 Headless App](ai-headless-app.md) 与 [AI 编辑协议](ai-editing-protocol.md)：独立 MCP stdio app、QDS 新建/打开/编辑/校验/保存、dirty/sourceToken 和 modeling skill；编辑与分析工具已实现并完成最终双配置 62/62 验收。
- [AI 模型图 PNG/JPEG 渲染](ai-model-rendering.md)：现有 AI app 内的 View 静态图片工具与 GUI/AI 共享 QtGui 绘制库；不包含结果图。
- [AI 仿真与后续分析实施计划](ai-simulation.md)：共享普通 Run 协调、What-if、结构化结果与取消已实现并完成双配置 62/62 验收；Monte Carlo、Sensitivity 与模型解释均已实现并完成最终双配置 62/62 验收。
- [Model 定义入口与独立编辑器](model-definition-editors.md)：非空模拟/分析定义分类、统一 New、节点拖放、Flow Show、Lookup/Data/Macro/Assertion 编辑与撤销；View 集成交互已实现并等待审核。
- [UI 对象生命周期与指针规则](object-lifetime.md)：Qt 父子所有权、长期 QPointer 引用、Scene/Worker 析构通知及结果数据寿命。
- [应用设置与通用设置对话框](app-settings.md)：图标目录页面注册、Appearance 值对象、QSettings 持久化、字体与彩色 SVG 图标即时应用及语言重启边界。
- [应用版本号](application-version.md)：CMake 单一基础版本、Git 提交数构建号、应用标题与 Windows 文件属性；About 复用同一份版本元数据。
- [MinGW 静态 Windows NSIS 安装包](mingw-static-build.md)：显式 MinGW/静态 Qt、GUI/AI 静态 exe、真实 PE DLL 门禁、统一 install 暂存、NSIS 单包中英文选择、12pt 字体与构建 Profile；迁移与解包验收已实现，真实安装/DPI 人工场景待授权环境。
- [中英文人类文档站点与 Help 入口](user-documentation.md)：MkDocs Material 离线站点、左侧可折叠目录、双语切换、完整功能介绍、示例驱动教程、中文术语与 TS 一致及本地 Help；站点与内容扩充已实现。
- [AI 领域 Help、工具 Schema 与可发现性](ai-domain-help.md)：独立精简主题、MCP 目录/分页 Help、28 工具完整 JSON Schema、示例与校验闭环；阶段 A/B 均已实现。
- [About 对话框](about-dialog.md)：Help 入口、模态生命周期、完整版本/Qt/项目链接与 GPL v3 信息；不包含更新检查或第二份版本来源。
- [应用图标](application-icon.md)：反馈环 + Stock 标识、SVG/ICO/ICNS 资源、窗口与多平台打包接入。
- [中英文官方网站](official-website.md)：双语各五个展示页并直连 MkDocs 文档首页、“知 + C”宣纸/墨黑/朱砂视觉、真实截图 Carousel、完整组合与离线双模式、页眉 GitHub/页脚友情链接、无外部依赖及 file:// 浏览器验收。
- [Vensim、XMILE 与本程序概念对应](vensim-xmile-mapping.md)：元素、Rate、Arrow、Cloud、Comment 的语义和重构边界。
- [Vensim MDL 导入设计](vensim-mdl.md)：记录解析、多方程归并、名称引用转换、Sketch 映射及兼容边界。
- [公式分析器设计](formula-analysis.md)：Formula 用户/内部表示、标量 AST、Pratt Parser、符号解析、依赖图、诊断及分阶段实施。
- [公式编辑、显示与转换设计](formula-editing.md)：共享文本转换器、SourceSpan 映射、语义高亮、引号名称、多词函数补全及 QDS 持久化边界。
- [Array 访问与计算设计讨论](array-access-and-computation.md)：布局、句柄、下标/切片/重排、宏与 mapped 参数、归约、状态积分、历史采样及优化边界。
- [仿真引擎设计](simulation.md)：仿真设置、编译与执行顺序、Euler/RK4、运行结果、状态函数边界及正确性验证。
- [状态函数分类与节点设计](stateful-functions.md)：CachedValue、Delay、IntegratedState、ArrayShift、ActiveInitial、DataSeries、QueueState 及独立随机流。
- [Data 与 NA 目标设计](data-and-na.md)：独立 DataVariable、Vensim NA 哨兵、原始/派生 DataSeries、DataLayout/DataSnapshot 和分阶段实施边界。
- [仿真执行结构、运行值与数据快照顶层设计](simulation-value-inputs.md)：SimulationPlanCacheKey、统一结构失效政策、DataSnapshot/DataLayout、SimulationDataOptions、SimulationLookupValues/LookupLayout 和原始 Data 值通道；阶段 0–5 均已完成，外部分析加载由后续生命周期设计接续。
- [分析级外部数据与 Run 级派生 Data 生命周期设计](analysis-data-lifecycle.md)：AnalysisContext 每分析读取一次外部文件、Run DataInitializer 当前派生数据、Interactive Shock 直接覆盖及 Checkpoint/日志恢复；阶段 A 已完成并等待审核，其余未实施。
- [外部数据与 GET DATA 协议设计](external-data.md)：分析级自动加载、来源与路径、Data 查询、字符串字面量、DIRECT 文本、DAT 导入及 Plan 复用边界；标量查询、数组 AT/BETWEEN、DIRECT 多维文本、DAT API 和分析级加载已实现，手动 Reload 已移除。
- [状态函数依赖审计与静态执行图设计](stateful-dependencies.md)：全状态函数参数/输出审计、统一静态依赖规格、状态输出与输入采样任务及反馈断环边界。
- [内置函数统一实施计划](builtin-function-roadmap.md)：当前能力基线、剩余函数的可实施性/信息阻塞分类、子系统前置条件和统一验收门禁。
- [SIMULTANEOUS 迭代任务组设计](simultaneous.md)：代数环 SCC、组内迭代、初始化/上一 DT 快照、收敛警告及 Euler/RK4 提交边界。
- [FIND ZERO 向量求根设计](find-zero.md)：九参数、末维批次、缩放 Broyden、任务组、method 0/1 和 RK4 工作区边界。
- [线性代数与 Eigen 设计](linear-algebra.md)：固定 Eigen 子模块、Core 私有依赖、矩阵边界、行主序批处理和 INVERT MATRIX 迁移。
- [简单 Vensim 函数协议](simple-vensim-functions.md)：POWER、MODULO、SUPPLY AT PRICE 的纯函数语义、运算符边界及统一验证。
- [NPV / NPVE 离散状态协议](npv.md)：现金流与折现因子的完整 DT 递推、当前输出和分阶段验证。
- [DEPRECIATE 财期折旧设计](depreciation.md)：年龄层资产、schedule 归一化、财期投资归并、边界滚动和完整 DT 提交。
- [INTERNAL RATE OF RETURN 财期现金流设计](internal-rate-of-return.md)：财期归并、NPV 求根、NA、TIME STEP 输出缓存和独立历史。
- [Lookup 模型与求解器设计](lookup.md)：不可变 X–Y 定义、独立/内联 Lookup、插值/外推、编译求值与持久化；Run 级值通道、独立命名备选表/QDS/普通 Run、Lookup Model Parameter Current choice、单元素/混合 Parameter Panel 控件、Live 选择及 Run 选择持久化/tooltip/Apply/Compare 已实现。
- [Lookup 参数与交互选择顶层设计](lookup-parameters.md)：命名备选表、Scenario Selection、Live/MC/Sensitivity 分类选择及 Apply/Compare 边界；顶层语义已评审，独立备选表、Scenario Selection、Live/画布选择控件、Run Apply/Compare 与 MC/Sensitivity 分类分析均已实现。Interactive 会话内 Lookup 固定，查表结果通过普通变量 Set/Hold/Unhold 干预，不实现 LookupShock。
- [Lookup 参数与备选表 UI 设计](lookup-parameter-ui.md)：备选表管理、Model Parameters 页、单元素 ComboBox、混合 Parameter Panel、Live、Run tooltip 与 Apply/Compare；整体设计已评审，第 1 步定义/设置 UI、第 2 步画布/Live 控件和第 3 步 Run 持久化/tooltip/Apply/Compare 均已实现。
- [分配函数设计](allocation.md)：ALLOCATE BY PRIORITY 的批维映射、优先级分段分配和只读执行协议。
- [纯时间输入函数设计](time-functions.md)：STEP/PULSE/PULSE TRAIN/RAMP、测试输入冻结、数组广播及参考验证。
- [随机函数与 Run 随机流设计](random-functions.md)：RANDOM/NORMAL/LOGNORMAL/POISSON/EXPRND、扩展 RANDOM、同名 Frequency/ECDF/Piecewise PDF 直接表格与 Lookup 重载、种子、独立 Stream ID 和 Euler/RK4 取样。
- [ACTIVE INITIAL 设计](active-initial.md)：初始化/运行期公式、分阶段依赖与循环协议边界。
- [N 阶延迟与信息平滑设计](delay-functions.md)：DELAY N/SMOOTH N 及一阶/三阶别名、级联 Level、可变 delayTime 和离散/连续输出。
- [DELAY BATCH 设计](delay-batch.md)：单批次状态、初始在制/backlog、时变参数、实际步事件边界和守恒脉冲。
- [SHIFT IF TRUE 协议与节点设计](shift-if-true.md)：可写 Stock/INTEG 目标、最右维下标、完整 DT 副作用和 COW 边界。
- [统一名称管理与绑定 AST 设计](call-resolution.md)：Document 名称/invokable 索引、只读源 AST 及 Plan 拥有的完整执行 AST。
- [模拟器界面设计](simulation-ui.md)：运行设置、Worker 生命周期、取消、非模态结果对话框、折线图和只读 SeriesTable 数据表。
- [敏感性分析与龙卷风图](sensitivity.md)：多目标共享全 Scalar Literal 独立扰动、五种时间序列指标、Plan/Worker 复用及表格龙卷风图与报告复制。
- [参数扫描、分布计算与优化设计](parameter-experiments.md)：参数扫描（机理理解、确定性鲁棒性、有界优选）、分布计算（MC/LHS，聚合统计与 UI 后续）与优化（非目标）三族定位、种子协议与矩阵；执行器已实现。
- [参数实验执行器](parameter-experiment-executor.md)：参数校验、实验矩阵、共享 Plan 的 Run 编排、不可变结果、摘要和 Controller variant 请求边界；先于 UI 验收。
- [参数扫描 UI 设计](parameter-experiment-ui.md)：Independent/Cartesian 设置对话框、矩阵预览、逐 Case 摘要表与 Case 曲线视图；待评审。
- [实时仿真设计](live-simulation.md)：slider 实时重算、latest-wins 会话、快照提升命名 Run、临时曲线叠加、输入变量画布外观区分与数值显示；待评审。
- [Model Parameters 顶层设计](simulation-inputs.md)：逐元素参数声明、Literal 约束、设置页/公式编辑器双入口、元素 Slider/Lookup ComboBox、混合 Parameter Panel、Sensitivity/Monte Carlo 与导入转换；顶层设计已定稿。
- [Model Parameters 实现设计](model-parameter-implementation.md)：统一 Literal 固定输入、参数角色快照、Plan/I/O/App 迁移和测试/profile 基线；已实现并完成双构建验收。
- [Model Parameters 语义与测试矩阵](model-parameter-testing.md)：Literal/参数/Slider/实验的等价类、边界和持久回归门禁。
- [随机分析输入与零参数 Monte Carlo](random-analysis-inputs.md)：零参数执行、默认系统随机逐 Case 种子、显式复现序列及 Sensitivity target/parameter 边界；零参数与 Case 种子已实现。
- [系统行为阈值与长期行为分析议题](behavior-analysis.md)：行为分类、暂态/观察窗口、步长复核、阈值搜索、局部运行边界和不可判定语义的想法记录；未评审。
- [Run 持久化、RunCatalog 与模态管理器设计](run-persistence.md)：单文件 `.qdsrun`、唯一目录、文件失败原子性、External/Unknown、独立 Load Runs、多选卸载/重载/删除、可配置目录与模态管理；已实现并合并。另含已定稿、待实施的 Apply Model Parameters from Run，仅复用当前 Model Parameters 的匹配值，不恢复完整 Literal Values。
- [完整 Runs 差异分析后续方向](runs-compare-analysis.md)：Vensim 的设置、常量/初值、时间序列、Lookup、多 Run 矩阵与过滤阈值参考；未排期，不改变 Current Run 的 Compare Parameters。
- [主要功能示例设计](examples.md)：所有主要功能的业务背景、可操作 QDS、验收边界及现有示例补齐任务；下一项实际工作，尚未实施。
- [画布 Chart 与 Flow Run 图例设计](canvas-charts.md)：View 私有 ChartDefinition、逐图 visibleRunIds、Flow Layout 图例、竖向滚动、RunPresentation、输入 tooltip 和 Scene 会话生命周期；Graph 分析结果与独立 Canvas Chart 入口并存，已实现并完成双构建验收。
- [模型分析与验证工具设计](model-analysis.md)：CLD 绘图标注、因果树/使用树/因果链、单位分析、Loop 分析、Simulation Assertions 的定位、共享基础设施与实施顺序总纲；待评审。
- [Simulation Assertions 总体设计](simulation-assertions.md)：Boundary Check、Conditional Assertion、Assertion Checking、Flow 双向箭头与输入网格；被动 Core/UI 和 Flow 联动已实现，Input Grid 暂停讨论必要性。
- [What-if / Scenario Analysis 总体设计](scenario-analysis.md)：独立组合 Baseline Values 与 External Shock Timeline、结构化 Set/Hold/Release、回退保留未来冲击、场景断言与响应曲线；后续功能，未排期。
- [CLD Connector 标注详细设计](cld-connector-annotations.md)：Connector 极性、Delay 记号、编辑撤销及 QDS/XMILE/MDL 映射；已实现。
- [CLD Loop Identifier 详细设计](cld-loop-identifiers.md)：L/R/B 环标记、持久化连续序号、编辑撤销、QDS 与 MDL 导入映射；已实现。
- [图-方程一致性检查详细设计](diagram-equation-consistency.md)：Connector 与公式依赖集合对照、Warning/Note 诊断、排序与 Check Model 集成；已实现。
- [因果树、使用树与因果链详细设计](causal-analysis.md)：依赖树、环截断、BFS 最短链和只读定位界面；已实现。
- [单位分析详细设计](unit-analysis.md)：量纲代数、公式/Stock/Flow 检查、Units Check 和诊断定位；已实现。
- [Loop 分析详细设计](loop-analysis.md)：Johnson 基本回路枚举、保守极性推断、Connector 极性校验和只读结果定位；已实现。
- [无公式 CLD 的 Sketch 回路分析](cld-loop-analysis.md)：Equations/Sketch 双数据源、共享 SCC/Johnson 和混合模型边界；已实现。
- [Loop 分析结果高亮与真实选择](loop-result-interaction.md)：双击高亮、右键真实选择、缺失连接与隐藏元素覆盖层；已实现。
- [窗口布局与菜单组织设计](window-layout.md)：Panels/Toolbars 显隐子菜单、Routing 并入 Edit 子菜单、菜单目标结构；已实现待验收。
- [View Level / Hide Level 旧设计（已废弃）](hide-depth.md)：仅保留 MDL/旧 QDS 的 Layer 导入迁移边界。
- [Layer 核心模型、面板与分析投影](layers.md)：View 局部 Layer、Visible/Selectable/Locked、Scene 渲染容器、MDL 导入迁移和 View Level 退役；已实现并验收。
- [多 View 核心与管理详细设计](views.md)：显式 ViewId、ViewProjection、逐 View undo、Add to View 严格选择集合与 Cloud 例外；核心与 Add to View 改造已实现并等待审核。
- [可视化工作区、Run 管理与多 View](visualization-workspace.md)：三个常驻 Dock、模态 Run 管理器、逐 Chart 图例、Chart/画布 Slider 面板画布对象及共享模型多 View；既有功能、Model 面板 View 集成与 Add to View 新规则已实现并等待审核。
- [可视化工作区与多 View 重构计划](../history/2026-12-10-visualization-workspace.md)：RunCatalog、画布 Chart/图例、画布 Slider 面板、分析对话框迁移与多 View 的分阶段边界；分阶段实施中。
- [Monte Carlo 分布计算设计](monte-carlo-analysis.md)：逐参数固定值或随机分布、默认 N=10000、同步进度、lazy 分布结果、时间分位数带、参数配置 QDS 持久化和 CSV 导出；数值独立分布、Frequency Table/ECDF/Piecewise PDF 的 InlineTable/ModelLookup 来源，以及 Lookup Fixed/Weighted Choices 分类参数 UI、逐 Case 选择和分类 CSV 均已实施。
- [交互式仿真设计](interactive-simulation.md)：全部合法标量的直接当前值编辑、专用步进工具栏、Checkpoint 日志恢复、分支结果与 Snapshot；逐元素权限已删除，见 [编辑资格重构完成记录](../history/2026-12-14-interactive-editing-eligibility-done.md)；输入 UI 与持续 HOLD 均已实现。
- [交互式恢复与回放讨论](interactive-replay.md)：复用 Run、Resume 不变量及与外部冲击的边界；讨论暂停，未实施。
- [画布 Parameter Panel 设计](slider-groups.md)：同 View 多面板、数值紧凑 Slider 与单行 Lookup ComboBox、勾选成员、共享 CanvasWidgetItem、Layer/QDS/undo 和 Live 同步；已实现并完成双构建验收。

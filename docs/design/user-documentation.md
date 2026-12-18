# 中英文用户指南、参考手册与 Help 入口设计

状态：已实现。本功能与 [MinGW 静态 Windows MSI 构建脚本](mingw-static-build.md) 配套交付，不将内部设计文档直接当作用户手册。

## 1. 目标与交付物

新增示例驱动、可离线阅读的中英文文档：

- `docs/guide/zh-CN/user-guide.md` 与 `docs/guide/en/user-guide.md`；
- `docs/guide/zh-CN/modeling-reference.md` 与 `docs/guide/en/modeling-reference.md`；
- 共享 `docs/guide/guide.css`，不加载网络字体、脚本、数学库或其它远程资源；
- 使用 Pandoc 生成 standalone HTML、TOC 和 MathML，生成文件进入构建目录，不提交为第二份权威源。

MSI 安装布局：

```text
ZhiChangSim/
├── ZhiChangSim.exe
├── zhichangsim-ai.exe
├── LICENSE
├── docs/
│   ├── guide.css
│   ├── zh-CN/user-guide.html
│   ├── zh-CN/modeling-reference.html
│   ├── en/user-guide.html
│   └── en/modeling-reference.html
├── examples/
│   ├── *.qds
│   ├── external-sales.csv
│   └── README.md
└── skills/zhichangsim-modeling/SKILL.md
```

examples 只安装用户需要的 QDS、伴生数据和说明，不安装 ExampleGenerator、ExampleCatalog 或 CMake 开发文件。原相对路径保持不变。

## 2. 文档内容与语言规则

### 2.1 示例驱动 User Guide

指南直接引用随包 examples，不复制另一套教程模型。每个操作章节包含业务问题、学习目标、打开哪个 QDS、具体菜单/画布步骤、预期图表/数值/诊断和参考手册链接。覆盖基本建模、Live/Interactive、普通 Run、Lookup 情景、Monte Carlo、Sensitivity、外部 Data、数组、宏、断言与结果分析。

中英文使用同一批 QDS 和等价操作步骤，仅自然语言说明不同。HTML 使用相对链接，例如 `docs/zh-CN/user-guide.html` 链接 `../../examples/teacup.qds`；点击 QDS 的浏览器行为不作为打开模型语义，指南同时明确通过应用 File/Open 打开。

### 2.2 Modeling Language Reference

手册面向用户而非 Core 维护者，按以下完整语义范围组织，不把标题中的公式、函数或宏误认为全部内容：

1. **模型元素与方程**：Stock 初值/净流入、Flow、Variable、Cloud、Connector 极性/Delay、Loop Identifier，以及结构关系与公式依赖的区别。
2. **表达式基础**：名称和引用、数值/字符串、Literal、运算符、优先级、条件、注释和特殊值。
3. **Model Parameters**：三类数值参数、Lookup choice、范围与普通 Literal/模型定义的区别。
4. **数组与维度**：Dimension、逐元素方程、下标、归约、广播、维度映射、行主序和数组结果边界。
5. **Lookup**：点表、连续/离散/外推、命名备选表、默认 choice、查询函数和面积/斜率/反查。
6. **Data**：Raw/Derived/External、插值和缺失点、外部来源、派生序列初始化与取数范围。
7. **单位与数值边界**：单位表达式、量纲检查、NA、INF、非法定义域和诊断。
8. **时间与执行语义**：TIME/INITIAL TIME/FINAL TIME/TIME STEP/SAVEPER、Euler/RK4、初始化/运行期/提交阶段、依赖与代数环。
9. **状态与求解器**：INTEG、INITIAL/PREVIOUS、Delay/Smooth、队列/Conveyor、SIMULTANEOUS、FIND ZERO 及各自约束。
10. **随机性**：随机函数、表格分布、NOISE SEED、独立 Stream ID、复现边界，以及 Monte Carlo 分布输入与普通 Run 的区别。
11. **宏**：参数、默认值、局部方程、多输出、静态展开、数组 owner、嵌套和递归限制。
12. **Assertions 与模型检查**：元素 Boundary Check、Conditional Assertion 的 precondition/consequences、Assertion Checking 默认状态、违例诊断与 Failed Run；另含 Connector-公式一致性和 Units Check 的语义边界。
13. **内置函数目录**：按类别列出当前实际支持的全部函数和别名，每项给签名、参数、返回值、边界、至少一个例子和相关示例。

支持集合以当前 Core/Formula/Document 实现和正式测试为事实来源，不宣称尚未实现的 Vensim/XMILE 功能。中英文签名与示例保持一致；不复制内部类名和实现细节。Live/Interactive、Sensitivity、Monte Carlo 和结果查看的具体操作由 User Guide 承担，Reference 只定义它们引用的模型与分析输入语义。

## 3. HTML 构建

新增独立文档构建脚本，接收 Pandoc 可执行文件和输出目录；MSI 脚本增加 `--pandoc <FILE>`，也可从 PATH 找到 Pandoc。缺少 Pandoc 时 MSI 构建明确失败，不静默省略文档，也不自动下载工具。

每份 Markdown 使用相同 Pandoc 参数和 CSS，生成 UTF-8 standalone HTML、目录与 MathML。构建后检查四个 HTML 和 CSS 全部非空，并检查文档引用的本地 examples/文档目标存在。生成 HTML 不进入源码仓库；普通无 Pandoc 的开发构建不增加依赖，只有显式文档/MSI 构建需要 Pandoc。

## 4. Help 菜单与文档定位

Help 菜单顺序：

1. `User Guide`（F1，`userGuideAction`）；
2. `Modeling Language Reference`（`modelingReferenceAction`）；
3. 分隔符；
4. `About ZhiChangSim...`。

- 通过 `QDesktopServices::openUrl()` 用系统默认浏览器打开本地 HTML，不在 MainWindow 内实现另一套 HTML 阅读器。
- 文档语言与**当前已生效的界面语言**一致：中文打开 `zh-CN`，英文打开 `en`。语言设置尚未重启生效时，不提前切换文档语言。Translation 启动逻辑与文档入口共享同一个活动语言判定，避免重复规则。
- 默认文档根为 `QCoreApplication::applicationDirPath()/docs`。开发/自动化可用明确的 `QDS_DOCUMENTATION_ROOT` 环境变量指向生成文档根；安装包正常运行不需要环境变量。
- 文件不存在、不是文件或 `openUrl()` 返回失败时显示英文源字符串经 `tr()` 翻译的警告，不静默失败、不自动访问网站。两种语言文档均随包提供，不在中文缺失时悄悄改用英文。
- 打开文档不修改 Document、dirty、Run、选择、锁定或双 revision。

## 5. 验证与 Profile

- 文档构建：中英文四份 HTML、CSS、目录、MathML、无远程资源；相对 examples/文档链接存在；中英文函数签名与示例索引一致。
- MSI：只增加载荷时执行增量打包和 `msiexec /a` 解包，核对 docs/examples/skills、伴生 CSV 和既有 exe/LICENSE，不重复无关业务全量测试。
- Help：真实 MainWindow 菜单顺序、F1、当前语言/重启边界、文档根定位、成功 URL、缺失文件与打开失败；About 保持原行为。使用临时文档根和可观察 URL 适配，不真的依赖用户默认浏览器。
- 应用代码最终执行相关 `test-app` 专项及项目要求的最终 Release/Debug 回归；不在每次纯 MSI 载荷调整后重复全量。
- Profile 记录四个 HTML 的 Pandoc 分文件耗时、输出字节、链接/函数条目计数和 MSI 增量打包耗时；只据重复生成或链接错误证据优化流程，不为文档生成设置运行期性能门槛。

完成后更新 README/README_CN、NEWS、MSI 设计、应用设置/窗口菜单相关设计及本索引。实现后停止等待审核，不自动提交、合并或推送。

# 中英文人类文档站点与 Help 入口设计

状态：MkDocs 双语站点、完整功能介绍、分章指南、效应图示例与离线验收已实现；旧 Pandoc 出口将在 NSIS 打包阶段移除。人类手册与 [AI Domain Help](ai-domain-help.md) 不再强求 prose 相同：前者重理解、任务与排错，后者重契约、约束与上下文效率。安装交付见 [MinGW 静态 Windows NSIS 安装包](mingw-static-build.md)。

## 1. 工具链与离线站点

人类文档改用 **MkDocs Material + mkdocs-static-i18n**，依赖在 `docs/requirements.txt` 固定版本。Pandoc 能转换 Markdown，但当前需求已包含多页导航、可折叠左目录、双语切换、内容分组和长期维护，不再自建 Pandoc 模板/JavaScript 文档框架。

站点必须完全离线：

- 左侧为站点目录和当前页章节，分组可展开/收缩，默认只展开当前分支；窄屏转为可打开抽屉。
- 顶部提供“中文 / English”切换，尽量落到当前页对应语言，不存在对应页时回该语言首页并明确提示。
- 使用 `use_directory_urls: false` 和相对链接，保证 `file://` 打开、页面互跳和 examples 链接有效。
- 字体使用本地系统字体，不请求 Google Fonts、CDN、远程 MathJax 或统计脚本；Material 静态资源全部随包。
- 数学公式采用构建期或本地可离线渲染方案。站内搜索只有在 `file://` 实测可用才开启，否则首版关闭，不留下看似可用但实际受浏览器 CORS 限制的搜索框。
- 保留稳定入口 `docs/en/user-guide.html`、`docs/en/modeling-reference.html` 及 zh-CN 对应文件，供 app Help 使用；其它章节拆成独立 HTML。

普通开发构建不依赖 Python 文档栈，只有显式文档/安装包构建需要固定依赖。

## 2. 内容结构：从速查页扩成可读手册

现有两份长 Markdown 作为内容种子，不继续把全部章节塞进两个页面。站点导航至少分为：

### 2.1 用户指南

1. 功能总览：按用户任务完整介绍应用能力、适用问题、入口、输入/输出和主要限制，并链接到对应详解与示例；这是指南的基本内容，不能由少数教程或建模语言参考代替。
2. 入门与界面：系统动力学基本概念、第一次打开/运行/保存、界面术语。
3. 建模：存量、流量、变量、连接、公式编辑、单位、视图与图层。
4. 参数与交互：模型参数、实时仿真、交互干预、快照。
5. 运行与结果：命名 Run、图表、表格、持久化、参数比较。
6. 分析：敏感性、Monte Carlo、Causes/Uses 因果分析图、Causal Chain、Causes Strip、回路、单位检查。
7. 数据与数组：Lookup、Data、外部文件、维度、数组结果。
8. 宏、断言与求解器：完整工作流、限制和常见错误。
9. 故障排查：按症状和结构化诊断组织，不只罗列函数。

功能介绍以 MainWindow 实际菜单、工具栏、画布对象、设置页和分析对话框为核对来源，逐项覆盖普通用户可使用的功能。每项至少回答“它是什么、为什么使用、从哪里打开、需要什么输入、得到什么结果、有什么限制”，并指向详细操作或参考页；相近小按钮可归组，但不能漏掉 Causes/Uses 图形导出这类独立用户价值。仅列出名称、只写公式语法或只给一个操作示例均不算完整介绍。

各任务章包含业务背景、要解决的问题、前置概念、实际 examples、清晰步骤、预期结果、结果解释、常见误区和后续阅读。语言可以简练专业，但必须解释“为什么这样做”和“结果说明什么”，不能只写按钮清单或一行结论。关键流程使用真实应用截图/标注图和本地替代文本；截图不伪造未实现 UI。

效应图与原因分析必须形成可操作章节，不能停留在功能名称列表。现有 Causes/Uses 因果分析图和 Causes Strip 均已实现，直接复用 `workforce-inventory.qds`，不另建重复 QDS：

- 以 `Inventory` 为工作变量，说明从 Model 菜单打开 Causes/Uses 图、默认深度、独立调整上下游深度、箭头方向、重复节点与 `(cycle)` 的含义；用模型中真实的 `productivity → production → Inventory` 等路径解释“原因”来自公式依赖而非 Connector 外观。
- 演示 Fit to Window、手动缩放/平移、双击定位、Copy 和 Save PNG；明确导出的是完整图而非当前视口，并给出可观察的预期图象。
- 以 Causes Strip 对比工作变量与直接原因，说明共享时间轴、历史 Run 原因映射以及它与因果树的区别。
- `examples/README.md` 同步提供上述入口、操作和预期结果，不再只写“支持因果分析”。指南与示例共用同一真实验收场景和截图，不伪造额外分析能力。

### 2.2 建模语言参考

按模型元素、表达式、参数、数组、Lookup、Data、单位、时间、状态/求解器、随机、宏、Assertions 和函数分类拆页。每个元素/复杂函数根据需要包含：

- 用途与适用场景；
- 签名/字段、参数表、返回语义；
- 初始化、数组、单位、NA 和执行阶段边界；
- 至少一个可读示例及解释；
- 非法输入、常见诊断与修复；
- 相关正式 example 和相邻主题。

完整函数目录仍须覆盖全部注册名称，但简单纯函数可共用紧凑表格，复杂状态/求解/数组函数不能只给一行描述。中英文签名和数值事实一致，自然语言教程无需逐句镜像。

## 3. 中文术语与界面一致性

- `translations/ZhiChangSim_zh_CN.ts` 是 UI 术语权威；手册建立审校术语表，菜单、面板、元素和诊断用语必须与 app 当前中文一致。
- 标题使用规范中文，不在标题中用括号附英文，例如使用“模型参数”“建模语言参考”，而不是“模型参数（Model Parameters）”。
- 正文首次确有需要时可写“中文术语（English）”，后续使用中文。函数名、参数名、文件名、公式、代码标识和标准缩写保持原文。
- 不把 Stock/Flow/Variable/Lookup/Data 等常见词在中英文之间随意混用；无统一译法时先修 TS/术语表，再写手册。
- 中英文共用同一正式 examples 和预期结果。UI 变化时同步 TS、截图、指南与术语表。

## 4. 发行 README 与源码仓库 README

安装根目录必须包含 `README.md`，但不能直接复制面向开发者的仓库根 README。新增 `packaging/README.md` 作为独立发行说明源文件，由 CMake install 到包根目录，用简明的中英文分节说明：

- 应用用途、GUI/AI 两个程序的角色和首次启动入口；
- 本地 User Guide、Modeling Language Reference 与 examples 的相对链接；
- 建议先打开 `teacup.qds` 和 `workforce-inventory.qds`，外部数据示例需保留伴生文件；
- QDS 与 Run 分开保存、AI 必须显式授权 workspace 且不会隐式保存；
- 安装/卸载、GPL v3/LICENSE 和项目入口，不写源码编译、测试或打包命令。

仓库根 `README.md` 与 `README_CN.md` 仍服务源码访问者，实施 NSIS/MkDocs 时同步更新功能概览、构建依赖、输出文件名、目录索引和示例入口。`README_CN.md` 当前仍含旧 Arrow/Rate 操作、Runs Compare 差值语义和 MSI/Pandoc 说明，应整体按现行功能重写相关段落，不能只替换安装器名称。发行说明与仓库说明共享正式文档和 examples 链接，但不互相复制构建说明或形成第二份功能权威。

## 5. 安装布局与 Help

NSIS 暂存布局保持：

```text
ZhiChangSim/
├── ZhiChangSim.exe
├── zhichangsim-ai.exe
├── LICENSE
├── README.md             面向最终用户的中英文发行说明
├── docs/                 完整双语离线站点与本地静态资源
├── examples/             QDS、伴生数据和说明
└── skills/zhichangsim-modeling/SKILL.md
```

Help 菜单仍为 User Guide（F1）、Modeling Language Reference、分隔符、About。按当前已生效界面语言打开对应稳定入口；用户可在页面顶部自行切换语言，该浏览器选择不回写 app 语言设置。缺失文件/打开失败继续明确诊断，不自动跳网络文档。打开文档不修改模型、Run 或 revision。

AI Help 使用独立 `docs/ai-help` 嵌入资源，不读取此站点，也不要求 AI 加载截图、导航脚本或长篇教程。

## 6. 验证与 Profile

- 构建：固定依赖可复现，所有静态资源本地化，无空页、远程资源或机器路径；file:// 实测导航、折叠、语言切换、公式和 stable Help 入口。
- 内容：以实际 UI 功能清单逐项核对功能介绍，确认每项都有用途、入口、输入/输出、限制及详解/示例链接；导航页完整、中文术语与 TS 一致、标题无英文括号、函数名覆盖、example 链接与预期结果有效；中英文数值事实一致。Causes/Uses 图和 Causes Strip 必须按 `workforce-inventory.qds` 实际走通并核对导出的 PNG。
- 发行说明：包根 `README.md` 的应用入口、文档/examples 相对链接、AI workspace 和卸载说明在解包环境实际有效；仓库中英文 README 不再保留旧 MSI/Pandoc、旧交互或旧比较语义。
- UI：桌面左目录可展开/收缩，当前页状态清晰，窄屏抽屉可用；浏览器控制台无本地资源错误，不要求像素级布局不变。
- 安装包：7z 解包后运行链接检查，确保全部站点资源、examples 和 skill 完整；纯载荷变化不重复业务全量。
- Profile：记录 MkDocs 总构建和分语言耗时、页面数、静态资源数/字节、链接数与 NSIS 增量打包耗时；只有重复构建证据才优化，不为静态文档设运行期性能门槛。

完成后更新 README/README_CN、NEWS、NSIS 设计、应用菜单/About 设计和架构索引。评审通过后实施，不自动提交、合并或推送。

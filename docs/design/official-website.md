# 中英文官方网站设计

## 1. 定位与读者

官方网站首先回答“知常仿真适合谁、能帮助我解决什么”，再引导读者进入功能、真实示例和完整文档。主要读者是需要梳理反馈机制的系统思考者、需要解释动态行为的系统动力学建模者，以及希望用实际模型评估工具的教师、研究人员和业务分析人员。

网站以两类问题组织内容，而不是以内部模块或功能名词组织内容：

- **系统循环图（CLD）**用于定性分析和系统思维：讨论因果假设、影响方向、反馈与延迟，不输出数值预测，也不要求 Run。
- **系统动力学存量—流量模型（SFD）**用于定量仿真：表达累积、速率、公式、初值和单位，通过 Run 观察时间轨迹、比较输入并检验解释。

CLD 可以是完整分析成果，不是 SFD 的草稿。混合模型中 Connector/Loop 是图面声明，接收方公式是计算依据；Loop Analysis 的 **Sketch** 与 **Equations** 来源保持独立，不合并或互相补边。

网站只陈述当前已实现能力。QDS 保存完整模型与工作区，命名 Run 独立保存为 `.qdsrun`；Live 与 Interactive 分别用于整轨迹实时重算和受控的当前值干预；Monte Carlo 与 Sensitivity 不称作优化。AI 是可选组件，必须显式授权 workspace，不隐式保存。没有可靠发布信息时不提供下载按钮、版本号、用户数量、评价、性能排名或云服务承诺。

## 2. 多页信息架构

网站采用英文根目录、中文 `zh-CN/` 子目录的对称结构。两种语言各有五个展示页面，Documentation/文档导航直接进入组合输出中的当前语言 MkDocs 文档首页；展示页之间保持同名语言切换：

| 导航 | 英文 | 中文 | 页面职责 |
| --- | --- | --- | --- |
| Home | `index.html` | `zh-CN/index.html` | 说明适用读者与两类问题，以真实截图 Carousel 展示从结构到证据的工作过程，并导向两条建模路径。 |
| Modeling | `modeling.html` | `zh-CN/modeling.html` | 分别解释 CLD 与 SFD 的用途、成果和边界，再介绍 Live/Interactive、Run、结构检查、Monte Carlo 与 Sensitivity 如何支持分析。 |
| Examples | `examples.html` | `zh-CN/examples.html` | 以订阅服务 CLD 和 Workforce–Inventory 为两条主线，提供 Teacup、断言和分布等真实示例入口；示例下载指向正式 QDS，不编造在线运行能力。 |
| Documentation | `docs/en/index.html` | `docs/zh-CN/index.html` | 由 MkDocs 生成的完整文档首页，承接 User Guide、双路径入门、核心任务和 Modeling Language Reference；不设置独立展示门面页。 |
| AI & Automation | `ai.html` | `zh-CN/ai.html` | 说明可选 `zhichangsim-ai`、MCP stdio、显式 workspace、建模 skill、可执行工作及显式保存边界。 |
| Project / 项目与平台 | `project.html` | `zh-CN/project.html` | 以“获取、构建与参与开放项目”为主题：先说明 Windows、macOS、Linux 的获取或源码构建路径及构建要求，再介绍安装组件、文件格式、源码、Issues 和 GPL v3。 |

旧 `zh-CN.html` 由 `zh-CN/index.html` 取代；原 `documentation.html` 与 `zh-CN/documentation.html` 门面层删除，不保留第二套入口或兼容跳转页。每个展示页都具有独立标题、描述、当前导航状态、`alternate/hreflang` 和对应语言切换。所有展示页页眉在 Project 后提供 GitHub 外链，页脚以清晰分组提供文档首页、项目、GitHub 和 Friendly links/友情链接；友情链接首项为小熊猫C++（RedPanda-C++，`https://royqh.net/redpandacpp`）。

## 3. 品牌与视觉编辑方向

### 3.1 应用图标是唯一品牌起点

网站复用 `src/app/resources/icons/application.svg` 的几何资源，正式官网副本为 `docs/website/assets/brand.svg`，同时保留 `brand.png` 供图标使用。核心视觉语言为：

- 宣纸米白 `#f7f2e8` / `#e9dfc9` 作为页面与卡片底色；
- 墨黑 `#20231f` 作为标题、正文和深色区域；
- 朱砂红 `#b84a39` 作为主要行动、当前状态和反馈环；
- “知”毛笔字与 C 形反馈环用于品牌标记、首屏构图和少量章节装饰。

不再沿用通用青绿色高科技风，也不把网站做成仅给 MkDocs 默认卡片换色的页面。展示页采用编辑式、非对称构图：大标题与短导语形成留白，错位截图、侧边注释、章节编号和细朱砂线组织视线。C 环和笔触只用于提示“结构—行为—回到结构”的内容关系，不形成连续运动背景或干扰正文。

字体使用本机系统字体，不分发或请求书法字体。“知”始终来自自包含 SVG 路径，不用字体模拟。正文以清晰的中文黑体和英文系统字体为主，标题可用系统宋体/衬线字体形成编辑层次，但不依赖特定机器安装某一字体才能阅读。

### 3.2 展示页与 Documentation 的层级差异

Home、Modeling、Examples、AI 和 Project 是品牌展示页，允许大幅首屏、跨栏图片、非对称图文段和较强的留白节奏；真实应用截图是主要视觉证据，装饰图形不冒充产品画面。

Documentation 以长文阅读、目录和检索式浏览为主。MkDocs Material 的左侧目录、正文、代码和表格保持清晰稳定，通过以下方式与官网属于同一产品：

- 共用“知 + C”图标、宣纸/墨黑/朱砂色彩、系统字体和官网主导航；
- 文档页顶部为紧凑的官网品牌页眉，下方保留 Material 文档工具栏与导航；
- 文档正文不采用展示页的大号首屏、错位卡片或装饰动画；
- 打印时隐藏网站页眉和 Material 导航，只保留正文。

## 4. Documentation 集成与源码/生成物边界

### 4.1 权威源与稳定入口

`docs/guide/zh-CN/` 与 `docs/guide/en/` 继续是唯一人类文档权威源，`mkdocs.yml`、`docs/requirements.txt` 和 MkDocs Material/i18n 继续负责完整文档。官网不复制 Markdown，不建立简化指南，不使用 iframe，也不把仓库 `.md` 链接作为在线阅读界面。

稳定阅读入口保持：

- `docs/en/user-guide.html` 与 `docs/zh-CN/user-guide.html`；
- `docs/en/modeling-reference.html` 与 `docs/zh-CN/modeling-reference.html`；
- 其它完整章节同样位于上述语言目录。

所有展示页中的 Documentation/文档导航、正文 CTA 与页脚文档入口只链接当前语言的 `docs/en/index.html` 或 `docs/zh-CN/index.html`，不再直接链接深层教程或 Reference；完整章节导航由文档首页及 MkDocs 左侧目录承担。应用 F1 等稳定深层入口仍保留，不属于营销页链接策略。

`docs/website/theme/main.html` 是 MkDocs 主题覆盖，只加入共享官网页眉，不改写文档正文。组合模式的 Documentation 项指向当前语言 `index.html`，语言切换指向另一语言文档首页，并在 Project 后提供安全外链 GitHub；独立离线 Help 不生成官网导航或 GitHub 项。`docs/guide/*/assets/docs.css` 保持双语一致，负责 Material 与官网的品牌衔接。`mkdocs.yml` 通过带默认值的 `QDS_WEBSITE_ROOT` 环境变量接收官网相对前缀：组合站点从 `docs/<language>/` 到部署根目录使用 `../../`；独立离线 Help 使用空前缀，页眉仅保留当前语言的文档首页、User Guide 和 Modeling Reference，不生成指向不存在官网页面的链接。两种模式都复用品牌、色彩和 Material 文档导航。

`scripts/docs/build-site.sh` 继续可独立构建离线 Help，并把 `brand.svg` 放入文档静态资源，确保应用 F1 文档具有完整品牌资源和有效内部链接。最终化步骤保留 Material 可见语言菜单，但移除文档头部的 `link rel="alternate" hreflang`：Material 会为这些标签在运行时请求语言 `sitemap.xml`，与无 sitemap 的离线站点及 `file://` 阅读不兼容。展示页自身的 hreflang 不受影响。

`scripts/docs/build-website.sh` 只在调用文档构建时设置 `QDS_WEBSITE_ROOT=../../`，不修改全局环境或生成第二份文档源。

### 4.2 组合静态站点

`docs/website/` 是**源目录**，不能直接作为完整站点预览：其中不含生成后的 `docs/`，也不应通过复制文档源码或添加伪链接掩盖这一边界。唯一完整生成物由以下命令写入调用者指定的空目录：

```bash
scripts/docs/build-website.sh --python <PYTHON_EXECUTABLE> --output-dir <EMPTY_SITE_DIRECTORY>
```

构建顺序：

1. 验证 Python 固定文档依赖和输出目录安全性；输出目录必须不存在或为空，避免覆盖旧页面形成混合产物。
2. 以 `QDS_WEBSITE_ROOT=../../` 调用 `scripts/docs/build-site.sh` 生成 `<output>/docs/`，使共享页眉指向组合站点根目录。
3. 复制官网五个英文 HTML、五个中文 HTML、共享 CSS/JS 和 assets 到输出根目录；主题覆盖源码不进入部署目录，输出中不存在 `documentation.html`。
4. 复制 `examples/` 的正式 QDS 与伴生 CSV 到 `<output>/examples/`，使完整指南和 Examples 页的模型链接在组合站点中有效。
5. 输出可直接由静态 HTTP 服务器部署，也保持相对链接以便本地检查。

源码仓库不保存组合生成物，不保留另一份生成 HTML，也不修改现有离线 Help 的布局。安装包仍只调用 `build-site.sh`，不依赖官网展示页。本次供用户直接查看的完整预览由同一脚本生成到 `R:/ZhiChangSim-website`，包含全部展示页、`docs/`、`examples/` 与 `assets/`；该目录是明确保留的预览输出，不作为第二权威源，也不在临时清理时删除。

### 4.3 可重复检查

`scripts/docs/check_website.py <SITE_DIRECTORY>` 使用 Python 标准库检查：

- 十个展示页面（5 英文 + 5 中文）、完整双语文档和稳定入口存在，输出不含 `documentation.html` 门面页；
- 所有本地 HTML、锚点、图片、CSS、JS 和 QDS/CSV 链接有效；
- 双语同名展示页切换、hreflang、当前导航和首页 Carousel 控件完整；
- 每个展示页页眉均有安全外链 GitHub，页脚均有 Friendly links/友情链接及小熊猫C++；所有营销文档链接只解析到当前语言文档首页；
- 所有图片具有 alt，外部链接仅作为普通链接存在，没有远程脚本、样式、字体、图片或 iframe；
- 文档页具有共享品牌页眉，User Guide 与 Modeling Reference 的完整章节没有变成摘要页；
- 中文 Examples 的 11 个模型项按结构化 H3 标题核对中文名称及顺序，QDS 链接保持原文件名；
- 双语 Project 均具有 Windows/macOS/Linux 三个带稳定 ID 的平台条目，并分别核对 Windows 安装器、macOS/Linux 源码构建的关键说明；不使用全文中英文比例等脆弱规则；
- HTML 不链接本地 Markdown 作为阅读页面。

## 5. 截图策略

所有产品图均为真实 MainWindow、结果或分析对话框，不使用概念图冒充界面。新截图保持原画面，不裁掉诊断或修改数据来制造营销结果；稳定 ASCII 文件名如下：

| 来源 | 官网文件 | 主要用途 |
| --- | --- | --- |
| `R:/1-CLD.png` | `cld-subscription-zh-CN.png` | 中文首页 Carousel、Modeling 和订阅服务示例。 |
| `R:/2-stock-flow-diagram.png` | `stock-flow-teacup-zh-CN.png` | 中文 Modeling 的存量—流量结构。 |
| `R:/3-slider.png` | `parameter-slider-zh-CN.png` | 元素 Slider 与参数输入。 |
| `R:/4-canvas-objects.png` | `canvas-workspace-zh-CN.png` | 中文首页 Carousel、参数面板和 Canvas Chart。 |
| `R:/5-run-results.png` | `run-comparison-zh-CN.png` | 中文首页 Carousel、Run 曲线比较。 |
| `R:/6-1-MC-parameters.png` | `monte-carlo-parameters-zh-CN.png` | Monte Carlo 输入分布配置。 |
| `R:/6-1-MC-hist.png` | `monte-carlo-histogram-zh-CN.png` | Monte Carlo 终值分布。 |
| `R:/6-3-MC-strip.png` | `monte-carlo-time-bands-zh-CN.png` | 中文首页 Carousel、时间分位数带。 |
| `R:/7-interactive-sim.png` | `interactive-teacup-zh-CN.png` | 中文首页 Carousel、Interactive 当前值编辑与步进。 |
| `R:/8-因果分析.png` | `causal-analysis-zh-CN.png` | Workforce–Inventory 公式依赖解释。 |
| `R:/9-assertion.png` | `assertion-checking-zh-CN.png` | 断言违例诊断与失败结果。 |
| `R:/9-assertion-edit.png` | `assertion-editor-zh-CN.png` | 条件断言编辑示例。 |

中文页优先使用上述中文界面。英文首页 Carousel 使用既有 `editor-en.png`、`live-en.png`、`runs-en.png`、`monte-carlo-en.png` 和 `interactive-en.png`；英文 Modeling/Examples 优先复用既有英文截图。英文页若展示只有中文界面的 CLD 或断言图，必须在 caption 明确说明 UI 语言，不把它描述为英文界面。既有中英文截图继续保留，避免无依据替换不同业务模型的画面。

首页 Carousel 每种语言至少五张，标题和说明分别表达“梳理反馈、建立定量结构、调整输入、比较 Run、分析不确定性/干预”等具体内容。上一张/下一张、分页按钮、当前位置和左右方向键完整；不自动播放、不循环、不依赖动画理解内容。

## 6. 内容组织与真实示例

- Home 先给出“团队讨论机制”与“需要计算行为”的适用场景，再进入产品工作过程，避免工程师特性表开场。
- Modeling 用两个独立图文入口解释 CLD 与 SFD，再说明两者可共存但拓扑来源不自动合并。后续章节按用户问题介绍检查、运行、交互、解释和不确定性，不堆函数目录。
- Examples 的定性主线为 `cld-subscription-service.qds`，定量主线为 `workforce-inventory.qds`；Teacup 用于低负担参数实验，Assertion Checking 用于业务约束。示例链接是真实文件下载，完整业务背景和操作仍由现有 User Guide 与 `examples/README.md` 权威说明承担。中文“另外 11 个完整模型”的展示标题依次固定为：查表需求、需求分布、外部销售数据、供应链、市场分配、财务投资、资产折旧、宏汇总、数组操作、矩阵分析、市场均衡；英文 Examples 保留自然英文标题，两种语言的 QDS 文件名均不变。
- Documentation 不设展示落地页。导航和所有文档 CTA 直接进入 MkDocs 当前语言首页，由该页及完整目录提供指南、双路径入门、核心任务、专题、故障排查和语言参考；展示页不复制教程段落或函数表。
- AI 页面以“授权工作区 → MCP 客户端 → 显式工具调用 → 检查结果并显式保存”解释边界，不展示伪造聊天截图，不暗示云端托管。
- Project 页面以“获取、构建与参与开放项目”为主线，中文导航使用“项目与平台”，英文导航保持 Project。首屏直接说明平台与获取路径，随后依次排列平台入口、Windows 安装组件、文件格式、源码构建、GitHub Issues 和 GPL v3，不再以抽象的“可检查工作区”作为核心主题。
- 平台事实分为两类：Windows 当前提供 64-bit NSIS `Setup.exe`，安装器支持中英文界面及主程序、Examples、离线 Help、AI 组件选择；macOS 和 Linux 只引导访客按 GitHub 仓库指南从源码构建，不暗示存在原生安装包或发布下载。
- 源码构建要求按仓库 README 表述为 C++17 编译器、CMake 3.16+、Qt 5.12+（Widgets/Svg/Charts/LinguistTools），Eigen 3.4.0 由固定 git submodule 提供且不要求系统安装。CI matrix 的 `ubuntu-22.04`、`windows-2022`、`macos-13` 仅作为持续集成验证环境列出，不解释为仅支持这些操作系统版本，也不扩展为未经验证的平台承诺。

## 7. 导航、可访问性与性能

- 使用语义化 header/nav/main/section/figure、唯一 H1、跳转到正文链接和清晰焦点样式。
- 桌面导航显示当前页；窄屏使用可键盘操作的展开按钮，Escape 收起并归还焦点，点击链接后收起。
- Carousel 使用原生按钮、`hidden`、分页 `aria-current` 和适度的状态播报；左右键只在 Carousel 区域处理，不抢占全局滚动。
- 所有内容图片具有具体 alt；纯装饰 SVG/CSS 对辅助技术隐藏。只有中文 UI 的英文页图片在邻近 caption 说明。
- 响应式覆盖约 360、768、1280/1440px，不允许正文横向溢出；文档长表格可由自身容器滚动。
- `prefers-reduced-motion: reduce` 下关闭平滑滚动和非必要动画/位移。默认只有轻微、短促的交互反馈，无自动轮播、粒子、持续笔触动画或视频背景。
- 无 CDN、外部字体、统计、后端或新增运行依赖。图片使用明确宽高和按位置延迟加载，首屏主图优先；保留原始 PNG 画质，不为微小体积收益重压缩真实界面。
- 静态网站不新增业务 CTest 或运行期性能 profile；以资源数量/体积、干净构建、链接检查和真实浏览器渲染验证加载与布局。

## 8. 验收与自我审读

1. 从不存在或空的临时输出目录完整执行 `build-website.sh`，再运行 `check_website.py`；确认源目录没有生成物。
2. 在真实 Edge/Chrome 检查英文和中文首页、Modeling、Examples、Documentation、AI、Project；桌面和移动宽度均无横向溢出、控制台错误或本地资源 404。
3. 操作移动导航、首页上一张/下一张/分页和左右键，确认边界按钮、当前位置和焦点正确；语言切换落在同名页。
4. 检查完整 User Guide、Modeling Reference、章节目录、双语切换和示例 QDS 链接；确认共享页眉与离线 Help 独立构建均有效。
5. 模拟 reduced-motion，确认无平滑滚动和持续动画；键盘检查跳转正文、导航、Carousel 和可见焦点。
6. 审读中文是否仍有营销套话、工程师式压缩句、没有证据的功能长列表或重复文档；核对英文不是逐句机械翻译，且两种语言表达相同事实边界。
7. 更新 `NEWS.md` 与架构索引。完成后停止等待审核，不提交、不合并、不推送。

## 9. 非目标

本轮不修改生产代码、模型语义、仿真功能、QDS 示例内容、AI Schema 或安装器；不重写 User Guide/Modeling Reference 正文；不新增在线仿真、账户、云端 AI、下载统计或发布管理；不为静态展示页引入前端框架、包管理器或另一套文档生成系统。

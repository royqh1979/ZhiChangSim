# About 对话框设计

## 1. 目标与参考边界

新增应用 About 对话框，集中展示产品身份、当前完整版本、Qt 运行库、项目主页和 GPL v3 许可说明。参考 RedPanda-C++ 的独立对话框与信息分组，但不复制其 UI 文件、品牌、版权信息或构建时间字段。

版本只读取 `QCoreApplication::applicationVersion()`，直接使用应用版本号设计建立的完整版本；About 不包含 `AppVersion.h`，不重新查询 Git 或维护第二份版本字符串。

## 2. 入口与生命周期

- 主菜单末尾新增 `Help`，顺序固定为 File、Edit、View、Model、Simulation、Tools、Help。
- Help 当前依次为 User Guide、Modeling Language Reference、分隔符和 `About ZhiChangSim...`；About 对象名为 `aboutAction`，位于分隔符之后，不新增工具栏按钮或 About 默认快捷键。文档入口见 [中英文用户指南、参考手册与 Help 入口](user-documentation.md)。
- Action 使用 `QAction::AboutRole`，在 macOS 可遵循系统 About 位置，Windows 保持 Help 菜单入口。
- 点击后以 MainWindow 为 parent 创建栈上模态 `AboutDialog` 并执行；关闭返回后自动析构，不在 MainWindow 保存长期指针，也不加入 Panels/Toolbars 或布局持久化。
- About 不修改 Document、选择、Lock、undo/redo、Run、QSettings 或仿真会话。

## 3. 内容与布局

采用 Qt Widgets 代码布局，不引入 `.ui` 文件或新的资源依赖：

```text
About ZhiChangSim
┌────────────────────────────────────────┐
│ ZhiChangSim                            │
│ Version: <完整版本>                    │
│ A system dynamics modeling and simulation application. │
│ Built with Qt <运行时 qVersion()>      │
│ Project: <可点击 GitHub 地址>          │
│ ┌ License ───────────────────────────┐ │
│ │ 只读 GPL v3 标准许可说明，可滚动   │ │
│ └────────────────────────────────────┘ │
│                              Close     │
└────────────────────────────────────────┘
```

- 标题使用较大粗体，其余信息使用普通界面字体；外边距和间距沿用当前对话框风格，不做像素级布局测试。
- 项目地址固定为 `https://github.com/royqh1979/ZhiChangSim`，QLabel 使用富文本链接并启用 `openExternalLinks`，不自行执行 shell 或浏览器命令。
- License 分组使用只读 `QPlainTextEdit`，展示 GPL v3 标准三段说明及 `<https://www.gnu.org/licenses/>` 指引。法律文本保留英文原文，不作为营销介绍改写；分组标题和按钮正常翻译。
- Close 使用 `QDialogButtonBox::Close`，关闭等价于 reject；Escape、窗口关闭按钮具有同样结果。
- 对话框按内容提供紧凑初始尺寸，许可区可滚动，窗口允许调整大小；不固定像素高度或依赖屏幕坐标。

## 4. 首版非目标

- 不显示构建日期、时间、编译器、CPU 架构或 Git 哈希。
- 不增加检查更新、下载、错误报告、系统信息复制或第三方 Credits 列表。
- 不虚构版权持有人、公司、主页或捐赠链接。
- 不新增应用图标资源，不复制 RedPanda 的图标或许可文本文件。

## 5. 测试与性能验收

- 扩展菜单组织测试，验证 Help 位于 Tools 后且 About Action 属于 Help。
- 通过真实 `aboutAction` 打开模态对话框，断言窗口标题、非空完整版本、运行时 Qt 版本、固定项目链接、外部链接行为、只读且非空的 GPL 文本。
- 设置一份已知 `QCoreApplication::applicationVersion()` 后验证显示完全一致，并在测试结束恢复原值，证明没有第二份版本来源。
- Close 与 Escape 均能关闭；打开和关闭不改变 Document 修订、undo 数量、Lock 或 Run 状态。
- 更新 TS 中文翻译，确保没有 unfinished 项；更新 `NEWS.md`。
- 在现有 Release `profile-editor` 增加 `about_dialog` 构造场景，记录轮数、总耗时、归一化耗时及版本/Qt/链接校验计数，审查重复资源读取或动态版本计算；不为静态文本另建独立 profile 工具。
- 完成 Release 后 Debug 全量回归，自审后停止等待审核，不自动提交、合并或推送。

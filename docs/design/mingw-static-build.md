# MinGW 静态 Windows NSIS 安装包构建设计

状态：NSIS 迁移、发行 README、静态构建与 7z 解包验收已实现；真实系统安装/升级/卸载与三档 DPI 人工界面验收待明确授权环境。参考 RedPanda-Cpp `packages/mingw/build-qt5.sh` 与 `platform/windows/installer-scripts/redpanda.nsi`：显式 MinGW/静态 Qt、Release `-static`、暂存目录、NSIS MUI、多语言和输出目录。新目标是单个中英文可选 Setup.exe，不同时维护 MSI 与 NSIS 两套安装器。

## 1. 目标与边界

保留现有 `scripts/msys/build-static.sh` 的静态构建与 PE 检查，交付流程调整为：

1. MinGW + 静态 Qt 构建 GUI/AI Release；
2. MkDocs 生成中英文离线站点；
3. `cmake --install` 生成唯一权威载荷暂存目录；
4. NSIS 编译一个 `ZhiChangSim-<完整版本>-win64-setup.exe`。

安装包根目录包含两个 exe、LICENSE、面向最终用户的 `README.md`、正式 examples/伴生数据、通用 modeling skill 和中英文人类文档。开始菜单创建 GUI 与卸载入口，不默认创建桌面快捷方式。安装界面启动时选择中文或 English，默认跟随系统语言；选择只改变安装器 UI，不改变双语载荷。

非目标：继续输出 MSI、WiX/Burn、32 位或交叉构建、代码签名、自动下载工具、文件关联、自动更新、自动安装生成的 Setup.exe。企业 MSI/组策略部署如未来需要应独立评审，不保留平行 CPack WIX 出口。

## 2. 工具与命令

```bash
scripts/msys/build-static.sh \
  --qt-dir <STATIC_QT_PREFIX> \
  --mingw-dir <MINGW_PREFIX> \
  --makensis <MAKENSIS_EXECUTABLE> \
  --python <PYTHON_EXECUTABLE> \
  [--build-dir <DIR>] [--output-dir <DIR>] \
  [--clean] [--jobs <N>]
```

- `--makensis` 可由 PATH 中的 makensis 替代；本机已确认 `C:/msys64/mingw32/bin/makensis.exe` 为 NSIS 3.10。
- `--python` 默认从 PATH 查找。文档依赖由 `docs/requirements.txt` 固定版本，构建前检查 MkDocs、Material 和 static-i18n；缺依赖明确失败，不自动 pip install。
- 移除 `--wix-dir` 与 `--pandoc`，不保留无效兼容参数。默认构建目录和 dist 输出目录不变，--clean 路径门禁不变。

## 3. 构建与暂存流程

1. 保留 MinGW Makefiles、显式编译器、Release、`CMAKE_EXE_LINKER_FLAGS=-static` 和 BUILD_TESTING=OFF。
2. 只构建 zhichangsim 与 zhichangsim-ai，objdump 拒绝 Qt/GCC/libstdc++/winpthread 动态运行时依赖。
3. 用固定 Python 环境执行 MkDocs，生成完整离线站点到 `<build>/docs`。
4. 执行 `cmake --install <build> --prefix <build>/package`。两个 exe、LICENSE、发行 `README.md`、docs/examples/skills 的文件清单只由 CMake install 规则定义。
5. 对暂存 exe 再检查 PE 依赖，并验证发行 README、文档链接与示例伴生文件。
6. 从暂存文件实际路径自动生成逐文件 Delete 与非递归 RMDir 卸载 include，按 Main/Examples/Help/AI 四组宏输出，避免维护第二份手工卸载清单；每组只包含该组件能够写入的文件和目录。
7. 调用 makensis，传入完整版本、最终文件名、暂存目录和卸载 include。NSI 按组件消费暂存文件：Main 复制 GUI exe、LICENSE 与发行 README，Examples/Help 分别复制对应目录，AI 复制 AI exe 与 modeling skill；不得再用一个 `File /r` 绕过组件选择。

## 4. NSIS 界面、语言与卸载

新增 `packaging/windows/ZhiChangSim.nsi` 及必要的语言/辅助 include：

- `Unicode True`、`ManifestDPIAware true`、MUI2、LZMA solid、安装/卸载图标使用现有应用 ICO。
- 英文安装/卸载页使用 `SetFont /LANG=${LANG_ENGLISH} "Segoe UI" 12`，中文页使用 `SetFont /LANG=${LANG_SIMPCHINESE} "Microsoft YaHei UI" 12`，显式覆盖 SimpChinese NLF 自带的宋体 9pt；MUI 标题沿用其加粗样式。100%、125%、150% DPI 下检查欢迎、许可、目录、进度、完成和卸载页面无截断。
- 注册 English 与 SimpChinese MUI 语言。LangDLL 插件没有字体接口，启动选择使用安装向导首项标准自定义页面，在受支持的页面生命周期内创建 nsDialogs 控件并显式应用 Microsoft YaHei UI 12pt；提供中英文标题、说明及 English/简体中文选项，继续使用 NSIS 原生下一步/取消按钮。默认跟随系统 UI 语言，保留既有 InstallerLanguage 注册表记忆、静默安装跳过和取消中止语义。独立小对话框与自定义大字体的组合需要另行设计专用 Win32 对话框组件，不把 nsDialogs 强行用作模态对话框；自定义 LangString 分别提供 1033/2052，不在 C++ 或 NSI 中混用机器翻译文本。
- 用户可见产品名由统一 `ProductName` LangString 提供：English 为 `ZhiChangSim`，SimpChinese 为“知常仿真”。`Name`、`BrandingText`、MUI 默认 `^NameDA` 页面、Section、Windows 卸载显示名和开始菜单快捷方式都引用该值，中文界面不得残留英文产品名；卸载快捷方式另有对应语言的完整名称。`ZhiChangSim.exe`、`zhichangsim-ai.exe`、安装目录、注册表键和安装包文件名是稳定技术标识，不做翻译。
- 卸载器通过 MUI 的 installer-language 获取机制沿用安装语言，不再次无意义地询问。
- 组件页位于许可页之后、目录页之前，提供 Main Program、Examples、Offline Help Documentation 和 AI Application 四项及本地化说明。Main 为 `SectionIn RO` 必选；三个可选项默认勾选，静默安装保持既有完整载荷。AI 组件包含 `zhichangsim-ai.exe` 与 `skills/zhichangsim-modeling`，不创建额外开始菜单入口；Examples 与 Help 可独立选择。
- 发行 README 始终随 Main 安装，并明确可选组件只有选择后才存在；未安装 Help 时 F1 沿用现有缺失诊断，未安装 Examples/AI 不承诺对应文件入口。升级仍先受控移除旧载荷，再按本次组件选择安装，不隐式记住旧选择。
- 可选组件安装时分别写入 `InstalledExamples`、`InstalledHelp`、`InstalledAI` 注册标记。卸载按 Main/Examples/Help/AI 四组生成宏，只在对应标记存在时执行该组；Main 始终执行。这样未安装组件的载荷路径不会被触碰，各组件目录只非递归清理。开始菜单与卸载器本身始终属于 Main。
- 保持 per-machine 默认安装语义，写入标准 Uninstall 注册信息、DisplayVersion/DisplayIcon/InstallLocation 和静默卸载命令；安装版本使用统一应用版本元数据。
- 升级时识别同一产品的旧安装并受控卸载旧载荷；用户模型、Run 目录和配置不作为安装载荷删除。
- 卸载只删除安装器实际写入的文件与快捷方式，不能用 `RMDir /r $INSTDIR` 清空用户可能复用的整个目录。

## 5. 验证与 Profile

- 静态：bash/NSI 语法、未知选项、缺少工具、路径门禁和暂存目录非空；任何文档或 PE 失败不得生成 Setup.exe。
- 载荷：参考 RedPanda 的 7z 解包方式，在任务临时目录解出 Setup.exe，不注册应用；核对两个 exe、根目录发行 README、docs/examples/skills、PE 静态依赖、全部相对文档链接与 AI 启动。
- UI：真实安装器人工验证启动语言选择、系统默认、中文/英文切换、12pt 字体和三档 DPI；随后在明确授权的临时安装场景验证安装、开始菜单、升级和卸载，不把自动系统注册作为普通构建测试。
- 纯安装脚本/载荷调整不重复业务全量；若改变应用 Help 或资源代码，只运行对应专项与项目要求的最终回归。
- Profile 记录 configure、compile/link、PE、MkDocs、暂存、makensis 分阶段耗时，以及载荷文件数、文档页数和 Setup.exe 字节；结果更新 `docs/profile/mingw-static-build.md`，无证据不优化生产代码。

完成后同步 README/README_CN、NEWS、架构索引和用户文档设计，删除 MSI/WiX 专用说明与依赖。设计评审通过后才实施；不自动提交、合并或推送。

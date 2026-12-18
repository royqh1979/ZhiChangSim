# MinGW 静态 Windows MSI 构建脚本设计

状态：已实现。参考 RedPanda-Cpp 当前 `packages/mingw/build-qt5.sh` 的显式工具链、Release 配置、`-static` 链接和产物检查思路；最终交付物按用户要求由独立 exe 调整为 MSI 安装包。

## 1. 目标与边界

新增 `scripts/msys/build-static.sh`，在 Windows 的 MSYS2/Git Bash Bash 环境中，使用调用者提供的 MinGW-w64、静态 Qt 5 和 WiX Toolset v3：

1. 构建静态 `ZhiChangSim.exe` 与 `zhichangsim-ai.exe`；
2. 检查真实 PE 运行时依赖；
3. 通过项目正式 install/CPack WIX 配置直接生成一个 `.msi`。

MSI 安装 GUI 与 AI 两个 exe、GPL `LICENSE`、通用 modeling skill、用户运行示例及中英文离线文档，创建 ZhiChangSim 开始菜单文件夹和 GUI 快捷方式；AI 不创建快捷方式。默认不创建桌面快捷方式。文档结构、示例驱动规则和 Help 入口见 [中英文用户指南、参考手册与 Help 入口设计](user-documentation.md)。Qt、C++ 标准库、GCC 运行时和 winpthread 静态进入 exe；Windows 系统 DLL 保持正常动态依赖。

非目标：下载或安装 MSYS2/MinGW/Qt/WiX/Pandoc、编译 Qt、32 位或交叉构建、WiX v4+、ZIP/7z/NSIS、代码签名、自动更新子模块、通用 `windeployqt`、自动安装生成的 MSI。脚本不提交本机路径，不要求工作区干净，直接构建当前源码。

## 2. 命令与目录

```bash
scripts/msys/build-static.sh \
  --qt-dir <STATIC_QT_PREFIX> \
  --mingw-dir <MINGW_PREFIX> \
  --wix-dir <WIX_V3_PREFIX> --pandoc <PANDOC_EXECUTABLE> \
  [--build-dir <DIR>] [--output-dir <DIR>] \
  [--clean] [--jobs <N>]
```

- `--qt-dir`、`--mingw-dir` 必填；`--wix-dir` 可由已设置的 `WIX` 环境变量替代。所有路径使用 Bash/MSYS 可识别形式，包含空格时由调用者正确引用。
- 默认构建目录为源码根目录 `build-mingw-static-release/`，默认 MSI 输出目录为 `dist/`；两者均不进入 git。
- 默认增量构建。`--clean` 只删除明确指定的构建目录，不删除输出目录或旧 MSI；删除前拒绝空路径、源码根目录和文件系统根目录。
- `--jobs` 只接受正整数，缺省使用 `nproc`，没有 `nproc` 时由 CMake 决定并行度。
- 脚本可从任意当前目录启动，通过自身位置确定源码根目录；`--help`、未知参数和缺少参数值有明确结果。

## 3. 工具链与构建流程

1. 使用 `set -euo pipefail`，检查 `cmake`、`cpack`、MinGW `g++.exe`、`mingw32-make.exe`、`objdump.exe`、Qt `qmake.exe` 和 WiX v3 `candle.exe/light.exe`。
2. 只在构建命令环境中前置 MinGW、Qt 与 WiX 的 `bin`，不安装包、不修改注册表或永久环境变量。
3. 使用 `MinGW Makefiles`，显式设置 `CMAKE_MAKE_PROGRAM`、`CMAKE_CXX_COMPILER`、`CMAKE_PREFIX_PATH`、`CMAKE_BUILD_TYPE=Release`、`BUILD_TESTING=OFF` 和 `CMAKE_EXE_LINKER_FLAGS=-static`。
4. 只构建 `zhichangsim` 与 `zhichangsim-ai`，不借 MSI 脚本构建测试或 Profile 目标。
5. 对两个真实 PE 文件执行 `objdump -p`，收集 `DLL Name`。出现 `Qt5*.dll`、`libgcc*.dll`、`libstdc++*.dll` 或 `libwinpthread*.dll` 时立即失败，不进入打包；KERNEL32、USER32、GDI32、msvcrt 等系统 DLL 不作为失败。
6. 调用 `cpack -G WIX` 和构建目录生成的 `CPackConfig.cmake`，直接在输出目录生成 `ZhiChangSim-<完整应用版本>-win64.msi`。脚本不再复制一套独立 exe 作为交付物。

## 4. 正式安装与 MSI 元数据

项目新增独立 Windows Packaging CMake 文件，由根 CMakeLists 引入，统一提供 install 与 CPack 配置，不让 Bash 脚本临时拼接另一份文件清单：

- 两个 Runtime 目标与 `LICENSE` 安装到同一应用目录；`skills/zhichangsim-modeling/SKILL.md` 保持通用 skill 目录结构，examples 只安装 QDS、伴生数据和说明，生成的中英文 HTML/CSS 安装到 docs。安装规则是 MSI 文件清单的唯一权威来源。
- ProductName 为 ZhiChangSim，使用项目统一版本元数据；文件名包含完整应用版本和 win64，MSI ProductVersion 使用 CMake 项目语义版本。
- 设置固定、项目专有的 UpgradeCode，不能每次构建随机变化；ProductCode 由 CPack/WiX 按版本管理。后续版本可沿用同一 UpgradeCode 实现替换升级，本期不额外设计自动下载更新。
- 使用现有应用 ICO 作为 Add/Remove Programs 图标，开始菜单只注册 GUI。
- 默认采用 CPack WIX v3 的 per-machine/InstallDir 界面，不自定义另一套 WXS 模板，不引入 MSI 专用平行构建系统。
- Packaging 配置只在 Windows 启用，不改变 Linux/macOS 现有构建。

## 5. 验证与 Profile

- 静态检查：`bash -n`、`--help`、未知选项、缺少必填目录、无效 jobs、清理路径门禁；错误场景不得配置或生成 MSI。
- 本机实际干净构建使用已登记的独立 Release 构建目录，不能复用或破坏日常测试构建。成功后重新用 `objdump` 独立核对两个暂存 exe，并运行 `zhichangsim-ai --help` 验证基本启动。
- 验证 MSI 非空且只有一个预期产物；在任务临时目录执行 `msiexec /a` 管理安装以提取载荷，不注册正式应用。核对两个 exe 与 LICENSE，再对提取的 exe 重跑 PE 依赖检查和 AI 启动。正常 per-machine 安装、快捷方式和卸载需要后续人工验收，不由脚本擅自修改系统。
- GUI 现有 Release 后 Debug 全量回归仍分别执行 `all-test-targets` 与 `ctest --output-on-failure`，证明 install/CPack 配置没有影响正常工程。
- Profile 采用同一干净构建命令，分别记录 configure、compile/link、PE 检查与 CPack 耗时，以及编译/链接步骤数、载荷文件数和 MSI 字节数。只用于发现重复配置、重复构建或多余复制，不在没有证据时调整生产代码；结果写入 `docs/profile/mingw-static-build.md`。

完成后更新 README 的 MSI 构建入口、Source Layout、`.gitignore`、架构文档索引和 NEWS。本机当前没有 WiX；实际 MSI 验证需要调用者提供 WiX v3 路径，脚本只给出明确错误，不静默下载。实现与验证结束后停止等待审核，不自动提交、合并或推送。

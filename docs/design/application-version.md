# 应用版本号设计

## 1. 目标与现状

为应用建立唯一、可见且可供后续 About 对话框复用的版本号。参考 RedPanda-C++，版本由显式维护的基础版本和可选的 Git 提交数构建号组成，并同时进入应用标题与 Windows 可执行文件属性。

原实现分别在根 `CMakeLists.txt` 和 `main.cpp` 维护版本字符串，主窗口标题不显示版本。当前基础版本确定为 `0.9.0`，不引入另一份版本文件。

## 2. 版本语义

- 基础版本唯一来源于根 CMake `PROJECT_VERSION`，格式为主版本.次版本.修订号。
- 在 Git 工作区且可执行 Git 时，使用 `git rev-list HEAD --count` 得到非负整数构建号；完整显示版本为 `<PROJECT_VERSION>.<build>`，例如 `0.9.0.1234`。
- 从源码归档构建、没有 `.git` 或没有 Git 可执行程序时，不使配置失败；完整显示版本回退为 `<PROJECT_VERSION>`。
- Windows `FILEVERSION` 必须始终是四个非负整数：有构建号时使用 `major,minor,patch,build`，无构建号时使用 `major,minor,patch,0`。`FileVersion` 使用同一四段数字；`ProductVersion` 使用完整显示版本。
- 构建号只用于标识构建先后，不进入 Document、QDS、Run、设置、撤销栈或模型诊断。不同构建号不改变模型结果。
- 本期不加入预发布后缀、Git 哈希、构建日期或脏工作区标记，避免形成多套现成版本语义。

## 3. 配置与代码边界

根 CMake 负责取得构建号并生成完整显示版本。对 `.git/HEAD`、当前分支引用和 `packed-refs` 建立 `CMAKE_CONFIGURE_DEPENDS`，使普通提交后增量构建能够更新构建号；没有 Git 元数据时跳过这些依赖。

`src/app/AppVersion.h.in` 由根 CMake `configure_file()` 生成到应用构建目录，只提供完整显示版本常量。生成头不进入源码仓库；`qds-editor` 与 `qds-ai` 使用同一构建目录，所有消费者包含同一个 `AppVersion.h`，不再复制版本字符串。

- `main.cpp` 用生成常量调用 `QCoreApplication::setApplicationVersion()`。
- MainWindow 标题改为 `<document>[*] - ZhiChangSim <full-version>`，继续使用既有文档名和修改标记更新路径。
- 后续 About 对话框直接读取 `QCoreApplication::applicationVersion()`，不再次包含生成头或自行拼接构建号。
- AI MCP `serverInfo.version` 使用同一生成常量，返回完整应用版本，不维护独立服务器数值版本；领域协议仍使用各自 `qds.ai-*` 版本标识。
- Windows 使用单独配置的 `.rc` 文件写入版本资源，只加入 `zhichangsim` 可执行目标，不进入 Core、I/O 或静态 Editor 库。资源包含 ProductName、FileDescription、InternalName、OriginalFilename、FileVersion 和 ProductVersion，不虚构公司或版权持有人。

## 4. 处理流程

```text
根 CMake PROJECT_VERSION
        +
可选 Git 提交数
        ↓
完整显示版本 / Windows 四段数字版本
        ↓
AppVersion.h + Windows 版本资源
        ↓
QCoreApplication / MainWindow 标题 / 后续 About / AI MCP serverInfo
```

版本计算只发生在 CMake 配置期。运行期不启动 Git、不读取 `.git`、不解析 JSON，也不维护可修改的版本状态。

## 5. 非目标

- 不制定发布节奏。
- 不实现 About 对话框；它作为下一项独立功能复用本设计。
- 不增加更新检查、下载或命令行 `--version`；NSIS 安装包只复用上述版本元数据，不建立另一套安装包版本。
- 不引入 RedPanda 的 `version.json` 或提高 CMake 最低版本；当前 `PROJECT_VERSION` 已足够表达基础版本。

## 6. 验证

- Qt Test 验证生成版本以 `PROJECT_VERSION` 为基础、格式合法，MainWindow 标题包含同一完整版本并保留文档名和修改标记；真实 MCP initialize/discover 的 serverInfo.version 等于同一生成常量。
- Release、Debug 均构建真实 `zhichangsim` 并执行全量回归。
- Windows 构建后读取可执行文件版本属性，核对四段 FileVersion、完整 ProductVersion、文件名和产品名；源码归档回退由配置逻辑保证，不伪造另一套运行期分支。
- 性能审查复用现有 `profile-editor` 主窗口场景，确认版本处理全部在配置期完成，运行期没有 Git 调用、文件读取或重复版本解析；不增加只给常量拼接计时的独立 profile。
- 更新 `NEWS.md`，提交前审查生成头、RC 文件和构建产物均未进入源码仓库。

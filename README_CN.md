# 知常仿真（ZhiChangSim）

[English README](README.md)

## 名称与目标

“知常”取自《道德经》：“知常曰明，不知常，妄作凶。”其中，“常”可理解为事物相对稳定的规律；“知常”强调先认识规律，再采取行动，避免在缺乏理解时贸然干预。

知常仿真是一款跨平台系统动力学建模与仿真应用，采用 C++17、Qt 5 Widgets 和 CMake，以 QDS 为原生模型格式，支持 XMILE 1.1 导入/导出及兼容 MDL 模型导入，许可证为 GPL v3。

## 主要功能

- 存量、流量、变量、云团、注释、因果连接和环标记绘图，支持撤销/重做、剪贴板、对齐、路径编辑、模型诊断、多视图与图层。
- 模型参数、数值/查表混合参数面板、实时仿真、交互式干预、保持/取消保持和不可变快照。
- 标量与数组模型、Euler/RK4、命名 `.qdsrun` 持久化、结果表格、多 Run 图表、原因图和当前 Run 参数比较。
- 因果树/使用树及 PNG 导出、因果链、回路分析和单位检查。
- 蒙特卡洛输出分布、数值与查表分类敏感性分析、可复现设计与运行种子。
- 时间输入、随机分布、查表、数组、延迟、队列、财务和受限代数求解函数。
- 原始、派生和外部数据，支持 CSV/TAB/TXT 与 DAT 输入及明确缺失值规则。
- 宏、边界检查、条件断言、中英文界面和双语离线用户/建模语言文档。
- 无窗口 `zhichangsim-ai` MCP 应用，可在授权工作区建模、校验、运行分析和输出静态模型图。

完整需求见 [requirement.md](requirement.md)，当前架构与模块约定见 `docs/design/`。

## 环境要求

- CMake 3.16 或更高版本
- 支持 C++17 的编译器
- Qt 5.12 或更高版本（Widgets、Svg、Charts、LinguistTools）
- Eigen 3.4.0（以固定提交的 git submodule 随项目提供）

## 构建

```bash
git submodule update --init --recursive
cmake -S . -B build-zhichangsim-qt5-release \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_PREFIX_PATH=<QT_PREFIX>
cmake --build build-zhichangsim-qt5-release --parallel
```

如 CMake 无法找到 Qt，请通过 `CMAKE_PREFIX_PATH` 指定 Qt 安装目录。Eigen 由 `3rdparty/eigen` 子模块提供。SDXorg/test-models 作为普通项目文件包含在 `3rdparty/test-models`，无需额外下载。

### 静态 Windows 安装包

在 Windows Bash 环境中，使用 MinGW-w64、静态 Qt 5、NSIS 和 Python 构建两个应用、生成 MkDocs 双语离线站点并创建一个 Setup.exe。打包前安装固定文档依赖：

```bash
python -m pip install -r docs/requirements.txt
scripts/msys/build-static.sh \
  --qt-dir <STATIC_QT_PREFIX> \
  --mingw-dir <MINGW_PREFIX> \
  --makensis <MAKENSIS_EXECUTABLE> \
  --python <PYTHON_EXECUTABLE> \
  --clean
```

默认输出 `dist/ZhiChangSim-<version>-win64-setup.exe`。安装器可选择简体中文或 English，包含两个应用、面向用户的 README、双语文档、正式示例及伴生数据和 AI modeling skill。脚本检查真实 PE 导入，拒绝 Qt、GCC、libstdc++ 或 winpthread 动态运行时依赖；通过 `cmake --install` 生成唯一载荷暂存目录，但不会执行生成的安装器。`--build-dir`、`--output-dir` 和 `--jobs` 可覆盖其它默认值，工具不会自动下载或安装。

## 示例

`examples/` 提供带业务背景、操作步骤和预期结果的可运行 QDS 模型。建议从 `teacup.qds` 的交互参数控制或 `workforce-inventory.qds` 的完整建模分析流程开始。因果树、因果链、原因图和 PNG 导出操作也已写入示例说明。详见 [examples/README.md](examples/README.md)。

## 测试

```bash
cmake --build build-zhichangsim-qt5-release --target all-test-targets --parallel
ctest --test-dir build-zhichangsim-qt5-release --output-on-failure
```

可使用领域测试程序加 `--suite` 和可选测试函数诊断单项。修改 XMILE 导入时，配置 `QDS_ENABLE_XMILE_CORPUS_TESTS=ON` 并运行完整 `io-xmile-corpus`。性能工具及命令见 [docs/profile/README.md](docs/profile/README.md)。

文档与安装载荷专项检查：

```bash
scripts/docs/build-site.sh --python <PYTHON_EXECUTABLE> --output-dir <BUILD_DIR>/docs
python scripts/docs/check_documentation.py <PACKAGE_ROOT>
python scripts/docs/check_ai_schemas.py <SOURCE_ROOT>
```

## AI 建模应用

构建 `zhichangsim-ai` 目标，启动无窗口 MCP stdio 服务：

```bash
zhichangsim-ai --workspace-root /path/to/authorized/workspace
```

服务支持 MCP 2025-11-25 和 2026-07-28，提供 QDS 新建、打开、检查、编辑、校验和显式保存，以及普通 Run、假设分析、蒙特卡洛、敏感性、因果/回路/单位分析和静态模型视图 PNG/JPEG。28 个工具具有完整 JSON Schema，并提供内嵌中英文领域 Help。服务不显示传统界面，也不隐式保存。通用 Agent Skill 位于 `skills/zhichangsim-modeling/SKILL.md`。

## 目录结构

```text
src/app/                 Qt Widgets 应用和图形编辑器
src/core/                独立模型与仿真核心
src/io/                  QtCore 文档与外部数据 I/O
src/document/            共享 DocumentEditor、历史和文件生命周期
src/analysis/            共享普通 Run 协调与取消
src/render/              GUI/AI 共用静态模型图绘制
src/ai/                  无窗口 MCP 应用、Help 与工具 Schema
cmake/                   Windows install 暂存规则
packaging/               发行 README 与 NSIS 安装器
scripts/msys/            MinGW 静态 Release 与 NSIS 构建入口
scripts/docs/            MkDocs 站点生成与离线链接检查
examples/                正式 QDS、伴生数据与操作说明
docs/guide/              双语文档源文件
docs/design/             架构与模块设计
docs/ai-help/            AI 内嵌精简主题
translations/            Qt Linguist 源文件
3rdparty/test-models/    固定 SDXorg 测试模型
3rdparty/eigen/          固定 Eigen 3.4.0 子模块
```

## 许可证

本项目依据 [GNU General Public License v3](LICENSE) 发布。

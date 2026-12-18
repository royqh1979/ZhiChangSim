# 知常仿真 / ZhiChangSim

## 中文说明

知常仿真是一款系统动力学建模与仿真应用，支持存量流量和因果回路建模、实时与交互式仿真、命名 Run、蒙特卡洛、敏感性分析以及模型结构检查。

### 开始使用

1. 从开始菜单启动 **知常仿真**。
2. 如果安装了离线帮助文档，按 **F1** 打开[用户指南](docs/zh-CN/user-guide.html)，或阅读[建模语言参考](docs/zh-CN/modeling-reference.html)。
3. 如果安装了示例模型，通过**文件 → 打开**选择 [teacup.qds](examples/teacup.qds)，体验参数滑块和实时仿真。
4. 打开 [workforce-inventory.qds](examples/workforce-inventory.qds)，体验反馈、因果图、多 Run 和分布分析。更多业务背景与预期结果见[示例说明](examples/README.md)。

完整模型、布局和设置保存在 `.qds` 中。每个命名 Run 独立保存为 `.qdsrun`，不嵌入 QDS；结果目录可在仿真设置中配置。外部数据示例需要保留伴生 CSV 文件的相对位置。

### 无界面 AI 应用

选择 **AI 应用程序**组件后，会安装 `zhichangsim-ai.exe` 和建模 skill。它是 MCP stdio 服务，不显示传统窗口。必须由兼容的 MCP 宿主启动，并显式授权工作区：

```text
zhichangsim-ai.exe --workspace-root <已授权目录>
```

AI 可以创建、打开、编辑、校验和保存 QDS，执行普通 Run、蒙特卡洛、敏感性和模型解释，并输出静态模型视图 PNG/JPEG。它不会隐式保存。`skills/zhichangsim-modeling/SKILL.md` 可安装到兼容的 AI 宿主；内置 Help 和工具 Schema 由应用本身提供。

### 安装、卸载与许可

安装器启动时可选择中文或 English；语言选择只影响安装界面。组件页中主程序必选，示例模型、离线帮助文档和 AI 应用程序可选，默认全部安装；离线帮助同时包含中英文。默认安装到当前机器的 Program Files，并创建应用与卸载开始菜单入口。通过 Windows“已安装的应用”或开始菜单卸载，不会把用户模型和 Run 目录作为安装载荷删除。

本应用依据 [GNU General Public License v3](LICENSE) 发布。项目地址：https://github.com/royqh1979/ZhiChangSim

## English

ZhiChangSim is a system dynamics modeling and simulation application with Stock–Flow and causal-loop editing, Live and Interactive simulation, immutable named Runs, Monte Carlo, Sensitivity, and model-structure analysis.

### Getting started

1. Start **ZhiChangSim** from the Start menu.
2. If Offline Help Documentation is installed, press **F1** for the [User Guide](docs/en/user-guide.html), or open the [Modeling Language Reference](docs/en/modeling-reference.html).
3. If Examples are installed, use **File → Open** to open [teacup.qds](examples/teacup.qds) and explore parameter Sliders and Live simulation.
4. Open [workforce-inventory.qds](examples/workforce-inventory.qds) for feedback, causal graphs, multiple Runs, and distribution analysis. See the [example guide](examples/README.md) for backgrounds and expected results.

QDS stores the complete model, layout, and settings. Each named Run is stored separately as `.qdsrun`, not inside QDS; the results directory is configurable in Simulation Settings. Keep companion CSV files beside examples that use external Data.

### Headless AI application

The **AI Application** component installs `zhichangsim-ai.exe` and the modeling skill. It is an MCP stdio server with no traditional window. Start it from a compatible MCP host with an explicitly authorized workspace:

```text
zhichangsim-ai.exe --workspace-root <authorized directory>
```

AI tools create, open, edit, validate, and save QDS; run ordinary, Monte Carlo, Sensitivity, and model analyses; and export static model-View PNG/JPEG. Nothing is saved implicitly. Install `skills/zhichangsim-modeling/SKILL.md` in a compatible AI host; versioned Help and complete tool Schemas are provided by the application.

### Installation, removal, and license

The installer offers Chinese or English at startup. This changes installer text only. The Main Program is required; Examples, Offline Help Documentation, and AI Application are optional and selected by default. Offline Help contains both languages. The default per-machine installation creates Start-menu entries for the application and uninstaller. Remove it through Windows installed apps or the Start menu. User models and Run directories are not treated as installation payloads to delete.

ZhiChangSim is distributed under the [GNU General Public License v3](LICENSE). Project: https://github.com/royqh1979/ZhiChangSim

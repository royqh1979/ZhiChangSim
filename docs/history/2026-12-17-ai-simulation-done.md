# AI 普通 Run 共享协调层重构计划

创建时间：2026-12-17 23:34:34 +0800

状态：已完成。共享 RunCoordinator、GUI 普通 Run 迁移、AI Run Store/MCP 工具、专项测试和 Profile 均已实施，Release、Debug 全量 CTest 均为 62/62。总体范围见 [AI 仿真与后续分析实施计划](../design/ai-simulation.md)。

## 1. 问题与目标

当前 Core 提供同步 SimulationRunner，GUI SimulationController 还负责普通 Run 的 Plan/DataOptions/LookupValues 缓存、外部分析快照、SimulationRunRequest、QThread Worker、取消和 generation。AI 若复制这些逻辑会形成第二套执行语义，若链接整个 Controller 则引入 RunCatalog/Live/Interactive 和 GUI 状态。

目标是抽出无 UI 的普通 Run 协调层，使 GUI Named Run 与 AI run_simulation 对同一模型和输入共享：

- 有效 Plan 缓存身份和编译；
- 每分析外部数据快照和每 Run 派生 Data；
- Literal/Lookup/seed 覆盖；
- Worker 取消、代际和不可变结果发布。

GUI 保留 Named Run/RunCatalog、Live/Interactive、Workbench 和展示；AI 保留内存 runId 和 MCP 投影。

## 2. 范围

1. 建立 QtCore 运行协调组件及不可变 Request。
2. 迁移 GUI 普通 Named Run 的准备、Worker、取消和结果发布。
3. AI Document Service 增加普通 Run、内存 Run Store、describe/list/get/delete。
4. 有效 SimulationSettings 覆盖进入 Plan 缓存键；参数/Lookup/seed 不重编。
5. MCP 在 Worker 运行期间继续读取标准取消；每文档一个活动 Run。
6. 测试、Profile、Release 后 Debug 全量回归后提交。

## 3. 非目标

- 不迁移 Live、Interactive、Sensitivity 或 Experiment。
- 不实现 AI Monte Carlo/Sensitivity、Snapshot、RunCatalog 自动持久化或图表。
- 不改变 Euler/RK4、随机流、派生 Data 或 NA 语义。
- 不允许 Worker 持有/修改 DocumentEditor。
- 不在无真实进度时伪造百分比。

## 4. 不变量

- Run 可基于未保存 Document，但不改变 dirty/nativePath/QDS。
- Request 固定定义/Plan/Data/输入快照；后续编辑使结果 Outdated，不改历史值。
- 编译失败不发布成功 Run；取消不发布部分 Run；失败保留诊断。
- 重复 describe/get 不编译、不执行、不读取外部文件。
- 每分析外部数据只读一次，每 Run 初始化自己的派生 Data。
- AI runId 与 GUI RunCatalog ID 不混用。

## 5. 验收与 Profile

- GUI/AI 同输入时间轴和 checksum 一致，现有 Named Run/取消/销毁测试通过。
- 未保存编辑、设置/参数/Lookup/seed/断言覆盖、数组/NA、外部/派生 Data。
- 编译/初始化/运行失败、取消竞争、EOF、文档关闭和不同销毁顺序。
- 真实 QProcess run/list/describe/get/delete 与标准取消。
- Profile 记录编译、外部分析、文件读取、DataInitializer、Run 次数及准备/执行/JSON/传输 self-time、响应字节和分页复制。
- Release 后 Debug 全量通过，Profile 无重复执行证据后才提交阶段 C。

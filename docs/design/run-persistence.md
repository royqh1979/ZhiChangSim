# Run 持久化设计

状态：待评审。关联：[交互式模拟设计](interactive-simulation.md)（快照 = 命名 Run）、[可视化工作区、Run 管理与多 View 设计](visualization-workspace.md)（RunCatalog、模态管理器与逐 Chart 图例）、[参数扫描、分布计算与优化设计](parameter-experiments.md) §1.4（Run 文件同时是 Python/AI 互操作的数据源）。

## 1. 定位与范围

Vensim 语义：每个命名 Run 一个文件，Run 完成即写盘，跨会话保留并可重新加载对比。本功能为**全部命名 Run**（普通命名 Run + 交互式快照提升的 Run）提供统一持久化，不给快照单开特殊通道。

写盘范围：

- 命名 Run：完成时一次写入。覆盖同名 Run 时覆盖同名文件，但会话内使用新的 RunId。
- 交互式临时实时 Run：不落盘（拖动期每秒多次重算，写盘只产生垃圾文件）。
- 参数扫描/实验 Case：默认不落盘；需要时走显式导出或后续显式提升命名 Run。

非目标：流式写盘（本实现 Run 为毫秒级）、Run 文件的版本历史、回收站、实验配置持久化、Run 内容加密/压缩，以及为了恢复逐 Chart 图例选择而增加第二套 Run 身份元数据。

## 2. 文件格式与位置

- **格式**：UTF-8 CSV 宽表。首列 `Time`，其后每变量一列，表头使用变量的 nameKey（重命名模型元素后仍可稳定对回；displayName 可能含空格/重复，不作键）。double 以 `%.17g` 输出保证往返精度。CSV 可被 pandas/Excel/LLM 直接读取，服务互操作定位。
- **默认位置**：模型文件旁的伴生目录 `<model-file-base>.runs/`，文件名 `<run-name>.csv`（文件名做非法字符转义；Run 名允许中文，文件名保持 UTF-8）。
- **可配置**：Simulation settings 对话框新增 Results 页，每个文档可选“伴生目录（默认）”或“自定义目录”。设置保存在 `.qds` 工作区段（io::Workspace），不进入 XMILE 导出，不影响模型语义。
- **未保存文档**：没有文件路径时 Run 保持内存态，Run 管理器提示“保存文档后 Run 才会持久化”；保存文档后开始写盘（已有内存 Run 在保存时补写）。

## 3. RunCatalog、打开与加载

RunCatalog 是当前文档会话的唯一 Run 目录，统一表示：

1. **Discovered**：磁盘中已发现但未加载的文件；
2. **Loaded**：不可变 Run 已读入会话，可被 Chart 和分析对话框使用；
3. **Visible in this Chart**：由每张 Chart 独立保存，不属于 RunCatalog。

Discovered 条目也在文档会话内获得稳定 RunId，加载后使用该 RunId 注册不可变 SimulationRun。目录显示名由 RunCatalog 持有，历史 SimulationRun 内容和元数据不可变；UI 不直接把 Run 名当身份。Loaded 只表示数据驻留和可用，不再表示所有结果视图全局可见。

- 打开文档时扫描配置的 Run 目录，自动列出发现的 Run 文件，但**不自动加载**；用户在模态 Run 管理器中加载后才读入会话并出现在 Chart 图例中。
- 首次加载时各已有 Chart 默认加入该 RunId；之后逐 Chart 勾选互不联动。Unload 保留会话 RunId 和各 Chart 选择，Reload 恢复；Delete 才统一移除 RunId。
- 目录中文件的解析失败（损坏、表头与当前模型变量对不上）时该行标为不可用并显示原因，不阻止其它 Run 加载；变量名对不上的列忽略并按 nameKey 匹配现存变量，不报错失败整个文件。
- 新建/打开/reset 文档清空旧 RunCatalog 及所有 Chart 的会话 RunId 引用，再扫描新文档目录。

## 4. 模态 Run 管理器

- **入口**：Simulation → `Manage Runs...`，以及每张 Chart 图例区的 Manage Runs 按钮；同一 MainWindow 使用同一个模态 `RunManagerDialog`，不再以常驻 Datasets 面板管理 Run。
- **列表**：统一列出 Discovered 与 Loaded 条目，包含 Loaded 复选框、当前显示名、状态、过期/损坏诊断和文件路径；不提供全局“在所有图中可见”。
- **加载/卸载**：复选框只改变会话驻留状态。卸载保留磁盘文件，各 Chart 暂时移除对应图例但记住选择；重新加载恢复。
- **重命名**：RunCatalog 显示名与磁盘文件名一起改；校验沿用 Run 命名规则（去首尾空白、非空、不重名）。RunId、颜色、Chart 可见选择和历史结果内容不变。文件被外部移动或丢失时允许仅改会话名并提示文件缺失；重名文件已存在时拒绝。
- **删除**：Loaded 条目删除 = 会话移除 + 删除磁盘文件；Discovered 条目只删除文件并移除目录项。确认框明示完整文件路径；无文件 Run（未保存文档）直接移除内存。所有 Chart 和分析选择器移除该 RunId。删除不进撤销栈，确认后不可恢复。
- **刷新**：目录被外部进程改动时不自动监听；用户显式 Refresh 或下次打开文档时重新扫描，外部新增和损坏文件逐条呈现。
- **失败原子性**：文件重命名/删除失败时保留原会话条目、名称和 RunId；只有文件操作成功或文件已确认不存在时才提交对应目录变更，不以部分成功冒充完成。

RunManagerDialog 不拥有 SimulationRun、Chart 或 Scene，不直接修改 Chart visibleRunIds；所有变更经 SimulationController/RunCatalog 通知，Chart 按 RunId 自行更新。交互式临时 Run 不进入管理器；快照提升后获得全部普通命名 Run 语义。

## 5. 集成要点

- 读写放 `src/io`（新 Run 文件读写器），Core 不感知文件；`SimulationController` 在命名 Run 完成/覆盖/加载/卸载/重命名/删除时维护唯一 RunCatalog，并调用 I/O 入口。
- I/O 扫描只返回发现 DTO，不建立与 RunCatalog 平行的可写目录。Chart 只保存本图 visibleRunIds，不反写 Loaded。
- 文件失败经 `errorOccurred` 和条目诊断报告，不使已成功加载的内存结果失效；同名覆盖仍在新 Run 成功后替换文件和目录项。
- 快照提升为命名 Run 即获得本功能的全部语义，交互式设计不需要持久化特例。
- RunId 是文档会话身份，首版不写入 CSV 或 QDS；跨会话重新扫描后分配新 RunId，因此逐 Chart RunId 选择也只保留在当前会话。

## 6. 测试与 profile

- 格式：CSV 往返（特殊字符/中文 Run 名与变量名、`%.17g` 精度、空序列、NA 值）、表头与模型变量部分不匹配时的降级加载。
- 生命周期：完成写盘、覆盖新 RunId、重命名原子性、删除确认、未保存文档的内存态与保存后补写、目录缺失时自动创建。
- 管理器：模态行为、Discovered/Loaded 状态、加载/卸载/重载、重命名校验与文件缺失提示、删除后文件不存在、Refresh 外部变化、损坏文件不阻塞其它 Run。
- 图例分离：两个 Chart 独立勾选；Loaded 改变不强迫全局显示策略；改名保持 RunId 和选择，删除统一失效，Unload/Reload 恢复选择。
- profile：打开文档时含大量 Run 文件（如 200 个）的扫描与列表耗时、单个 Run 的写盘耗时、多 Chart 对 RunCatalog 变更的重建范围，Release 前台运行并记录热点与结论；完成后 Release 后 Debug 全量回归。

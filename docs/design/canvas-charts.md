# 画布 Chart 与 Flow Run 图例设计

状态：已实现，专项测试、profile、Release 和 Debug 全量回归均已通过。用户已在设计提交 `60badb0` 后授权实施，并在审核中明确 Graph 分析结果界面与独立 Canvas Chart 创建入口必须并存。本文细化 [可视化工作区、Run 管理与多 View 设计](visualization-workspace.md) 第 7 节；Run 数据与加载语义以 [Run 持久化设计](run-persistence.md) 为准。

## 1. 功能定位与范围

画布 Chart 是用户通过独立 Canvas Chart 动作主动放置、移动、调整尺寸并随 View 保存的分析对象。它把同一模型的历史 Run 放在具体构图中，与模型、注释、Loop 标记和后续 画布 Slider 面板 一起组织。Graph 分析结果界面与画布 Chart 并存：前者服务临时查看，后者服务持久构图，二者不得互相替代。

本功能包括：

- View 私有的持久 ChartDefinition、创建/删除/复制、移动与尺寸调整、undo/redo 和 QDS；
- 基于现有 Qt Charts 封装的时间序列绘图；
- 每张 Chart 独立的 Run 可见选择；
- 使用 Flow Layout 的 Run 图例区、竖向滚动和输入参数 tooltip；Manage Runs 统一由 Simulation 菜单进入；
- View 切换、Scene 重建、Run 改名/卸载/重载/删除/覆盖和文档 reset 的生命周期；
- 独立 Canvas Chart 主入口在活动 View 创建 Chart；Graph 继续打开分析结果界面，普通 Run 完成继续自动显示当前结果，但不创建新 Chart。

本功能不包括：

- 画布 Slider 面板；
- 参数实验 Case 隐式提升为命名 Run；
- Graph、Table、Causes Strip、Compare Parameters 的对话框迁移或局部 Run 选择改造；它们暂时保留现有控件，不获得画布 Chart 式图例；
- 普通 CSV 导出、非时间序列图、单 Run 多变量自定义 Graph、多 Y 轴、X 变量、数组元素挑选器、实验统计图；
- 跨会话恢复 visibleRunIds、RunPresentation、图例滚动位置或交互缩放状态。

## 2. 权威对象与状态分层

### 2.1 持久定义

Chart 使用现有 DocumentElement/ViewElement 体系，不建立 Scene 私有对象旁路：

```text
Document
└─ ChartDefinition : ViewElement        EntityId 全局唯一，定义唯一
   ├─ type                              Graph / Causes Strip
   ├─ variableNameKey                   单个可空 nameKey 绑定
   ├─ optional title                    空标题按变量名自动生成
   ├─ seriesStyle                       Line / Line with Points / Points
   ├─ width / height                    Scene 坐标中的对象尺寸
   └─ explicit display settings         显式标题/坐标范围等持久配置

ViewDefinition
└─ ViewProjection (ViewId, EntityId)    position / LayerId / font
```

- `ElementKind::Chart` 只追加，不重排现有枚举值。Chart 与 Comment/LoopIdentifier 一样是 View 私有对象，恰有一个所属 View，不能成为 Connector 端点。
- 位置、Layer 归属和字体继续复用 ViewProjection；Chart 特有尺寸与显示配置属于 ElementSnapshot，不把 width/height 塞进所有元素共用的投影。
- 本期只有 Graph 和 Causes Strip 两种类型，不为未来图表建立空泛类型插件体系。两者都只绑定一个可空变量并支持多 Run；Graph 叠加曲线，Causes Strip 分图显示目标和直接原因。创建时始终保持空绑定，不继承 Workbench 或画布当前选择。
- nameKey 是 Run 查询权威。模型改名通过同一 Document 命令更新 Chart 绑定；历史 Run 的 nameKey 不被改写，因此旧名称序列不会被猜测性改绑。模型删除后保留绑定并显示缺失状态，不因后来出现同名新变量而自动接管。
- 后续自定义 Graph 是另一个功能：单 Run、多变量，在同一坐标系或共享 X 轴的主/副 Y 轴中显示，最多两种单位，X 轴默认时间也可选择变量。本期不预留多变量、多单位或 X 变量配置。
- 尺寸使用 Scene 单位并设置合理最小值，保证绘图区和图例区都可操作。持久配置不保存 QChart、QWidget、QGraphicsItem、Run 指针或结果矩阵。

### 2.2 文档会话状态

每张 Chart 的应用侧会话状态与持久定义分离：

```text
ChartRunSession
  visibleRunIds       当前 Chart 明确勾选过的 Run
  initializedRunIds   曾经 Loaded 过的 Run，用于区分首次载入与重新载入
  optional viewRange  当前交互缩放/平移范围，仅会话内保留
```

- 状态键为 `(ViewId, Chart EntityId)`，由 MainWindow 的文档会话持有，寿命超过单次活动 Scene；不能用即将销毁的 CanvasChartWidget 作为唯一存储。
- RunCatalog 仍是 Run 数据和 Loaded 的唯一权威。ChartRunSession 不复制 SimulationRun，不保存文件路径，也不反写 Loaded。
- visibleRunIds、initializedRunIds、RunPresentation 和交互 viewRange 不进入 Document、undo 或 QDS。
- 新 ChartId 使用默认会话；Copy/Paste、Add to View 和 Duplicate View 复制持久定义，但不把源 Chart 的 Run 勾选状态当成持久配置复制。
- Delete View 或删除 Chart 清理对应会话；undo 恢复持久定义后按新会话处理，不伪造 Run 显隐的撤销历史。

### 2.3 Run 展示身份

RunPresentation 是 RunCatalogEntry 的非持久固有属性，包含颜色和线型；分配与生命周期规则以 [Run 持久化设计](run-persistence.md) §3 为准。同一 Run 在 Run results、所有 Canvas Chart 与 Causes Strip 中一致，Chart 不各自维护颜色表，也不使用 Qt Charts 默认色作为最终展示：

- 前 32 个预设颜色用于实线，随后 32 个复用颜色并使用虚线；超过 64 继续生成不冲突的新组合。Live 使用独立固定颜色和虚线，不占命名 Run 分配序列。
- 改名不改变 RunId、展示身份或选择；Delete 后移除；同名覆盖的新 RunId 重新分配。颜色/线型不由当前图例顺序或 Run prepend 临时计算。
- Graph 与 Causes Strip 均由 TimeSeriesChartWidget 通过 SimulationController 应用同一份 RunPresentation。图例的一项控制该 Run 在当前 Chart 中的全部曲线；Causes Strip 的目标和各直接原因子图不为每个序列重复建立 Run 勾选项。

## 3. 创建、编辑与画布交互

### 3.1 创建与配置

- Canvas Chart 仅作为绘图工具栏动作，位于 Loop 后、Delete 前，不进入 Simulation 菜单。分析结果 Graph 使用另一图标。激活只设置创建状态，不读取 Workbench 或当前选择，也不立即修改 Document；鼠标移动显示半透明白绑定 Chart 预览，点击画布才通过 DocumentController 创建空绑定，保持工具可连续添加，Esc/Select 退出。用户随后在 Chart Settings 中显式选择变量。
- 默认位置取当前视口内确定性空位，新 Chart 默认尺寸为原 480×360 的 5/7，即 2400/7×1800/7 Scene 单位，保证绘图与图例可用；已有 QDS 尺寸和 240×180 最小调整尺寸不变。创建是一次 DocumentController 原子命令，可 undo/redo。
- Chart 创建后保持选中，但不自动运行模型、不加载外部 Run、不改变 Workbench Variable。
- Graph 动作继续打开现有分析结果界面，不创建 Chart；普通 Run 完成继续自动显示当前 Graph 结果，同时更新已有 Chart，但不自动创建 Chart。Graph、Table、Causes Strip 和 Compare Parameters 在本阶段保持现有结构，后续统一迁移为对话框。
- Chart 直接复用 DiagramScene 现有右键菜单及其 Display properties、Move to Layer、Add to View、Remove/Delete、Lock 等公共菜单项和处理路径，不建立 Chart 专用菜单或平行操作实现。Chart 不提供 Formula editor；Chart Settings... 位于 Display properties... 上方，其后才是公共 Layer/View/Delete 操作。Copy to Layer 插入现有 Layer 操作区。变量选择只列当前模型中无维度（标量）的 Stock/Variable/Flow；变量 ComboBox 与分析结果界面共用可编辑、包含匹配筛选实现。无绑定时编辑区真正为空，不插入“请选择变量”占位项；空白允许清空，输入不存在的变量时 OK 弹出明确提示并保持对话框打开。对话框 OK 一次性修改当前 Chart 的持久定义，不改 Workbench Variable，Cancel 无副作用。
- Copy to Layer 仅对已明确的 Chart View 私有对象克隆持久定义并分配新 ChartId，位置相对源对象偏移，目标 Layer 必须 Visible 且未 Locked；复制和后续 undo/redo 是一个原子命令，不复制源 Chart 的 Run 勾选会话。不扩展模型实体的同 View 投影规则，不隐式创建新模型变量。
- Chart 配置和类型编辑修改持久定义并进入 undo；Run 勾选、图例滚动、曲线缩放/平移和 Manage Runs 不进入 undo。Manage Runs 继续从 Simulation 菜单打开，不占图例行。

### 3.2 移动、尺寸与锁定

- ChartItem 负责 Scene 本体几何、标题、选择、移动和八个子手柄的统一布局；内部 CanvasChartWidget 只包含绘图和图例，不包含标题或对象管理 header。ChartItem 的 `boundingRect()/shape()` 只描述本体，不读取 Scene 选择，也不包含子手柄。
- 标题始终绘制在 ChartItem 顶部外框区域，空标题按绑定变量显示名称生成，空绑定显示 Chart。标题不属于 Qt Charts 绘图区，标题下方不绘制额外分隔横线；按住标题或边框可移动对象。
- Chart 外框和内部代理的右键都进入同一个 DiagramScene Chart 菜单，不在 Widget 内另建一套菜单。
- 八个 `ChartResizeHandle` 是 ChartItem 拥有的独立子 Item，位于 Proxy 之上，不属于 Document/undo/QDS。每个手柄拥有固定的 14×14 命中矩形、居中 8×8 白色空心绘制矩形和对应 Size 光标；不可见手柄不参与命中。手柄接受 press 后自身成为 mouse grabber，后续 move/release 不依赖父 Item shape 或 hover 缓存。内部 QStackedWidget 不得以默认 minimumSizeHint 把 Proxy 撑出 ChartItem body，声明的默认尺寸和最小尺寸必须始终约束实际代理几何。
- DiagramScene 在 selectionChanged 时统一设置手柄显隐：唯一选中 Chart 或其一个手柄时，该 Chart 手柄活动；多选时全部隐藏，继续整组移动/复制。手柄释放后恢复 Chart 本体选择。手柄 z-order 高于 Proxy，因此不会被内部 Widget 截走。
- 角手柄同时调整宽高，边手柄只调整对应方向；ChartItem 从开始几何计算新矩形，保持对侧边/角固定，最小尺寸为 240×180。拖动预览不连续污染 Document/undo；释放时 DocumentController::resizeChart 用一个原子 ChangeSet 提交 Chart 定义与 ViewProjection，可一次 undo/redo 恢复。
- View/Layer Visible 控制整个 Chart 及代理 Widget 的显隐；Layer Locked 禁止移动、尺寸调整、删除和 Chart Settings。全局 Lock model 同样禁止几何、Layer 和删除编辑，但允许 Chart Settings 修改变量、类型和绘制样式，使用户在 Live 会话中无需解锁模型即可切换分析对象；该修改仍进入 Document undo，Layer Locked 例外不放开。
- **Locked 不禁止分析会话操作**：Run 勾选、图例滚动、tooltip、Manage Runs 以及曲线缩放/平移仍可用。全局 Lock model 与 Layer Locked 在这一点上相同，因为 visibleRunIds 不是模型编辑。
- Chart 作为 View 私有对象，局部删除即删除定义；不出现“从 View 删除但保留无归属 ChartDefinition”的状态。只提供 Remove from View，不提供 Delete from Model，也不显示局部/全局删除选择；该操作支持 undo。

## 4. 绘图与序列资格

- 绘图继续使用 TimeSeriesChartWidget 隔离 Qt Charts；Core 不依赖 Qt Charts 或 Widgets。
- 每个可绘制序列由 `(RunId, variableNameKey)` 定位。Run 必须 Loaded、在当前 Chart visibleRunIds 中，且含对应标量序列；空绑定不产生任何序列。
- Graph 使用当前绑定显示单变量多 Run 叠加曲线。X 轴时间范围不依赖变量样本：所选 Run 存在时取各 Run 保存的 INITIAL/FINAL TIME 并集，没有 Run 时取当前 Simulation Settings；仅缺少有效设置时回退到样本或默认范围。
- ChartItem 的 Proxy 左右及底部外边距均为 4，标题区与图区间距也为 4；CanvasChartWidget 与 RunFlowLayout 继续使用紧凑 2px 边距，避免右侧和图例下方额外空白。
- Causes Strip 使用同一绑定作为根，并集来自当前勾选 Run 的 `causes(root)`，按显示名排序后直接原因分图排列，共享时间轴；两种类型共用底部 Run 图例和 RunId 颜色。
- 每次只重建当前显示类型；隐藏类型保留旧 Widget 但不消费 Run 更新，在类型切换时由 `setDefinition()` 用最新 Run 和选择一次性刷新。
- 两种类型共用持久 seriesStyle：Line 只画折线，Line with Points 同时显示数据点标记，Points 使用散点而不连线。切换样式进入同一 Chart undo 命令并保存到 QDS，不改变 Run 或变量绑定。
- 折线和散点序列的数据点 hover 显示 Run、变量、时间和值的完整有效数字；离开数据点或重建序列时隐藏 tooltip，不把 hover 状态写入 Document。
- 当前绑定在某 Run 中不存在、为空或全 NA 时跳过该 Run 的对应序列，不虚构零值；其它 Run 不受影响。
- 常量标量沿用水平线行为；Time 合并、NA 断点、坐标自动范围、滚轮缩放、拖动平移和双击复位沿用现有图表语义。
- 数组不自动展开所有元素；没有明确元素绑定时不进入可选变量列表。本期不支持多变量 Graph、多 Y 轴或以变量为 X 轴。
- 模型改名后按更新后的 nameKey 查询；旧 Run 中仅有旧 nameKey 的序列自然显示为不可用，不修改不可变历史数据。

## 5. Flow Run 图例区

### 5.1 结构

Chart 卡片由 ChartItem 标题外框、不透明绘图区和底部 Run 图例区组成。CanvasChartWidget 与 TimeSeriesChartWidget 使用应用调色板 Base 作为背景，QChart 背景及 plot area 均不透明，不能透出画布网格。图例区不是 Qt Charts 默认 QLegend：

```text
ChartItem
├─ outer title / drag area
└─ CanvasChartWidget
   ├─ QStackedWidget
   │  ├─ TimeSeriesChartWidget       Graph
   │  └─ CausesStripWidget           Causes Strip
   └─ QScrollArea (vertical only)
      └─ flow contents
         └─ RunLegendItem × N
```

- 使用应用层 Flow Layout，按图例内容区实际宽度从左到右排列，空间不足时换到下一行。禁止出现横向滚动条。
- QScrollArea 设置 `widgetResizable(true)`，内容宽度随 Chart 改变并重新布局；只显示按需竖向滚动条。
- 图例区高度按字体行高和间距计算，最多显示约三行，不使用固定像素假设。条目较少时使用自然高度，条目较多时滚动，不持续挤压绘图区。
- 图例区没有 Runs 标题、Manage Runs 按钮或独立 header 行；只保留状态条目和 Run 勾选项。RunManagerDialog 仍由 Simulation → Manage Runs... 打开。

### 5.2 Run 条目

每个条目包含：

1. QCheckBox；
2. 当前 Run 颜色块；
3. 当前目录显示名。

- Live 条目固定置首，命名 Run 随后按 RunCatalog 顺序排列，通常为最新 Run 优先；名称变化只刷新文字，不重置勾选或 RunPresentation。图例顺序与序列绘制顺序分离：命名 Run 先添加，Live 最后添加并覆盖其它曲线。
- 条目宽度由勾选框、色块和字体尺寸决定；超长名称在极窄 Chart 中省略显示，完整名称仍在 tooltip 中，不允许单个条目撑出横向滚动条。
- 勾选框有可见焦点和键盘操作，颜色块不是唯一状态表达；选择不依赖 DPI 下的固定像素命中。
- 图例只列 Loaded 且至少一个当前绑定可形成标量序列的 Run。某 Run 不含当前变量时不显示，不保留一个永远无法启用的空条目。
- Outdated/External Unknown 使用现有文字或 tooltip 表达，不因过期而强制取消勾选。

### 5.3 勾选与刷新粒度

- 勾选只修改当前 `(ViewId, ChartId)` 的 visibleRunIds，然后重建该 Chart 的序列；不改变 Loaded、其它 Chart、Table 或分析面板。
- 单图勾选不得触发其它 Chart 的序列重建、Scene 全量重建或 Run 文件 I/O；相同 Live Run 指针和 Live 可见状态的重复设置是 no-op，不得在命名 Run 改名、目录刷新或 View 恢复时追加空 Live 重建。
- 图例宽度变化只重新排列条目，不重新读取 Run，也不重建曲线；只有绑定、Run 内容或可见集合变化才更新序列。
- Manage Runs 返回后根据 RunCatalog 对账：保留仍有效的 RunId 选择，刷新改名，移除 Delete，处理新 Loaded；不无条件把所有条目重新勾选。

## 6. Loaded、Unload 与空状态

### 6.1 首次载入与重新载入

- 某 RunId 首次进入 Loaded 且不在 initializedRunIds 中时，所有已有 Chart 默认把它加入自己的 visibleRunIds，并标记 initialized。
- 用户取消勾选后，该选择在本 Chart 会话内保持；其它 Chart 不受影响。
- Unload 从图例和绘图数据源移除 Run，但保留 visibleRunIds 与 initializedRunIds。
- 重新 Loaded 时恢复该 Chart 之前的选择，不再次执行“首次载入默认勾选”。
- Delete 同时移除 visible/initialized 和颜色。覆盖同名 Run 使用新 RunId，按首次载入处理，不继承旧 Run 的隐藏状态。
- 文档 reset 清空所有 Chart 会话和颜色；QDS 重开后的外部 Run 需要显式 Loaded，再按首次载入规则处理。

### 6.2 空状态

必须区分以下状态：

- **空变量绑定**：Graph 显示请选择要绘制的变量，并保留 X/Y 数值轴；X 轴取当前 Simulation Settings 的 INITIAL/FINAL TIME，Y 轴空值默认 0–1。图例只显示同一提示，不列出 Run。
- **有绑定但没有 Loaded 且适用于此 Chart 的 Run**：Graph 显示无适用 Run 的说明，同时保留空白 X/Y 数值轴；X 轴同样使用当前仿真时间设置，不要求先载入 Run 才建立坐标系。
- **有适用 Run 但全部未勾选**：图例条目仍保留，绘图区明确显示所有 Run 已隐藏，不自动重新勾选。
- **绑定不存在或当前模型已删除变量**：保留 Chart 和持久绑定，显示缺失绑定；历史 Run 不静默改绑。
- **有勾选 Run 但序列为空或全 NA**：显示无可绘制样本，不改变勾选状态。

## 7. 输入参数 tooltip

Run 条目 tooltip 使用与交互设计一致的规则：

- 列出该 Run 保存的全部 Scalar Literal 输入名称和值，并 HTML 转义名称；
- 与当前 Document Literal 值不同的项使用调色板中的区分色，不能只用颜色而没有文字/数值依据；
- 当前模型已不存在的输入仍保留在历史输入列表中，并标记为不可用；
- 条目过多时省略后半部分并显示总数，避免 tooltip 超过屏幕；
- Unload 后图例条目消失；Delete 后 tooltip 与颜色一并失效；
- tooltip 比较只读取当前 Document 和不可变 Run，不触发编译或 Run。

## 8. Scene、View 与销毁生命周期

- Scene 通过 ChartItem/QGraphicsProxyWidget 拥有运行部件；代理 Widget 拥有 CanvasChartWidget，后者拥有绘图和图例子控件。
- Controller、RunManagerDialog 和 Scene 不互相持有长期裸指针；控制对象使用 QPointer，ViewId/ChartId/RunId 使用值。
- 当前单活动 Scene 在 View 切换时重建代理 Widget，但 MainWindow 的 ChartRunSession 保留、SimulationController 的 RunCatalogEntry 及其 RunPresentation 不变，因此勾选、展示身份和交互范围可恢复；非活动 View 不持续重绘或创建 Worker。
- RunCatalog 通知先更新会话对账，再只刷新受影响的活动 Chart。非活动 Chart 在下次激活时刷新，不在后台重建十张图。
- Chart 定义编辑由 Scene 对目标 Item 调用 `setDefinition()`，MainWindow 只做会话对账，不再全量刷新已有图。新建 Chart、文档 reset、View 激活和 RunCatalog 通知才初始化代理或按当前类型刷新；删除只清理会话，不重建其它图。
- 文档替换/reset 先使旧订阅失效，再清空 Chart 会话和 RunCatalog；Worker 收尾不得向已销毁 Chart 发更新。
- Manage Runs 不保存 Chart 指针；删除 View/Chart 后模态管理器仍只操作 RunCatalog。
- PNG/Copy as PNG 使用现有 Scene 渲染路径包含 Chart 和图例，但排除选择框、尺寸句柄和滚动条等编辑覆盖物；导出内容不得依赖屏幕窗口是否可见。

## 9. QDS、互操作与撤销

- QDS 保存 ChartDefinition、View 归属、投影、尺寸、绑定和显式显示配置；version 2 增加对应 Chart 元素，不另建第二份 Chart 文档。
- QDS 不保存 RunId、visibleRunIds、initializedRunIds、Loaded、RunPresentation、图例滚动位置或临时 viewRange。
- QDS 保存 Graph/Causes Strip 类型、Line/Line with Points/Points 样式和至多一个 `<var>` 绑定；未知类型或样式、多个绑定、非法尺寸、空 nameKey 项和非法显式坐标范围在 I/O 边界拒绝。空绑定没有 `<var>`，历史 nameKey 暂时无法在当前模型解析不视为文件损坏。
- Chart 创建、配置、移动、尺寸、复制、删除和 View CRUD 进入 undo；Run 显隐、加载、改名、删除、Manage Runs 和图表交互不进入 undo。
- MDL/XMILE 没有等价画布 Chart 表达时按现有互操作边界丢弃并给出明确警告，不伪造标准 XMILE 对象；本阶段不实现多 View Chart 的无损导出。

## 10. 验收测试

### 10.1 Core 与 I/O

- Chart 创建、绑定配置、移动、尺寸、删除、复制、Layer 归属和 undo/redo；
- View 私有归属、Add to View、Duplicate View、Delete View/undo 和文档 reset；
- QDS 全字段往返、Graph/Causes Strip 类型、非法尺寸/范围/多个或空绑定拒绝、缺失历史绑定；
- Chart 不进入 Connector 端点、Model 定义分类或仿真编译，不推进无关 modelDefinitionRevision/planRevision；
- MDL/XMILE 的明确丢弃诊断。

### 10.2 图例与真实界面

- 两个 Chart 可选择不同 Run 集合，勾选不影响 Loaded 或另一 Chart；
- 首次 Loaded 默认勾选，取消后 Unload/Reload 恢复用户选择，Delete/覆盖正确失效；
- 改名只刷新文字，颜色跨 Chart 一致，新 Run prepend 不改变旧颜色；
- 多种宽度下 Flow Layout 自动换行，无横向滚动；条目超出三行后出现竖向滚动，图例无 header，Simulation 的 Manage Runs 始终可用；
- 空绑定创建、单变量选择/清空、Graph/Causes Strip 切换及 undo/redo；标题由外框绘制且标题区拖动移动对象；
- 右键变量/类型/Layer/Delete 菜单、Copy to Layer 新 ChartId 和原子 undo/redo、目标 Layer Locked/Visible 边界；
- 长名称省略与完整 tooltip、键盘勾选、DPI 缩放、滚动图例不缩放曲线；
- 无 Loaded、全部取消、缺失绑定、空/全 NA 的不同空状态；
- Literal tooltip 全量、差异突出、HTML 转义和超长列表；
- Locked 下禁止持久编辑但允许 Run 勾选和曲线/图例交互；
- View 切换和 Scene 重建后恢复会话选择，Duplicate/Copy 新 ChartId 不错误共享选择；
- PNG 包含图表/图例且不含编辑覆盖物。

### 10.3 生命周期与回归

- RunManager 删除/覆盖后活动和非活动 Chart 均失效正确；
- View 删除/undo、文档 reset、Controller/Scene 不同销毁顺序和 Worker 收尾无悬挂更新；
- Graph、Table、Causes Strip、Compare Parameters 未获得画布 Chart 的 visibleRunIds，不发生全局 Loaded 反写；Graph 动作和普通 Run 完成不创建 Chart；
- Worker 数值、取消、Plan 复用、Run 文件读写和既有分析功能保持原语义。

## 11. Profile 与性能审查

固定 Release 场景：10 张 Chart、200 个 Loaded Run、每个 Run 至少 100 个样本；另设 500 元素 View 切换场景。输出 CSV 并记录：

- Chart/图例创建总耗时、每张耗时、分配数、实际 QWidget/QGraphicsProxyWidget 数；
- 宽度变化时 Flow Layout 重排次数和耗时，确认不读取文件、不重建曲线；
- 单 Chart 勾选耗时、该图和其它图的序列重建次数，目标为只重建当前图；
- Run Loaded/Unload/Rename/Delete 后活动图刷新次数，非活动图不得即时重建；
- View 切换的代理创建、会话恢复和绘制耗时；
- 200 Run 图例滚动与长名称测量的分配和重复文本计算。

没有热点证据不增加缓存或第二套模型。若 2000 个条目控件导致明显成本，先以创建/布局/绘制分阶段证据定位，再由用户决定是否采用按需绘制条目或延迟创建；不预先引入虚拟化平行图例。

## 12. 实施边界

本功能在一个独立分支完成 Core→I/O→Scene/Widget→MainWindow 的单一垂直迁移，不保留 Scene 私有 Chart 与 Document Chart 双写。设计定稿后才写测试和实现；完成后执行专项测试、上述 profile、Release 后 Debug 全量回归和自审，然后停止等待用户审核，不自动进入 画布 Slider 面板 或分析对话框迁移。

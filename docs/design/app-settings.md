# 应用设置与通用设置对话框

## 1. 范围与职责

通用 `SettingsDialog` 参考 RedPanda-Cpp 的页面注册、当前页切换和 OK/Apply/Cancel 交互，但目录使用左侧纵向图标 `QListWidget`，不使用树形分组。当前实现 Appearance、Editing 和 Session：界面外观、画布删除偏好和会话自动保存。

- App Settings 是应用级配置，使用 `QSettings` 持久化，不属于 Document，不进入 QDS、MDL、XMILE、ChangeSet 或 undo/redo。
- 模型 Lock 只限制模型和画布编辑，不禁止打开或修改 App Settings。
- `SettingsDialog` 只负责页面注册、图标目录、页面切换和按钮状态，不知道 Appearance 的字段。
- `SettingsPage` 是页面接口：提供标题、图标、加载和应用；页面通过 changed 通知对话框启用 Apply。
- 页面 apply 返回是否成功。OK 在全部页面应用成功后关闭，任一失败则保持打开；Apply 应用全部页面并保持打开，失败时保留 dirty 状态。Cancel 只关闭未应用的编辑，不回滚已经 Apply 的设置。存在未应用修改时切换页面必须提示：Apply 成功后切换，Discard 重新加载全部页面并放弃未应用值，Cancel 留在原页；Apply 校验失败同样留在原页。
- `AppearanceSettingsPage` 只负责控件、校验、保存和发出 applied；MainWindow 负责把设置应用到现有窗口，避免页面对具体窗口结构产生依赖。

## 2. 对话框布局

```text
Settings
├─ 左：图标 + 页面名称的纵向 QListWidget
└─ 右：当前页标题
   ├─ QStackedWidget 当前页面
   └─ OK / Apply / Cancel
```

目录一项一页，没有隐藏父节点或索引转换。页面由 Qt 父子关系拥有，对话框不手工建立另一套拥有权。默认选择第一页；没有页面时不允许 OK/Apply。

对话框统一采用紧凑边距：最外层 contents margins 与 spacing 均为 6px，右侧页面容器 margins 为 0、标题与页面间距为 6px；`addPage()` 将已构建页面根布局的 margins 归零，避免外层、页面容器和具体设置页三层默认边距叠加。页面内部表单间距、Splitters、目录宽度、24px 图标和对话框初始尺寸保持不变，不为紧凑布局压缩控件可读高度。

页面图标按配置语义区分，不在整个目录重复使用同一个齿轮或滑块：Simulation Settings 的 Time Bounds、Integration Method、Random、Results 分别使用 `time-bounds`、`integration-method`、`random`、`results-directory`，Interactive Simulation 与 Model Parameters 复用已有 `interactive-simulation`、`slider-group`；App Settings 的 Editing 与 Session 使用 `editing`、`session`，Appearance 继续复用 `palette`。同一对话框内所有页面图标的 24px 渲染必须不同；新 SVG 沿用现有 24 viewBox、1.7 线宽和协调彩色分组，不使用 text/font，不改变两个设置入口 QAction 的既有图标。

App Settings 与 Simulation Settings 的每个配置控件均提供 tooltip，说明用途、默认值和必要约束。字体、图标和语言的生效时机必须明确；tooltip 是静态英文 `tr()` 文案，中文只维护 TS，不在鼠标悬停时重新计算或读取 QSettings。已有说明的浏览按钮保持非空。专项测试逐页枚举配置控件并断言 tooltip 非空。

## 3. Appearance 设置

`AppearanceSettings` 是值对象，字段如下：

| 字段 | QSettings 键 | 默认值与约束 |
| --- | --- | --- |
| fontFamily | appearance/fontFamily | 当前 QApplication 字体 family；中文 Windows 新装默认 Microsoft YaHei；非空 |
| fontPixelSize | appearance/fontPixelSize | 当前 QApplication 字体经 QFontInfo 得到的 pixelSize；6–96 |
| iconSizeScale | appearance/iconSizeScale | 1.2；允许 1.0–4.0 |
| language | appearance/language | `system`；另支持 `en`、`zh_CN`，非法值回退 `system` |

中文 Windows 只在新装或配置缺失时使用 Microsoft YaHei，已保存的字体选择不被覆盖。界面字号直接使用像素单位，通过 `QFont::setPixelSize()` 应用，不使用 pointSize 作为设置值。工具栏图标边长为 `qRound(fontPixelSize * iconSizeScale)`，因此比例为 1 时图标边长等于字体像素大小，默认 1.2 表示图标为字体的 1.2 倍。这里的像素是 Qt 当前逻辑 DPI 下的设备无关像素，不额外乘 devicePixelRatio。

- 字体和图标大小在 Apply/OK 后立即生效。MainWindow 更新全部 QToolBar 和 QDockWidget，通知 Scene 重新按 Document 中各元素的 FontStyle 计算标签字体、几何、障碍和连接路径，并刷新现有 Qt Charts 的标题、图例和坐标轴字体；Document 中显式设置的元素字体仍优先于应用默认字体。
- 语言只保存在 App Settings，重启后由 `installApplicationTranslation()` 应用。`system` 继续沿用系统中文判断，`en` 不安装中文翻译，`zh_CN` 强制安装。首版不做半完成的动态语言切换；对话框明确显示“语言修改在重启后生效”。后续若要求立即切换，必须为全部窗口和页面建立统一 retranslateUi 路径，不能仅替换菜单文本。
- Appearance 页使用 QFontComboBox、QSpinBox、NumericSpinBox 和语言 QComboBox。配置项显示为 Icon Zoom Ratio，比例文本去除无意义尾随零（例如 1.2 而非 1.20）。语言项为 System default、English、Chinese，实际保存稳定代码而不是显示文本。

## 4. Editing 设置

新增 Editing 页，保存画布 Delete/Backspace 行为。唯一配置为 `editing/canvasDeleteAction`：

| 稳定值 | 界面选项 | 行为 |
| --- | --- | --- |
| `ask`（默认） | Ask every time | 每次询问，对话框默认 Remove from View |
| `remove-from-view` | Always remove from View | 直接局部删除投影，不弹框 |
| `delete-from-model` | Always delete from Model | 直接全局模型删除，不弹框；界面明确警示影响所有 View |

删除对话框的“记住此选择并不再询问”根据当次按钮写入对应稳定值；Cancel 不写配置。未知值回退 `ask`。只有当前选择实际包含 ModelElement 时才读取该偏好或显示选择；纯 Chart、画布 Slider 面板及其它非模型图元始终直接执行 Remove from View，即使偏好保存为 `delete-from-model` 也不例外。混合选择仍需为其中的模型元素决定局部/全局删除。配置属于用户应用偏好，使用 QSettings，不进入 Document/QDS、undo 或 Run。该配置不改变 Cut、Model 面板 Delete 或显式 Delete from Model 菜单的确认行为。

## 5. 入口与启动顺序

Tools → Settings... 打开通用对话框。应用启动先设置 Organization/Application 元数据，再由翻译入口读取语言，MainWindow 创建工具栏和 Scene 后读取并应用字体及图标比例。新建 MainWindow 使用同一份持久化设置，不复制用户配置。

## 6. 验收

- 图标目录没有树节点，页面切换、Apply、OK、Cancel 和 dirty 状态正确。
- 字体 family/size 立即影响应用及现有 DiagramItem，显式元素 FontStyle 不被覆盖；所有 ToolBar 使用计算后的同一图标尺寸。
- 比例非法值、字体大小非法值和未知语言回退到默认值；设置跨 MainWindow 和重启持久化。
- 语言选择只改变持久化配置，当前进程不假装完成动态重译。
- Variable/Stock SVG 不使用 text/font 元素，V、S 与其它轮廓同为路径线条并继承统一 stroke-width。
- Editing 页三种删除偏好正确加载/应用，非法值回退 Ask；删除对话框 Cancel 不保存，记住局部/全局选择后不再询问，恢复 Ask 后重新出现；偏好不影响 Cut、Model 面板和显式模型删除菜单。
- 覆盖打开设置不改变 Document、undo 栈、Lock、Run 或模型编译修订；完成可重复设置对话框 profile 和 Release/Debug 全量回归。

## 7. 彩色 SVG 图标集

- 整体视觉参考 RedPanda-Cpp newlook 的彩色分组，但保留项目现有各图标的矢量几何、资源路径和 QAction 绑定；不换成位图，不引入另一套图标运行库。
- 图标不再纯黑白。轮廓、方向和操作语义使用少量协调的分组颜色，Stock 使用浅色填充配合彩色轮廓；同一图标内保持统一 stroke-width，不因颜色分组出现线宽不一致。
- Variable 的 V、Stock 的 S 继续由路径线条绘制，不使用 SVG text 或系统字体，避免 DPI/字体回退改变图标。
- SVG 是矢量资源，应用仍按 `fontPixelSize * iconSizeScale` 计算逻辑像素尺寸，不额外乘 devicePixelRatio；默认比例 1.2。
- 测试逐资源验证可加载、存在非灰度颜色、关键几何仍存在，并检查 V/S 路径线宽一致；浅色/深色主题和高 DPI 下均需可辨认。

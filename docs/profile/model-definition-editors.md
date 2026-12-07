# Model 定义编辑器 Profile

## 场景

使用 Windows、MinGW GCC 8.1.0、Qt 5 静态 Release，前台直接运行：

```bash
cmake --build <RELEASE_BUILD_DIR> --target profile-editor --parallel
<RELEASE_BUILD_DIR>/tests/profile/profile-editor.exe 1000
```

`definition_editor_dialogs` 每轮依次创建并确认真实 ModelElementEditorDialog（Lookup 和 Data 各一次）及 MacroEditorDialog。Lookup 使用默认点表，Data 使用空派生定义，Macro 编辑已有 Macro1 签名；三个结果均必须为 Accepted，共 1000 轮。输出字段为操作名、轮数、总毫秒和每轮微秒，轮数必须为 1000。

分类显示、未使用定义、非法输入、Cancel、签名更新、undo/redo 和持久化由 Qt Test 覆盖；本场景只用于发现对话框构造和控件分配异常。

## 本批扩展场景约定

以下场景属于当前设计目标，完成实现和实际测量后才填写结果，不能沿用旧数字宣称已验证：

- `series_table_content_rows`：固定 1024 个内容行和 8192 个尾部自动空行，重复提取 `rows()` 1000 次；校验返回行数、首末内容 checksum，并记录总耗时和每次耗时。结构验收要求提取次数不读取尾部空行的单元格。
- `series_table_editing`：固定表格上重复填写/清空最后内容行、插入/删除行和区域粘贴，分别记录操作次数、lastFilledRow 校验、总耗时和归一化耗时。复制粘贴正确性由 Qt Test 覆盖，profile 不把系统剪贴板权限延迟混入 Core 计算。
- `definition_editor_dialogs`：保留原 1000 轮场景，并覆盖带行号 Macro Body、Lookup/Data Save/Load 控件和 Data 只读表格预览的构造分配；若修改既有工作负载，另列新场景，不与旧数字直接比较。
- 公式双表示另按 formula-editing 设计记录转换次数、AST 构建和映射分配。既有公式、仿真和其它编辑器场景全部前台运行；若未修改场景出现回退，先检查系统负载和共享转换路径，不归因于无关 UI。

## 既有结果

| 操作 | 数量 | 总耗时 | 每轮耗时 |
| --- | ---: | ---: | ---: |
| definition_editor_dialogs | 1000 | 24041 ms | 24041 μs |

该轮完整编辑器 profile 综合校验通过。Release 的其它测试通过，但系统剪贴板被占用导致 `pngExportAndClipboard` 的图像读取断言失败；这是环境失败，不改变编辑器功能结论。Debug 全量 31/31 通过。

Formula 双表示实现后的前台 `profile-editor 1000` 综合校验通过：`definition_editor_dialogs=31086.8 ms`、`simulation_settings_dialog=6470.98 ms`、`stock_diagnostic_compile=50.2742 ms`。真实从零 UI 建模、设置、运行和保存重开场景通过；Random 设置页创建/删除及 undo/redo 也通过。最终 Release 串行与 Debug 均为 32/32。最后转置修复后的编辑器 profile 复测因工具自动转后台而停止，未产生或采用后台计时结果；上述数值来自此前完整前台轮次。

公式页默认尺寸与类型切换余量修复后的前台 `profile-editor 1000` 综合校验通过：`definition_editor_dialogs=98535.4 ms`、`simulation_settings_dialog=6251.0 ms`、`stock_diagnostic_compile=51.7348 ms`。本次只改变尺寸提示读取和初始请求尺寸，没有增加公式解析、模型遍历或分配路径；定义编辑器耗时高于上述历史轮次，但这些数字不是同版本紧邻基线，不据此归因或实施优化。若后续立项分析，应先固定同版本修改前后基线并检查对话框构造热点。

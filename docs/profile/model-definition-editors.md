# Model 定义编辑器 Profile

## 场景

使用 Windows、MinGW GCC 8.1.0、Qt 5 静态 Release，前台直接运行：

```bash
cmake --build <RELEASE_BUILD_DIR> --target profile-editor --parallel
<RELEASE_BUILD_DIR>/tests/profile/profile-editor.exe 1000
```

`definition_editor_dialogs` 每轮依次创建并确认真实 LookupEditorDialog、DataEditorDialog 和 MacroEditorDialog。Lookup 使用默认点表，Data 使用空派生定义，Macro 编辑已有 Macro1 签名；三个结果均必须为 Accepted，共 1000 轮。输出字段为操作名、轮数、总毫秒和每轮微秒，轮数必须为 1000。

分类显示、未使用定义、非法输入、Cancel、签名更新、undo/redo 和持久化由 Qt Test 覆盖；本场景只用于发现对话框构造和控件分配异常。

## 结果

| 操作 | 数量 | 总耗时 | 每轮耗时 |
| --- | ---: | ---: | ---: |
| definition_editor_dialogs | 1000 | 24041 ms | 24041 μs |

该轮完整编辑器 profile 综合校验通过。Release 的其它测试通过，但系统剪贴板被占用导致 `pngExportAndClipboard` 的图像读取断言失败；这是环境失败，不改变编辑器功能结论。Debug 全量 31/31 通过。

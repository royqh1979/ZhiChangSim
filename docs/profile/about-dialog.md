# About 对话框 Profile

## 场景

使用 Windows、MinGW GCC 8.1.0、Qt 5.15.18 静态 Release，复用编辑器 profile：

```bash
cmake --build <RELEASE_BUILD_DIR> --target profile-editor --parallel
<RELEASE_BUILD_DIR>/tests/profile/profile-editor.exe 1000
```

`about_dialog` 每轮构造并析构真实 `AboutDialog`，不启动模态事件循环。每轮核对：

- 完整版本等于 `QDS_APPLICATION_VERSION`，且对话框只通过 `QCoreApplication::applicationVersion()` 获取；
- Qt 文本等于运行时 `qVersion()`；
- 项目链接和 `openExternalLinks` 正确；
- GPL 文本只读且包含 GNU General Public License。

版本、Qt 和链接三项通过时，`about_dialog_metadata_checks` 增加 3；其它许可断言同样必须满足。输出包含构造轮数、总耗时、每次微秒和元数据校验次数，综合校验要求两项计数分别为轮数和轮数的 3 倍。

## 结果

前台 `profile-editor 10` 完整通过：About 构造 10 次，总耗时 2.5766 ms，每次 257.660 μs，元数据校验 30 次。

标准前台 `profile-editor 1000` 完整通过：

| 操作 | 轮数 | 总耗时 | 每次耗时 | 校验 |
| --- | ---: | ---: | ---: | --- |
| about_dialog | 1000 | 895.458 ms | 895.458 μs | 1000 次构造 |
| about_dialog_metadata_checks | — | — | — | 3000 次通过 |

场景没有 Git 调用、文件读取、资源重复加载或运行时版本拼接；每次构造只建立 Qt 控件并填充静态文本。耗时用于发现对话框构造异常，不与其它类型对话框比较，也不设置超出当前需求的门槛。真实 Action、模态打开、Escape/Close 和 Document/Run 隔离由 Qt Test 覆盖。

大标题进入翻译路径后的最终标准前台 `profile-editor 1000` 同样完整通过：`about_dialog` 总耗时 1028.16 ms、每次 1028.16 μs，`about_dialog_metadata_checks=3000`。该轮与此前 895.458 ms 轮次均保留，不将系统负载差异解释为代码收益或回退。

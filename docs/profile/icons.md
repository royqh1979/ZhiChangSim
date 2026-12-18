# SVG 图标性能与验证

## 范围与方法

- 资源：`src/app/resources/icons.qrc`，78 个 SVG（含多色应用图标）。
- 测试：`test-app --suite=TestIcons` 逐个创建 QIcon，并实际渲染 24×24 与 48×48 像素，覆盖静态 Qt SVG 插件和资源路径；另检查应用默认窗口图标及 16/32/48/256px 渲染，断言 Variable/Stock 不含 text 或字体属性，V/S 与轮廓共用 1.7 线宽。
- Profile：`profile-icons` 对全部图标执行 100 轮 24×24 渲染，共 7800 次；每轮重新创建 QIcon，测量包含资源查找、SVG 解析和像素渲染的完整路径。
- 环境：MinGW GCC 8.1.0，Qt 5.15.18 静态 Release，Windows 11，R: 内存盘。

运行：

```bash
cmake --build <RELEASE_BUILD_DIR> --target test-app profile-icons --parallel
<RELEASE_BUILD_DIR>/tests/app/test-app.exe --suite=TestIcons
<RELEASE_BUILD_DIR>/tests/profile/profile-icons.exe
```

## 结果

| 操作 | 数量 | 总耗时 ms | 每次 μs |
| --- | ---: | ---: | ---: |
| SVG 图标加载与渲染（原 48 图标基线） | 4800 | 686.812 | 143.086 |
| SVG 图标加载与渲染（54 图标） | 5400 | 785.851 | 145.528 |
| SVG 图标加载与渲染（58 图标，含 Loop L/R/B） | 5800 | 870.753 | 150.130 |
| SVG 图标加载与渲染（60 图标，新增 Connector+/−） | 6000 | 879.814 | 146.636 |
| SVG 图标加载与渲染（75 图标，新增应用图标） | 7500 | 1127.870 | 150.383 |
| SVG 图标加载与渲染（78 图标，知+C 应用图标） | 7800 | 1186.570 | 152.124 |

全部 78 个图标在 Release 资源测试中通过，无空图标或渲染失败；应用图标的 16/32/48/256px 渲染及 Windows EXE 关联图标均已验证。Variable/Stock 的 V/S 使用路径线条，不依赖字体。最终“知+C”使用自包含路径，无运行期字体依赖；SVG 同时包含 feedback-c 和 brush-zhi 权威几何。当前单次渲染耗时与既有记录处于同一量级，无需修改生产代码。

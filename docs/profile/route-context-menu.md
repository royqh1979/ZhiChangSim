# 布线右键菜单性能与验证

## 范围与方法

- 工具：`profile-route-context-menu [iterations]`，默认 100 次；Release 前台运行。
- 每次通过真实 `QGraphicsSceneContextMenuEvent` 打开 Connector 右键菜单，读取菜单后关闭。每次清空选择，避免后续事件命中控制句柄而不是 Connector。
- 同时记录顶层 Reset/Lock 数量、子菜单总项数和线型项数，验证性能测量覆盖的是目标菜单，而不是空白画布菜单。

运行：

```bash
cmake --build <RELEASE_BUILD_DIR> --target profile-route-context-menu --parallel
QT_FORCE_STDERR_LOGGING=1 QT_QPA_FONTDIR=C:/Windows/Fonts \
  <RELEASE_BUILD_DIR>/tests/profile/profile-route-context-menu.exe 100
```

## 结果

环境：MinGW GCC 8.1.0，Qt 5.15.18 静态 Release，Windows 11。

| 操作 | 次数 | 总耗时 ms | 每次 μs | 顶层 Reset/Lock | 子菜单项 | 线型项 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 打开并关闭布线右键菜单 | 100 | 2670.356 | 26703.558 | 0 | 500 | 300 |

100 次均满足：Reset automatic route 和 Lock route 不在顶层；Route type 子菜单有 5 项，其中 3 项为互斥线型。菜单显示/嵌套事件循环每次约 26.70 ms，本功能仅移动既有 QAction 的父菜单，不新增重复 action、图标加载或路径计算，无需进一步性能修改。

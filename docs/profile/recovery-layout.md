# 会话恢复与布局性能验证

## 范围与方法

- 工具：`profile-recovery-layout [iterations]`，默认 100 次；Release 前台运行。
- 每次通过真实 `MainWindow::openFile()` 打开含 Stock、zoom=0.66、中心点和极端滚动条值的 QDS，检查恢复中心误差和非模态结果对话框可见性。
- 临时 QDS 位于 `QTemporaryDir`，结束自动清理。

运行：

```bash
cmake --build <RELEASE_BUILD_DIR> --target profile-recovery-layout --parallel
QT_FORCE_STDERR_LOGGING=1 QT_QPA_FONTDIR=C:/Windows/Fonts \
  <RELEASE_BUILD_DIR>/tests/profile/profile-recovery-layout.exe 100
```

## 结果

环境：MinGW GCC 8.1.0，Qt 5.15.18 静态 Release，Windows 11。

| 操作 | 次数 | 总耗时 ms | 每次 μs | 最大中心误差 | 结果面板可见 |
| --- | ---: | ---: | ---: | ---: | ---: |
| 打开文档并恢复布局 | 100 | 61.034 | 610.338 | 1.859 | 是 |
| 非模态结果对话框迁移后 | 100 | 145.316 | 1453.161 | 1.859 | 是 |

每次打开包含文件解析、Document/Scene 重置和视口恢复，不能只视为布局赋值耗时。中心误差来自 `centerOn()`/滚动条取整，小于 4 个场景单位的验收阈值；100 次结果面板均保持用户设置的可见状态。没有引入重复打开、额外 Scene 重建或定时恢复操作。

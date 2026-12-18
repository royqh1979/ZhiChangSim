# 应用图标设计

## 1. 视觉与资源

应用图标使用“知 + C”反馈环标识：宣纸米白渐变圆角底板，朱砂 C 形外环的两端箭头表达反馈，偏左的大号墨黑毛笔“知”覆盖外环形成前后层次。已移除旧 Stock 方框、横向箭头和中央 Z；“知”使用自包含几何路径，不依赖运行期字体、外部字体文件或 `<text>`。Windows 字体仅用于原始图形设计，不分发字体文件；图形 logo 使用边界见 [Microsoft Font redistribution FAQ](https://learn.microsoft.com/en-us/typography/fonts/font-faq)。

- 16px 下优先辨认 C 外轮廓、毛笔主体和反馈方向，细节线宽不得依赖高分辨率。
- 深色底板与浅色主体在 Windows/macOS/Linux 明暗主题下均保持对比；青色只用于强调，不作为细灰文字。
- `src/app/resources/icons/application.svg` 是 Qt 窗口和对话框的权威可缩放资源。
- `src/app/resources/ZhiChangSim.png` 保存 1024×1024 主图；`ZhiChangSim.ico` 包含 16/24/32/48/64/128/256px；`ZhiChangSim.icns` 用于 macOS Bundle。
- `src/app/resources/generate_app_icon.py` 从同一组几何参数生成上述资源，生成结果入库。正常 CMake 构建不执行 Python；只有修改图标几何后才需要在仓库根目录运行 `python src/app/resources/generate_app_icon.py` 重新生成，此再生成步骤需要 Pillow，应用构建和运行不依赖 Pillow。

## 2. 应用接入

- `main.cpp` 在创建 MainWindow 前初始化 icons 资源并调用 `QApplication::setWindowIcon()`，所有主窗口和对话框统一继承该图标。
- 测试应用入口使用同一设置，验证实际 QApplication windowIcon 及 16/32/48/256px 非空渲染。
- Windows 在现有版本 RC 中加入 `IDI_ICON1`，使资源管理器、任务栏和 EXE 关联图标使用多尺寸 ICO。
- macOS 将 ICNS 放入 Bundle Resources，并设置 `MACOSX_BUNDLE_ICON_FILE`；不改变其它 Bundle 元数据。
- 后续网站 favicon 可复用 SVG/PNG，但不在本功能中恢复或修改网页工作。

## 3. 验证

- 扩展资源测试数量，逐尺寸检查 SVG/QApplication 图标非空、主图尺寸、ICO 多尺寸条目和透明通道。
- 实际构建 Windows EXE，读取关联图标确认非空；macOS 由 Bundle 资源路径与 CI 构建验证，本机不伪造 ICNS 预览。
- 复用 `profile-icons` 检查资源加载和多尺寸渲染，不为静态图片新增运行时状态。
- 完成 Release 后 Debug 全量回归，自审后停止等待审核，不自动提交、合并或推送。

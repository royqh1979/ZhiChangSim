# AI 模型图 PNG/JPEG 渲染设计

状态：已实现。只在现有 `zhichangsim-ai` 中增加 `zhichangsim.render_model_image` 工具，不新增可执行程序；仅渲染 QDS View 模型图，不渲染 Run/Monte Carlo/Sensitivity 结果图。

## 1. 架构

新增 `QDS::DiagramRender` QtGui 静态库，依赖 Core，不依赖 Widgets、QGraphicsScene 或 Qt Charts：

```text
GUI DiagramScene::renderImage        AI render_model_image
        │                                   │
        └──────────────┬────────────────────┘
                       ▼
              QDS::DiagramRender
              Document/View → QPainter → QImage
```

GUI 静态导出与 AI 使用同一实现，交互 Item 仍负责画布编辑。AI app 改用 QGuiApplication 以提供字体和 QPainter 环境，但不创建窗口，不强制本机不存在的 offscreen 插件。

## 2. 图像语义

- 绘制指定 View 中 Visible Layer 的 Stock、Variable、Flow、Cloud、Lookup、Data、Connector、Comment、Loop、Chart 和 Parameter Panel。
- 保留投影位置、字体、Route、Flow 双管线和双向开放箭头、Connector 极性/Delay、Loop 名称和极性。
- Chart 只画静态标题/图框，不画 Run 曲线；Parameter Panel 画成员和当前参数/Lookup choice 的静态外观。
- 不包含网格、选择、悬停、手柄、内联编辑器、创建预览、临时高亮和滚动条。
- elementIds 为空渲染整个 View，否则只渲染明确集合及两端都已选中的连接；单独选中的连接仍使用可见端点计算路由几何，但不绘制未选端点。空 View 返回带背景的空白图。
- 默认内容边界加 20 场景单位 padding；scale 默认 2，范围 0.1–8。指定 width/height 时等比例 fit，不裁剪、不拉伸。
- 最大边长 16384，最大 64M 像素；背景默认 GUI CanvasBackgroundColor。

## 3. 工具与文件

输入：documentId、可选 viewId/elementIds、format(png/jpeg)、path、scale/width/height、overwrite。

- format 与扩展名必须一致；PNG/JPEG 使用同一画布背景，JPEG quality=90，PNG 无损。
- 路径由 AI Document Service 限制在 workspace-root，默认不覆盖。
- QSaveFile + QImageWriter 原子写入，失败不替换已有文件。
- 返回 path/format/width/height/viewId/elementCount/byteCount，不默认返回 Base64。
- 渲染和写文件不修改 Document、Workspace、dirty 或双 revision，不执行 Run。

## 4. 验证与 Profile

- 直接渲染覆盖全部元素、指定连接集合、Layer 显隐、开放 Route/极性、Chart/Panel 和 QDS 重开像素一致性。
- PNG 像素非空与尺寸；JPEG 解码/尺寸/格式，不要求文件字节一致。
- GUI 现有导出/复制图片测试保持通过，静态导出不再包含选择或临时状态。
- MCP 真实 QProcess 输出 PNG；服务级测试覆盖 JPEG、路径逃逸、扩展名和默认禁止覆盖，尺寸与像素上限由共享渲染器统一执行。
- Profile 记录完整 render 及 PNG/JPEG encode/write 耗时、元素/路径数、像素和文件字节；不执行仿真。

Release 与 Debug 全量 CTest 均为 63/63，通过真实 MCP、GUI 专项、文档与 modeling skill 检查后提交。

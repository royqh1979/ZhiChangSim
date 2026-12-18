# AI 模型图共享渲染实施计划

创建时间：2026-12-18 07:36:38 +0800

状态：已完成。当前设计见 [AI 模型图渲染](../design/ai-model-rendering.md)。Release 与 Debug 全量 CTest 均为 63/63；专项、真实 MCP、GUI 导出和 Profile 已通过。

## 目标与边界

- 抽取 QtGui QPainter 静态模型渲染库，GUI 图片导出与现有 AI app 共用。
- 只输出 QDS View，不新增 app，不输出结果图。
- 保持交互画布编辑行为，迁移静态 renderImage 出口。
- AI 工具原子写 PNG/JPEG，遵守工作区和覆盖门禁。

## 步骤

1. 保存 GUI 当前导出基线。
2. 实现共享 bounds/route/paint 和 QImage 输出。
3. 迁移 DiagramScene::renderImage，运行既有 GUI 图片测试。
4. 实现 render_model_image、真实 MCP 测试、skill 和 Profile。
5. Release 后 Debug 全量回归、自审并自动提交。

## 验收

无 Widgets/Charts 依赖；无 Document/dirty/revision 副作用；无选择/预览泄露；路径和像素限制有效；GUI/AI 同模型静态输出一致。非目标为因果图、Run 曲线、统计图、SVG/PDF 和自动布局。

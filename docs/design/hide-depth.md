# View Level / Hide Level 旧设计（已废弃）

状态：运行时功能已彻底废弃，当前权威设计见 [Layer 核心模型、面板与分析投影设计](layers.md)。本文只保留迁移边界，不描述一套仍可使用的并行模型。

- 不再保留 `hideLevel`、`exactHideLevel`、全局 View Level、Hide to Level / Only Appear on Level 菜单或状态栏层级控制。
- 对象显隐、Selectability、锁定和叠放顺序由所属 View 的 Layer 表达；隐藏不删除模型或投影。
- MDL 的 level/hid/exact 仅在导入时转换为 `Level N` Layer；大于 16 的层级钳位到 16，未隐藏对象归 Default。
- 旧 QDS 的 `hide-level` / `hide-exact` 只在 I/O 读取边界一次性升级为 Layer，运行时不保留旧字段，也不反向导出。
- WFINV 等 MDL 的隐藏 Connector 仍保留为投影，但所属 Level Layer 默认 Visible=false，不会重新显示 target workforce→Workforce 的多余箭头；Selectable 保持内部默认值 true，反隐藏后即可正常选择。

迁移记录见 [Layer 核心模型重构计划](../history/2026-12-08-scene-layers-done.md)。

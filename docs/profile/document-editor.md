# DocumentEditor Profile

## 工具与目的

`profile-document-editor [repetitions]` 直接测量 QDS::Document，不启动 GUI。每轮编辑包含创建、改名、公式、参数角色和参数数值五步；分别构造启用与禁用历史的 Editor，输出命令数、定义 revision 增量和内容 checksum。另测原生 QDS 保存/加载。

```bash
cmake --build <RELEASE_BUILD_DIR> --target profile-document-editor --parallel
<RELEASE_BUILD_DIR>/tests/profile/profile-document-editor.exe 100
```

GUI 同场景回归继续使用 `profile-editor 100`。本任务基线提交为 `9f05e0e`，原始与迁移后 CSV 均保存在用户指定的固定任务临时目录，计划完成前保留。

## 2026-12-17 迁移结果

### 共享 Editor 历史开关

| 操作 | Undo | 次数 | 总 ms | 每轮 us | 命令数 | Definition 增量 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 五步编辑 | ON | 100 | 4.0535 | 40.535 | 500 | 400 |
| 最后一项 undo/redo | ON | 100 | 3.8712 | 38.712 | 500 | 400 |
| 五步编辑 | OFF | 100 | 3.5108 | 35.108 | 0 | 400 |
| 原生保存 | OFF | 100 | 81.3123 | 813.123 | 0 | 0 |
| 原生加载 | OFF | 100 | 7.2483 | 72.483 | 0 | 0 |

- 两种历史模式的编辑 checksum 完全相同，revision 增量相同；禁用模式命令数与 canUndo 均为零。
- 启用历史在这组小对象上每轮增加约 5.4 us，属于保存 ChangeSet 的成本，没有额外模型执行或文件 I/O。
- Editor 原生保存包含 sourceToken 所需的写后读取/hash，不能与只调用 DocumentFile 的原始保存耗时直接等价比较；该成本来自明确的磁盘冲突防护，不在无进一步热点证据时增加缓存。

### GUI 同场景对照

| 操作 | 基线 ms | 迁移后 ms |
| --- | ---: | ---: |
| editor_create ×100 | 67.1998 | 15.1849 |
| editor_undo_redo_macro | 0.2731 | 0.2975 |
| move_undo_repaint | 32.6073 | 24.5646 |
| qds_save ×100 | 1.3394 | 1.3237 |
| qds_open ×100 | 6.0077 | 2.5136 |
| controller_scene_lifecycle | 121.691 | 116.445 |
| document_reset_lifecycle | 197.579 | 193.242 |

没有观察到需要修复的创建、历史、生命周期或原始 IO 回退。单次墙钟差异不作为优化结论；完整计数和 checksum 验证通过，未修改生产算法做性能处理。

# AI 工具 Schema 注册表 Profile

## 场景与命令

2026-12-18，本机 MinGW-w64 GCC 8.1.0、Qt 5.15.18 静态 Release，直接前台运行：

```bash
cmake --build <RELEASE_BUILD_DIR> --target profile-ai-schemas --parallel
<RELEASE_BUILD_DIR>/tests/profile/profile-ai-schemas.exe 1000
```

固定负载为 28 个工具、56 个 input/output Schema、28 个合法输入示例。注册表构造读取 common、工具索引和 28 个工具文件，共 30 份 Qt Resource。每次目录操作取得完整工具数组并按 MCP `tools/list` 的实际需要序列化为 Compact JSON；checksum 累积工具数和字节数。

## 结果

```text
phase,count,total_ms,per_call_us,checksum,tools,resource_reads,json_bytes
index,1,1.8905,1890.5,0,28,30,0
catalog_serialize,1000,1067.05,1067.05,85702000,28,30,85674
```

首次建立不可变注册表约 1.89 ms。完整目录约 85.7 KB，构造后反复序列化约 1.07 ms/次；1000 次之后资源读取计数仍为 30，没有每次重读 JSON 或重建 Schema。每个工具文件在一次读取中同时取得 input/output，避免初始化阶段对同一文件读取两遍。

主要成本是完整契约的 JSON 序列化和响应字节，而不是文件 I/O。`tools/list` 是会话开始时的发现操作，不在每次模型编辑中执行，当前没有性能回退或缩减完整契约的依据，因此不增加缓存序列化结果、懒加载或第二套精简目录。

## 契约验证

```bash
python scripts/docs/check_ai_schemas.py <SOURCE_ROOT>
python tests/ai/check_mcp_schemas.py <RELEASE_BUILD_DIR>/src/ai/zhichangsim-ai.exe
```

第一项使用 `jsonschema` Draft 2020-12 检查 56 个 Schema、28 个正例和 3 个非法输入反例；普通 C++ 构建不依赖 Python/jsonschema。第二项在 `TMP`/`TEMP` 下创建临时工作区，通过真实 MCP stdio 调用全部 28 个工具，共验证 29 个成功响应（含两个独立 close），并逐个执行 outputSchema 校验。该端到端检查修正了 `describe_run.variables` 漏写 `unit` 的 Schema 错误，实际业务协议未改变。

`test-ai` 另固定检查唯一名称、资源读取计数、全部本地 `$ref`、每工具示例、13 种 edit change、Service 分派一一对应，以及代表性合法/非法编辑。

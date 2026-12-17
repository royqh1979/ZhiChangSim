# AI 编辑 Profile

## 工具与目的

`profile-ai-editing [count]` 使用真实 AiDocumentService 和独立 `zhichangsim-ai` QProcess。服务阶段覆盖完整 JSON 元素创建、describe、compile 校验、保存和重开；MCP 阶段在同一进程内重复 create_document 请求并统计实际请求/响应字节。

```bash
cmake --build <RELEASE_BUILD_DIR> --target profile-ai-editing --parallel
<RELEASE_BUILD_DIR>/tests/profile/profile-ai-editing.exe 50
```

## 2026-12-17 结果

| 阶段 | 次数 | 总 ms | 每次 us | JSON/帧字节 |
| --- | ---: | ---: | ---: | ---: |
| service_edit | 50 | 1.5222 | 30.444 | 14869 |
| service_describe | 1 | 0.0351 | 35.100 | 777 |
| service_compile_validate | 1 | 0.4504 | 450.400 | 0 |
| service_save | 1 | 14.1851 | 14185.100 | 0 |
| service_open | 1 | 1.2686 | 1268.600 | 0 |
| mcp_create_roundtrip | 50 | 808.7560 | 16175.100 | 29782 |

- 编辑调用数与请求数一致，没有在 edit/describe 中隐式保存、重开或执行 Run。
- compile 校验只执行一次，保存与打开各一次；MCP create 只建立内存 Editor，不产生 QDS 文件。
- 小结果集下 MCP 进程/stdio 等待明显大于单次服务编辑；这不是 Core 编译热点，不据此增加并发、缓存或跳过分页。
- 保存包含原生 QDS 和 sourceToken 写后 hash，不能与服务编辑耗时直接相加比较。

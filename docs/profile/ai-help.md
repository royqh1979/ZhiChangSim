# AI 领域 Help 索引与分页 Profile

## 场景与命令

2026-12-18，本机 MinGW-w64 GCC 8.1.0、Qt 5.15.18 静态 Release，直接前台运行：

```bash
cmake --build <RELEASE_BUILD_DIR> --target profile-ai-help --parallel
<RELEASE_BUILD_DIR>/tests/profile/profile-ai-help.exe 1000
```

固定负载为 16 个主题、32 份双语言 Markdown。查询依次覆盖 random uniform、stock、monte carlo、causal、array，并混合中英文；分页使用同一正式库和 `functions.random`，仅以 2500 字符的较小页上限增加页数，生产默认上限仍为 12000。checksum 汇总目录命中数、总数和全部页字符数，防止空调用被当作有效结果。

## 结果

```text
phase,count,total_ms,per_call_us,checksum,topics,markdown_reads,content_chars,retained_bytes,max_page_chars
index,1,1.2735,1273.5,0,16,32,61389,122778,0
query,1000,151.322,151.322,3630400,16,32,61389,122778,0
small_page_index,1,0.6913,691.3,0,16,32,61389,122778,2500
paginated_get,2000,25.1009,12.5505,3630400,16,32,61389,122778,2399
```

`retained_bytes` 是按全部 Markdown QString 字符估算的驻留内容字节，不是进程峰值 RSS；它用于审查内容是否随调用重复增长。首次索引读取 32 份文件，1000 次查询和 2000 次分页之后读取计数仍分别为 32，证明请求路径没有重复读取或解析全部 Markdown。内容字符数与保留估算也保持不变。

## 热点与结论

索引耗时约 1.27 ms；分页读取约 12.6 μs/页，主要由游标校验和既有不可变页结果组装构成。查询约 151 μs/次，明显高于分页，因为每次要在 16 个主题中匹配并对标题、关键词和正文执行大小写折叠；这是当前主要计算路径，而不是文件 I/O。当前绝对耗时满足交互式自发现需要，没有性能门槛或用户可见回退证据，因此不增加第二套缓存或倒排索引，也不修改生产代码做预优化。

正常、空查询、大小写、中英文、未知主题、非法参数、较小页边界、代码围栏、UTF-16、游标篡改/跨主题/跨语言、无副作用和 legacy/modern MCP 已由 `test-ai` 覆盖。全部核心注册函数名通过 `builtinFunctionNames()` 对双语言内容逐项核对。

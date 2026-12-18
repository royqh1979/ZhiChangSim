# MinGW 静态 NSIS 与离线文档 Profile

## 工具与复现

本机工具链为 GCC 8.1.0、静态 Qt 5.15.18、NSIS 3.10、Python 3.12、MkDocs 1.6.1、Material 9.8.3 和 mkdocs-static-i18n 1.3.1。文档依赖固定在 `docs/requirements.txt`。

```bash
scripts/msys/build-static.sh \
  --qt-dir <STATIC_QT_PREFIX> --mingw-dir <MINGW_PREFIX> \
  --makensis <MAKENSIS_EXECUTABLE> --python <PYTHON_EXECUTABLE> \
  --build-dir <BUILD_DIR> --output-dir <OUTPUT_DIR> --clean --jobs 8
```

脚本依次执行 configure、compile/link、构建前 PE、MkDocs、CMake install、暂存后 PE、文档/README 检查、卸载清单生成和 makensis。它不会执行 Setup.exe。7z 解包后使用：

```bash
python scripts/docs/check_documentation.py <EXTRACTED_ROOT>
python tests/ai/check_mcp_schemas.py <EXTRACTED_ROOT>/zhichangsim-ai.exe
```

## 2026-12-18 构建结果

干净构建已验证全部 C++ 编译和静态链接：Configure 2 秒、Compile/link 65 秒、构建前 PE 1 秒、MkDocs 3 秒。修正 NSIS 参数转换、版本资源语言 ID 和 UTF-8 BOM 后，正式脚本完整成功执行的增量轮次为：

| 阶段 | 耗时 s |
| --- | ---: |
| Configure | 1 |
| Compile/link | 6 |
| PE check | 0 |
| MkDocs | 2 |
| CMake install、暂存 PE 与链接检查 | 7 |
| makensis | 26 |
| 总墙钟 | 43.17 |

主要打包成本是 NSIS LZMA solid 压缩，干净构建主要成本仍是 C++ 编译。MkDocs 只需约 2–3 秒，没有逐页外部转换进程，未成为瓶颈；没有增加额外缓存或优化。

安装与卸载默认正文提高到 12pt 后，标准脚本增量构建完整通过：Configure 5 秒、Compile/link 27 秒、PE 1 秒、MkDocs 5 秒、暂存 7 秒、makensis 28 秒，总墙钟 111.771 秒；构建系统重生成触发了部分 C++ 重编，本次不是纯 NSIS 重打包计时。

指南重写、本地化产品名与可选组件轮次的标准脚本完整通过：Configure 2 秒、Compile/link 14 秒、PE 1 秒、MkDocs 4 秒、暂存 7 秒、makensis 27 秒，总墙钟 85.738 秒。卸载生成器输出 Main 3、Examples 17、Help 78、AI 2 个文件，四组并集恰好覆盖 100 个载荷且互不重叠。

最终产物：

```text
file=dist/ZhiChangSim-0.9.0.551-win64-setup.exe
bytes=21888358
sha256=f0fc16f4e1d879cb0b6432e4583f04a8f1584d330093827574be20355f14aec6
installed_payload_files=100
installed_payload_directories=14
```

## 解包验收

- 7z 直接解包最终 Setup.exe，不注册系统；100 个暂存载荷与解包文件逐一 SHA-256 相同。
- 两个 exe 的 PE 导入均无 Qt、GCC、libstdc++ 或 winpthread 动态运行时依赖。
- 文档为 23 个 HTML、673 个有效本地链接、12 个发行 README 相对链接、15 个 QDS 和伴生 CSV；完整静态资源、双语 Help 入口与 modeling skill 均存在。
- 解包后的 AI 独立完成 28 个工具、29 个成功响应的真实 MCP/outputSchema 校验，证明内嵌 Help/Schema 不依赖源码目录。
- NSIS 编译结果含 7 个安装页面、4 个 Section（Main 必选，Examples/Help/AI 默认勾选）、2 个卸载页面和两种语言表；中文产品名统一为“知常仿真”。实际启动临时副本检查中文语言页、欢迎页和组件页，主程序灰色必选、三个可选项默认勾选。保留 ManifestDPIAware、InstallerLanguage 记忆和按组件注册标记执行的四组逐文件卸载清单，不存在 `RMDir /r $INSTDIR`。
- 旧 0.9.0.539 MSI 与 CPack 临时输出已删除，不再保留平行 MSI 产物。

未执行真实系统安装、升级/卸载注册或 100%/125%/150% DPI 人工安装界面验收，以避免普通打包修改系统状态；这些场景仍需在明确授权的临时安装环境中验证。纯脚本和载荷调整没有重复业务全量测试。

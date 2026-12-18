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

最终产物：

```text
file=dist/ZhiChangSim-0.9.0.543-win64-setup.exe
bytes=21815419
sha256=d578467181d13a8c02776d6554c8c97c5bfe4dad07269a6dd6d84bfdaa3b74c1
installed_payload_files=99
installed_payload_directories=14
```

## 解包验收

- 7z 直接解包最终 Setup.exe，不注册系统；99 个暂存载荷与解包文件逐一 SHA-256 相同。
- 两个 exe 的 PE 导入均无 Qt、GCC、libstdc++ 或 winpthread 动态运行时依赖。
- 文档为 23 个 HTML、613 个有效本地链接、12 个发行 README 相对链接、14 个 QDS 和伴生 CSV；完整静态资源、双语 Help 入口与 modeling skill 均存在。
- 解包后的 AI 独立完成 28 个工具、29 个成功响应的真实 MCP/outputSchema 校验，证明内嵌 Help/Schema 不依赖源码目录。
- NSIS 编译结果含 6 个安装页面、2 个卸载页面和两种语言表；首项自定义语言页使用 Microsoft YaHei UI 12pt，中文页面显式覆盖 NLF 的宋体 9pt，英文页面使用 Segoe UI 12pt。保留 ManifestDPIAware、InstallerLanguage 记忆和逐文件卸载清单，不存在 `RMDir /r $INSTDIR`。
- 旧 0.9.0.539 MSI 与 CPack 临时输出已删除，不再保留平行 MSI 产物。

未执行真实系统安装、升级/卸载注册或 100%/125%/150% DPI 人工安装界面验收，以避免普通打包修改系统状态；这些场景仍需在明确授权的临时安装环境中验证。纯脚本和载荷调整没有重复业务全量测试。

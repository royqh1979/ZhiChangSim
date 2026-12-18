# MinGW 静态 MSI 与离线文档 Profile

## 工具与复现

`scripts/msys/build-static.sh` 输出 configure、compile/link、PE check、Documentation 和 CPack 分阶段秒数。`scripts/docs/build-html.sh` 另输出每份 HTML 的字节数。使用 `--clean --jobs 4` 可复现干净构建；本机工具链为 GCC 8.1.0、静态 Qt 5.15.18、WiX 3.14.1 和 Pandoc 3.9。

```bash
scripts/msys/build-static.sh \
  --qt-dir <STATIC_QT_PREFIX> --mingw-dir <MINGW_PREFIX> \
  --wix-dir <WIX_V3_PREFIX> --pandoc <PANDOC_EXECUTABLE> \
  --build-dir <BUILD_DIR> --output-dir <OUTPUT_DIR> --clean --jobs 4
```

解包后使用 `python scripts/docs/check_documentation.py <PACKAGE_ROOT>` 检查四份 HTML、本地链接、examples、伴生 CSV 和 skill。该检查不安装 MSI。

## 2026-12-18 干净构建结果

| 阶段 | 耗时 s |
| --- | ---: |
| Configure | 2 |
| Compile/link | 82 |
| PE check | 1 |
| Documentation（四份 HTML） | 1 |
| CPack WIX | 18 |

- 178 个 C++ 编译步骤，9 个静态库/exe 链接步骤。
- GUI exe 42,691,995 字节；AI exe 38,375,733 字节；两个 exe 均无 Qt/GCC/libstdc++/winpthread DLL 依赖。
- 中文 User Guide 14,695 字节，中文 Modeling Language Reference 31,210 字节；英文分别 16,828 和 36,104 字节。
- 函数目录对照 Function.cpp 注册表，144 个注册名称在中英文手册均无遗漏。
- 干净构建 MSI 为 26,804,224 字节；最终自审后增量重建的 `ZhiChangSim-0.9.0.536-win64.msi` 为 26,808,320 字节。
- 管理安装解包后核对 4 份 HTML、50 个有效本地链接、14 个 QDS、external-sales.csv、LICENSE 和 1 份 modeling skill；AI 可从解包目录启动并报告 0.9.0.536。

编译/link 是唯一主要耗时阶段；文档生成约 1 秒，没有成为打包瓶颈。CPack 只安装一次文件清单，没有额外 exe 复制或第二套打包步骤。Pandoc 3.9 对 zh-CN 缺少内置界面翻译数据会输出警告，但 HTML 的 lang、正文、目录和本地链接均已验证，不需要为此引入另一套模板。

此前基础版本和 AI 生命周期修改已完成 Release/Debug 各 63/63 回归；本轮 Help 的 Release/Debug 专项均通过。纯 docs/examples/skill 载荷调整只执行增量或干净打包、解包和链接检查，不重复无关业务全量测试。

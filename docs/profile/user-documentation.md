# 双语离线文档站点构建与验收

## 可重复命令

文档栈版本在 `docs/requirements.txt` 固定。准备 Python 环境后：

```bash
python -m pip install -r docs/requirements.txt
scripts/docs/build-site.sh --python <PYTHON_EXECUTABLE> --output-dir <BUILD_DIR>/docs
python scripts/docs/check_documentation.py <PACKAGE_ROOT>
```

普通应用构建不执行这些命令，也不要求 Python。2026-12-18 本机验证使用 Python 3.12、MkDocs 1.6.1、Material 9.8.3 和 mkdocs-static-i18n 1.3.1；临时虚拟环境位于实际 `TMP` 下的任务目录，构建完成后清理。

## 构建 Profile

指南重写轮次在同一临时任务目录执行完整双语言构建，标准打包中的 MkDocs 阶段为 4 秒。整理后产物为：

```text
language=en    pages=11  html_bytes=397894
language=zh-CN pages=11  html_bytes=365548
site           pages=23  files=78  bytes=4305561
links          673 local links checked
fragments      856 fragment links checked
examples       15 QDS plus external-sales.csv
```

英文与中文分别位于稳定 `docs/en`、`docs/zh-CN` 入口；根首页只负责跳转到英文。整理阶段修正静态资源、语言切换和英文 QDS 的相对路径，并删除离线站点不需要的 404/sitemap。构建只解析一次双语言源，没有逐页面调用外部 Pandoc 进程或访问网络。

当前构建耗时和产物规模没有异常，未增加自定义缓存、增量构建或脚本优化。后续只在重复构建证据显示需要时调整。

## 内容与离线验收

- `mkdocs build` 使用严格配置；QDS 等安装载荷链接在 MkDocs 源树中记为信息，由解包后的全站检查实际验证，站内 `.md` 链接仍由 MkDocs 转换。
- `check_documentation.py` 遍历 23 个 HTML，检查 673 个本地链接、全部图片/脚本/样式、双语入口、折叠导航类、语言切换、主要功能介绍和 examples/skill 完整性；另检查 856 个页内片段。远程资源与 root-relative 离线链接均失败。
- `test-ai helpCatalogAndSearch` 使用核心 `builtinFunctionNames()` 同时核对 AI Help 和中英文人类函数参考，包含紧凑别名 `DELAYN`。
- 真实浏览器 headless 以 `file://` 打开中英文功能总览和建模语言参考四个稳定入口，语言切换与本地资源正常；重写轮次使用 Edge，此前 Chrome 中文排版检查保留有效。未启用依赖文件跨域读取的搜索。
- Release `test-app --suite=TestEditor causalAnalysisDialog` 通过，复核指南所用因果树、深度、WFINV 路径、复制和 PNG 导出场景。纯文档改动未重复业务全量回归。

`examples/README.md` 的 Workforce–Inventory 章节现包含因果树、使用树、真实路径、因果链、原因图和完整 PNG 导出操作，不再只列功能名称。

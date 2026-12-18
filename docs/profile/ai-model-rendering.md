# AI 模型图渲染 Profile

## 工具与目的

`profile-diagram-render [count] [output-directory]` 读取 `workforce-inventory.qds`，重复生成静态 View QImage，再分别编码 PNG/JPEG。输出元素、Route、像素和文件字节；可选目录用于人工检查图片。

```bash
cmake --build <RELEASE_BUILD_DIR> --target profile-diagram-render --parallel
<RELEASE_BUILD_DIR>/tests/profile/profile-diagram-render.exe 20 <OUTPUT_DIRECTORY>
```

## 2026-12-18 结果

| 阶段 | 次数 | 总 ms | 每次 us | 元素 | Route | 像素 | 字节 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| render_model | 20 | 54.8023 | 2740.120 | 33 | 10 | 674730 | 0 |
| encode_write_png | 1 | 10.5305 | 10530.5 | 33 | 10 | 674730 | 2028133 |
| encode_write_jpeg | 1 | 4.6721 | 4672.1 | 33 | 10 | 674730 | 64331 |

- 每轮只读取 Document/View，不执行 Run、外部数据加载或 QDS 保存。
- 静态绘制顺序按元素 ID 固定，QDS 重开后像素一致。
- PNG 无损文件明显大于 JPEG；默认由调用者明确选择格式，不自动切换或压缩模型语义。
- 实际图片已检查，开放 Bezier 路径无填充，Chart 不含 Run 曲线，Panel 只显示当前参数。

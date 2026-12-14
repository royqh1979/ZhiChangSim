# Vensim MDL 导入 Profile

## 用途与输入

`profile-mdl` 直接测量 Release 导入器的完整文本解析、名称转换、Document 建立和 Sketch 映射，不在调试器中计时，不设超出当前需求的性能门槛。输入包括：

- `small_abs`：SDXorg ABS 模型，含 Stock、Flow、Connector 和 Sketch。
- `small_teacup`：SDXorg Teacup 模型，含带空格名称、单位/范围 warning 和仿真设置。
- `wfinv`：仓库内的 `tests/data/wfinv.mdl`，覆盖两个 Stock、三条 Flow、三个开放 Cloud 和 Sketch，验证不遗留孤立 Cloud。
- `game`：SDXorg GAME 模型，覆盖两个 GAME 定义和普通公式还原；不再生成逐元素 Interactive 权限。
- `medium_300_variables`：程序内确定性生成的 60 组 Stock、流入、流出、参数和辅助变量，共 300 个语义变量；开放端点计入输出元素数。
- 可选自定义路径：用于额外本机模型验证，不作为仓库测试依赖。

工具依赖 `QDS::IO`、QtCore 和 `3rdparty/test-models`。每次先做一次 warm-up 并验证导入成功，再重复完整导入；失败会写 stderr 并返回非零。

## 运行

在源码根目录使用 Release 构建：

```bash
cmake --build <RELEASE_BUILD_DIR> --target profile-mdl --parallel
<RELEASE_BUILD_DIR>/tests/profile/profile-mdl.exe 50
<RELEASE_BUILD_DIR>/tests/profile/profile-mdl.exe 1 "path/to/model.mdl"
```

第一个参数是每种输入的重复次数，默认为 50；第二个可选参数只测量指定 MDL 文件。输出为 CSV：

```text
operation,count,total_ms,per_operation_us,model_elements,warnings
```

`model_elements` 包含 Model 与 Diagram 元素及开放 Cloud；`warnings` 是单次导入的非致命降级数量。

## 2026-11-27 基线

环境：Windows 11、Qt 5.15.18 static Release、GCC 8.1.0，直接运行 `R:/build-qds-include-release/tests/profile/profile-mdl.exe 50`。

| operation | count | total_ms | per_operation_us | model_elements | warnings |
| --- | ---: | ---: | ---: | ---: | ---: |
| small_abs | 50 | 7.4437 | 148.874 | 5 | 0 |
| small_teacup | 50 | 12.5931 | 251.862 | 8 | 3 |
| wfinv | 50 | 45.6634 | 913.268 | 32 | 1 |
| medium_300_variables | 50 | 312.979 | 6259.58 | 420 | 0 |

WFINV 使用仓库夹具 `tests/data/wfinv.mdl`。

## 2026-12-12 SimulationRange 自动维护复核

最终代码在元素恢复后复用已解析公式和最终类型生成缺失的默认 Range，不为每个记录额外调用一次公式分析；数字 Flow 的转换边界由 `TestMdlFile::simulationRanges()` 正式覆盖。前台直接运行 `profile-mdl 50`，四种输入均成功，模型元素数与 warning 数保持不变：

| operation | count | total_ms | per_operation_us | model_elements | warnings |
| --- | ---: | ---: | ---: | ---: | ---: |
| small_abs | 50 | 12.3442 | 246.884 | 5 | 0 |
| small_teacup | 50 | 18.8889 | 377.778 | 8 | 3 |
| wfinv | 50 | 68.1055 | 1362.11 | 32 | 1 |
| medium_300_variables | 50 | 2736.07 | 54721.5 | 420 | 0 |

本轮用于确认新增 Range 没有引入重复公式解析或导入失败，不与不同日期和构建目录的历史耗时计算优化比例。

## 2026-12-13 GAME 导入复核

前台 Release 运行三轮 `profile-mdl 50`。GAME 每轮均恢复 7 个模型/视图元素、2 个 interactive 元素和 4 条既有 Sketch 降级 warning；普通 ABS/Teacup/WFINV 和 300 变量模型 interactive 数均为 0。

| 轮次 | game total_ms | game μs/次 | model_elements | interactive_elements | warnings |
| --- | ---: | ---: | ---: | ---: | ---: |
| 1 | 17.5870 | 351.740 | 7 | 2 | 4 |
| 2 | 16.5430 | 330.860 | 7 | 2 | 4 |
| 3 | 16.9268 | 338.536 | 7 | 2 | 4 |

其余输入继续成功导入，元素数和 warning 数保持既有口径。GAME 剥离只进行一次词法扫描和外层括号检查，没有新增公式求值或平行运行路径；测试同时验证普通 Run 与 SDXorg 参考输出一致。

## 2026-12-14 GAME 不再映射 Interactive 权限

当前 `profile-mdl 50` 输出移除 `interactive_elements` 列，不保留旧权限指标；元素数、warning 数和 GAME 普通公式结果仍由测试验证。前台结果为：ABS 60.0784 ms/5 元素/0 warning，Teacup 95.5377 ms/8/3，WFINV 346.979 ms/32/1，GAME 85.0899 ms/7/4，300 变量模型 12528.4 ms/420/0。与迁移前 GAME 83.294 ms 的小幅耗时差异不归因于权限删除；没有新增公式求值或第二套 GAME 状态。

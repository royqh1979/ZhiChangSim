# 参数实验执行器 Profile

## 工具与负载

使用 `profile-experiment <iterations> <steps> <literalCount> <targetCount>`，分别覆盖 Independent、Cartesian、Monte Carlo 和 Latin Hypercube。固定模型含一个 Stock、一个入流、八个普通标量 Literal 和四个公式目标；编译只在计时前完成一次。

正式负载为 `5 1000 8 4`：Independent 每次 16 Case，Cartesian 256 Case，Monte Carlo/LHS 各 16 Case；均另加一次基准 Run。输出矩阵生成耗时、执行总耗时、基准/Case/摘要阶段耗时、实际 Run 数和 checksum。

阶段插桩默认 OFF。需要阶段数据时显式开启：

```bash
cmake -S . -B <RELEASE_BUILD_DIR> -DQDS_PROFILE_EXPERIMENT_TIMING=ON
cmake --build <RELEASE_BUILD_DIR> --target profile-experiment --parallel 4
<RELEASE_BUILD_DIR>/tests/profile/profile-experiment.exe 5 1000 8 4
```

本次在 Windows 11、Qt 5.15.18 静态 Release、MinGW GCC 8.1 下前台执行。计时使用 QElapsedTimer；矩阵、基准 Run、Case Run 和摘要互不嵌套，阶段耗时不作 inclusive 相加。

## 结果

| 模式 | Case 数 | Run/迭代 | 矩阵 ms/迭代 | 总执行 inclusive ms/迭代 | 基准 ms/迭代 | Case ms/迭代 | 摘要 ms/迭代 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Independent | 16 | 17 | 0.010720 | 15.3247 | 0.906300 | 14.2087 | 0.065780 |
| Cartesian | 256 | 257 | 0.141520 | 224.258 | 0.848420 | 219.513 | 1.01614 |
| Monte Carlo | 16 | 17 | 0.010420 | 14.3382 | 0.810700 | 13.3639 | 0.062620 |
| Latin Hypercube | 16 | 17 | 0.010920 | 14.6265 | 0.829580 | 13.6387 | 0.063640 |

校验和：

| 模式 | 矩阵 checksum | 结果 checksum |
| --- | ---: | ---: |
| Independent | 648.00000000000023 | 16273345.999999899 |
| Cartesian | 11264.000000000602 | 282174578.00001448 |
| Monte Carlo | 701.72015268728126 | 17616446.452660229 |
| Latin Hypercube | 703.76179211318924 | 17667502.281807676 |

所有状态、Case 数、Run 数和摘要检查通过。Case Run 占主要耗时，矩阵生成很小；摘要随目标数计量，不改变 Run 数。该结果用于审查执行器边界，不构成对普通 Runner 的性能优化声明。

标准 Release 构建完成后必须将 `QDS_PROFILE_EXPERIMENT_TIMING` 恢复为 OFF；默认配置不增加计时开销。

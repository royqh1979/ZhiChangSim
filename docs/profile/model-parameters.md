# Model Parameters 与 Plan/Slider Profile

## 范围与运行命令

验证 Literal Variable、Stock 初值和 Constant Flow 的固定输入复用，以及同一参数在多个画布 Slider 面板中的刷新边界。使用 Windows、MinGW GCC 8.1、Qt 5.15.18 静态 Release，前台直接运行：

```bash
cmake --build <RELEASE_BUILD_DIR> --target profile-simulation profile-slider-groups --parallel
<RELEASE_BUILD_DIR>/tests/profile/profile-simulation.exe 1000
<RELEASE_BUILD_DIR>/tests/profile/profile-slider-groups.exe 10 20 100
```

核心新增场景使用 Stock 初值 2/3 和 Constant Flow 3/4 交替执行 1000 次，固定共享一个 Plan。Euler 两次推进后单次终值为 8 或 11，累计 checksum 必须为 9500。输出 `simulation_stock_flow_reused_compilations=1`，用于排除隐藏重编译。

## 基线与结果

| 操作 | 修改前基线 | 实现后 | 不变量 |
| --- | ---: | ---: | --- |
| Literal Variable 完整路径，1000 次 | 89.9771 ms | 85.1773 ms | 编译 1000 次，checksum 9000 |
| Literal Variable 复用路径，1000 次 | 2.5109 ms | 2.2900 ms | 编译 1 次，checksum 9000 |
| Stock 初值 + Constant Flow 复用路径，1000 次 | — | 1.8087 ms | 编译 1 次，checksum 9500 |

完整路径和复用路径的差异继续由编译次数支持，不仅依据耗时。新旧 Literal Variable 结果一致；新增两类输入的逐 Case 数值由 Core/UI 测试覆盖，profile checksum 与解析期望一致。

画布 Slider 面板使用 10 面板×20 参数、同一参数更新 100 次：

| 操作 | 实现后总耗时 | 计数结论 |
| --- | ---: | --- |
| create_panels | 89.688 ms | 10 面板、200 Slider、10 Proxy、80 手柄 |
| update_literal | 10.501 ms | 目标刷新 1000，非目标刷新 0，编译修订不变 |
| resize_one | 0.318 ms | 仅目标尺寸改变 |
| view_restore | 54.305 ms | 面板与绑定恢复一致 |
| qds_roundtrip | 109.408 ms | 参数成员与面板数完整恢复 |

没有逐步公式解析、名称查找、额外模型公式任务或无关面板刷新证据，不需要增加缓存或新的执行通道。耗时只用于同场景复核，不作为跨机器门槛。

# 交互式仿真画布 Profile

## 用途与运行

测量 Interactive 会话推进后，把当前值投影到现有 VariableItem 的成本，并检查是否发生重复几何布局、长期编辑 Widget 或全场景重复绘制。

依赖：MinGW GCC 8.1.0、Qt 5.15.18 静态 Release、QDS::Editor；直接前台运行，不使用调试器。

```bash
cmake --build <RELEASE_BUILD_DIR> --target profile-interactive-canvas --parallel 4
<RELEASE_BUILD_DIR>/tests/profile/profile-interactive-canvas.exe 100 200
```

输入参数依次为标量变量数、Forward 步数。模型为 `valueN = TIME + N`，DT=0.01、SAVEPER=1；每隔一个变量设置 interactive。建立会话后计时推进，再单独计时一次完整 Scene render。输出推进/绘制耗时、每次 Item 更新耗时、几何变化数、实际 paint 数、长期 ProxyWidget 数和 checksum。

## 三轮结果

固定 100 个变量、200 步、20000 次当前值更新：

| 轮次 | advance ms | render ms | ns/update | geometry changes | paints | ProxyWidgets | checksum |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 1 | 3.5511 | 10.5619 | 177.555 | 0 | 100 | 0 | 5150 |
| 2 | 3.4767 | 10.4305 | 173.835 | 0 | 100 | 0 | 5150 |
| 3 | 3.7190 | 9.6098 | 185.950 | 0 | 100 | 0 | 5150 |

结论：每个 Forward 只按当前变量集合更新一次 Item；数值以同字号绘制且不改变原元素轮廓，本负载没有布局重排。完整 render 每个变量只绘制一次，没有按值创建 QWidget/Proxy。推进耗时包含 Core 求值、Run 投影和画布更新，不能把总耗时解释为单纯 paint 时间。当前没有证据支持引入第二套数值缓存或逐项控件优化。

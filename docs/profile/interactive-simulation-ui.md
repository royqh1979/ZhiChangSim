# 交互式仿真画布 Profile

## 用途与运行

测量 Interactive 会话推进后，把当前值投影到现有 VariableItem 的成本，并检查是否发生重复几何布局、长期编辑 Widget 或全场景重复绘制。

依赖：MinGW GCC 8.1.0、Qt 5.15.18 静态 Release、QDS::Editor；直接前台运行，不使用调试器。

```bash
cmake --build <RELEASE_BUILD_DIR> --target profile-interactive-canvas --parallel 4
<RELEASE_BUILD_DIR>/tests/profile/profile-interactive-canvas.exe 100 200
```

输入参数依次为标量变量数、Forward 步数。模型为 `valueN = TIME + N`，DT=0.01、SAVEPER=1；全部变量均通过统一的标量当前值资格进入会话，不设置逐元素权限。建立会话后计时推进，再单独计时一次完整 Scene render。输出推进/绘制耗时、每次 Item 更新耗时、几何变化数、实际 paint 数、长期 ProxyWidget 数和 checksum。

## 三轮结果

固定 100 个变量、200 步、20000 次当前值更新：

| 轮次 | advance ms | render ms | ns/update | geometry changes | paints | ProxyWidgets | checksum |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 1 | 3.5511 | 10.5619 | 177.555 | 0 | 100 | 0 | 5150 |
| 2 | 3.4767 | 10.4305 | 173.835 | 0 | 100 | 0 | 5150 |
| 3 | 3.7190 | 9.6098 | 185.950 | 0 | 100 | 0 | 5150 |

结论：每个 Forward 只按当前变量集合更新一次 Item；数值以同字号绘制且不改变原元素轮廓，本负载没有布局重排。完整 render 每个变量只绘制一次，没有按值创建 QWidget/Proxy。推进耗时包含 Core 求值、Run 投影和画布更新，不能把总耗时解释为单纯 paint 时间。当前没有证据支持引入第二套数值缓存或逐项控件优化。

## 2026-12-14 选择后单击输入与 cursor

本项统一名称/当前值的单选后单击编辑、距离/时间阈值和 PointingHand 提示，不保留独立双击分支；Select 与仿真 Cancel 均不注册 Esc。真实 GUI 回归覆盖首次选择、再次单击、Flow/Comment、实际数字键入、Enter、Escape、拖动、长按、多选、undo/redo 和 reset。

`profile-interactive-canvas 100 200` 保留原推进/绘制校验，并新增 1000 次当前值命中与 cursor 切换。修改前一次受环境负载影响的轮次为 advance 19.069 ms、render 66.3258 ms；修改后为 advance 3.5978 ms、render 10.6424 ms，20000 更新、0 几何变化、100 paints、0 Proxy、checksum 5150 均不变。该前后差异不归因为本 UI 改动，也不替代文档中的既有三轮结果。

cursor 场景曾用 Scene 直接调用记录 269.148 ms；最终改为向真实 View 显式发送完整 QMouseEvent，1000 次为 498.248 ms，即 498247.900 ns/次。两种路径不直接比较。最终轮次没有新增 Proxy 或 paint，包含 Scene 命中、选中状态查询和 Qt cursor 更新，不宣称是 self-time。当前没有证据支持增加命中缓存或全场景遍历优化；后续若实际拖动/悬停性能异常，再按同一场景复核。

## 2026-12-14 取消 Interactive 权限后的画布复测

权限迁移后，全部合法标量共用普通实体颜色，Interactive 中不显示普通参数 Slider；Item 不再保存权限位。前台 `profile-interactive-canvas 100 200`：advance 3.8770 ms、render 10.1326 ms、1000 次真实 View 鼠标移动/cursor 更新 955.6914 ms。20000 更新、0 几何变化、100 paints、0 Proxy、checksum 5150 均不变。耗时与其它轮次存在明显环境差异，不用于性能归因；无新增对象或重复绘制路径。

## 2026-12-14 当前值校验器复测

当前值编辑器改为 C locale、ScientificNotation 的 `QDoubleValidator` 后，前台 `profile-interactive-canvas 100 200`：advance 3.1669 ms、render 9.9951 ms、1000 次真实 View 鼠标移动/cursor 更新 516.6296 ms。20000 更新、0 几何变化、100 paints、0 常驻 Proxy、checksum 5150 均保持不变。校验器只在用户创建临时编辑器时构造一个，推进、绘制和 cursor 路径不执行格式校验；没有新增逐元素长期对象、重复遍历或复制。

## 2026-12-14 选中态外部文字颜色复测

选中时仅切换轮廓外名称/当前值的画笔颜色后，前台 `profile-interactive-canvas 100 200`：advance 3.7965 ms、render 10.0612 ms、1000 次真实 View 鼠标移动/cursor 更新 516.8162 ms。20000 更新、0 几何变化、100 paints、0 常驻 Proxy、checksum 5150 均不变；没有新增布局、命中、分配或额外绘制路径。

## 2026-12-15 Interactive 页签可见性修复

`SimulationResultsWidget` 的 Results/Edit history 页面改为构造时加入 QTabWidget，并通过 `QTabWidget::setTabVisible()` 随会话显隐，不再动态 add/remove；两个页面在非活动状态均不显示，也不会脱离容器覆盖 Variable Combo。

真实窗口回归覆盖初始显示、Results/Edit history 切换、停止会话及关闭后重开。前台 `profile-editor 100` 全场景通过，新增 `interactive_tab_visibility` 为 100 轮、总耗时 1277.3 ms、12773 µs/轮。每轮包含一次 Interactive 初始化和一次停止，不是单独 setTabVisible 的 self-time；两轮后页签索引不变，两个页面均隐藏，没有新增 Worker、页面对象或重复投影。

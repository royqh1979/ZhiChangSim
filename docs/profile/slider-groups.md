# 画布 Parameter Panel Profile

## 目的与固定负载

`profile-slider-groups` 用于发现持久 画布 Slider 面板 的重复控件创建、无效刷新和 View 切换成本。使用 Windows、MinGW GCC 8.1、Qt 5.15.18 静态 Release，前台直接运行：

```bash
cmake --build <RELEASE_BUILD_DIR> --target profile-slider-groups --parallel
<RELEASE_BUILD_DIR>/tests/profile/profile-slider-groups.exe 10 20 100
```

三个参数依次为面板数、每面板参数数和单值更新次数。当前固定场景为 10 个面板、每面板 10 个数值参数与 10 个 Lookup 参数、分别执行 100 次数值和 choice 更新；全部控件位于同一活动 Scene，使用真实 DocumentController、SliderGroupItem 和 QDS XML 往返。2026-12-17 混合场景结果见 [Lookup 参数 UI Profile](lookup-parameters.md#6-混合-parameter-panel-与-live第-2-步)。

## 场景与输出

- `create_panels`：创建面板和紧凑控件，输出总耗时、每面板耗时、分配、实际 Slider/Proxy/手柄数。
- `update_literal`：更新同一 Literal，输出目标控件刷新次数、非目标控件刷新次数、面板重建和 compilationRevision；验证同 Literal 多面板同步而其它绑定不被重建。
- `resize_one`：调整一个面板，验证只提交目标尺寸，不重建其它面板。
- `view_restore`：切换空 View 后返回，记录代理与控件恢复成本。
- `qds_roundtrip`：保存并重新打开，验证全部有序绑定和面板数。

输出 CSV 包含操作、次数、总毫秒、归一化微秒、分配/字节、控件刷新、面板重建、编译修订和 checksum。没有滚动条或自动撑大路径。性能审查以计数为主，不根据单次耗时增加缓存、虚拟控件或另一套实时执行通道。

## 2026-12-12 最终结果

前台运行 `profile-slider-groups 10 20 100`，全部综合断言通过：

| operation | operations | total_ms | per_operation_us | target_refreshes | other_refreshes | sliders | proxies | handles | checksum |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| create_panels | 10 | 101.236 | 10123.570 | 20 | 20 | 200 | 10 | 80 | 1000200 |
| update_literal | 100 | 10.870 | 108.699 | 1000 | 0 | 200 | 10 | 80 | 1001200 |
| resize_one | 1 | 0.329 | 328.900 | 0 | 0 | 200 | 10 | 80 | 1001201 |
| view_restore | 1 | 65.898 | 65897.900 | 20 | 20 | 200 | 10 | 80 | 1001202 |
| qds_roundtrip | 1 | 121.591 | 121590.600 | 0 | 0 | 200 | 10 | 80 | 200 |

每个控件初始化执行 compact 模式加载和变量加载各一次，因此创建/View 恢复的目标与其它行各 20 次刷新。100 次同一 Literal 更新仅产生 100×10=1000 次目标刷新，第二行及其它绑定没有刷新或面板重建，compilationRevision 不变。resize 只改变目标几何；View 恢复与 QDS 均保持 10 面板、200 控件、80 手柄和完整绑定，reset 后修订按既有规则前进。

创建和 QDS 的分配主要来自真实 QWidget/Slider 和 Scene 代理，没有证据支持增加第二份 Literal 值、面板缓存或虚拟控件。没有横向/纵向滚动条，也没有非活动 View 的重复刷新。

同一最终代码复跑 `profile-canvas-charts 10 200 100`：重建计数为 10/1/0/10/10/1/1/1，Proxy 10、手柄 80，checksum 保持 10200100/10200101；共享 CanvasWidgetItem 未引入额外重建。`profile-live-simulation 30 2000` 的启动/发布/重建/编译计数为 30/30/0/1、30/30/30/1 和 30/1/1/1，checksum 保持 64096064/124186124。

## 2026-12-14 View 私有对象删除修正复核

前台 `profile-slider-groups 10 20 100` 全部综合断言通过：create_panels 106.064 ms，update_parameter 10.856 ms（108.560 µs/次、6210 次分配、159440 字节），resize_one 0.393 ms，view_restore 66.734 ms，qds_roundtrip 136.740 ms。目标刷新 1000、非目标刷新 0、编译修订不变，10 面板、200 Slider、10 Proxy、80 手柄和 checksum 均正确。本次只改变删除入口的选择类型判断，没有新增控件、遍历或刷新通道。

正式回归覆盖纯面板在 Ask 偏好下不出现局部/全局删除对话框、局部删除不删除 Model Parameter 及 undo 恢复；创建时“选中参数优先，否则全部参数”的既有规则和持久化场景保持不变。

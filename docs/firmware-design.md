# 固件内部设计：模块、中断与时序

[固件入口](../firmware/README.md) · [报文](../shared/README.md) · [开发检查表](engineering.md)

## 运行时调整和编译裁剪是两种操作

| 位 | 功能（按位从低到高） | 编译配置 |
|---|---|---|
| 0–7 | 彩虹波浪、旋转光谱、柔光呼吸、繁星闪烁、往返扫描、按键涟漪、光雨下落、全键常亮 | `-EffectMask` 1–255 |
| 8–11 | 计算器、电脑状态、像素桌宠、学院院徽 | `-AppMask` 0–15，传参前不左移 |

**使用者**：3.4 Studio → 软件设置 → 键盘模块。勾选是草稿，松开按键，点“写入模块配置”并等回读。`available` 是这版固件编入的上限，`enabled` 是实际开启的子集。“全部启用”也不能恢复已裁掉的代码。至少一种灯效，允许关闭全部小程序；纯熄灯用“关闭”。当前程序被关时回主页，当前灯效被关时选可用项，轮播跳过禁用项。桌宠关闭不删除存档。关闭不会释放固件空间，也不会卸载运行时代码。

**开发者**：只有真的减少代码和图片体积、增加新算法时才需重编并升级。例如只留波浪 + 涟漪、计算器 + 桌宠：

```powershell
./tools/build.ps1 -Target Firmware -EffectMask 33 -AppMask 5
# 输出 firmware/build/Release-fx33-app5/，不覆盖全量版
./tools/build.ps1 -Target Firmware -EffectMask 128 -AppMask 0
```

后者是测试用的最小组合。`tools/test.ps1` 查 ELF 符号、比较大小并检查全量 HEX 未被覆盖；还会枚举 255 × 16 = 4080 种运行时组合，**并非逐一编译 4080 套**。`Modules_Restore` 用可用位过滤已保存禁用位；若裁剪导致灯效全部不可用，恢复编入的灯效。编译开关并不改变协议 ID。保留首页和灯光控制页。

## 灯效模块

从 [solid.c](../firmware/App/panel/effects/solid.c) 看最短路径。`effects/effect.h` 的 `EffectFrame` 有灯位、编号、亮度预算、主色、相位、动画时间。`engine.c` 通过函数表逐灯调用。普通效果只算颜色，不读取 HAL 时间、不操作 DMA、不改全局输入。`hue()` 输出 Q3 定点值。`Light_Tick` 用毫秒差和倍率更新动画时间，间隔不足 8 ms 不推进；自动轮播每 4400 ms 选下一项。这两个值不是屏幕刷新率。

**练习：让彩虹波浪沿另一方向走。** 在 [wave.c](../firmware/App/panel/effects/wave.c) 把相位里的 `+ 76 * frame.x` 改成 `- 76 * frame.x`，同时改 `desktop/frontend/src/effects.js` 对应 `wave` 的横向系数。保留 `frame.level` 和 `hue()`，避免绕过颜色预算。跑 `ctest -R 'dither|v2|ripple' --test-dir build/host` 及浏览器测试。涟漪有独立的 `Wavefront` 队列与 17×17 距离缓存；每次按下是一个新波源，不清空队列。不要在 `pixel` 里推进时间，否则同一帧不同灯会错相。

## 面板小程序

[registry.c](../firmware/App/panel/registry.c) 将固定页面 ID 映射到 `PanelApp`，`App_Slot` 才是动态压缩后的菜单序号。`controls.c` 和 `drawing.c` 都应按同一个槽取对象，不能写死第几个按钮。`panel/private.h` 仅限内部；`inspector.h` 用于预览与测试，不是硬件驱动入口。

| 回调 | 约束 | 示例 |
|---|---|---|
| `init` | 上电或预览恢复前初始化；不依赖其他程序先执行 | 计算器清空运算状态 |
| `tick(now)` | 对每个已启用程序调用，不保证当前可见。按时间差更新，只有可见时才标脏 | `apps/pet.c` 动画与成长、`monitor.c` 过期清图 |
| `tap(Point)`、`keys(presses)` | 只接收当前页的交互。按键是物理位置位图，不是重映射后的 usage | `calculator_app.c` 的清除、退格与数字输入 |
| `render` | 只画当前 8 行，可被重复调用；不要在这里扣食物、取时间或产生新随机状态 | `badge.c` 是无状态的最小实现 |
| `snapshot(out)` | 返回有效字节数，必须与 `preview.c` 长度、范围和小端解析成对修改 | `pet.c` 额外 12 字节；还原后与板端像素逐点比较 |

`panel` 和 `touch` 仍是单实例状态。应用私有状态由各自源文件拥有；PC 渲染通过同一 C 逻辑的独立 DLL 恢复状态，不能从多个线程同时调用。不要在业务层引入 `HAL_`、`USBD_` 或包含 `.c/.inc`。如果增加第九个灯效或第五个程序，当前 8+4 位布局已用满：先设计新能力与兼容方案，再同步枚举、注册、掩码校验、菜单分页、可裁剪桩函数、快照、前端和测试。不能直接重用已发布 ID。新 `.c` 由 `firmware/cmake/panel.cmake` 自动发现。

## 中断规范与当前实现

数字越小优先级越高。表中是工程里受检查的五条 IRQ，不是整张向量表。

| 优先级 | 中断 / 入口 | 允许做的事 |
|---|---|---|
| 1 | TIM1 RGB，DMA2 Stream5 | 发布完成、切换已准备好的缓冲，出错拉低；不在 ISR 计算颜色 |
| 2 | OTG FS | HAL/USB 栈处理，记录会话、LED 锁定、传输完成时间，复制最多一条 32 B 命令 |
| 3 | SPI1 LCD，DMA2 Stream2 | 标记结束或错误。等待总线空闲和触控借用放前台 |
| 4 | TIM2 CC1 | 判断来源、重装下个比较点、固定四列采样与消抖入队、记录错过周期 |
| 5 | EXTI0 触控 | 处理边沿。真正的转换和 UI 点击判定在前台 |

**中断只做有上界的事。** `TIM2_IRQHandler` 的采样含固定 GPIO 稳定等待，不是零耗时。改 GPIO、时钟、滤波或优先级后，需实机测 ISR 最坏时长与组合负载。禁止 `HAL_Delay`、等待忙标志、动态分配、格式化日志、Flash 擦写、屏幕绘制和无限补采样。DMA 出错要有停机标志，不能在中断里反复初始化。`tools/audit.py` 是静态筛查，不展开全部间接调用。

```c
IrqState previous = Irq_Save();  // 保存调用者的 PRIMASK
local = shared_state;            // 只交换必要的元数据
Irq_Restore(previous);           // 不直接 __enable_irq()
// 耗时工作放在恢复后；临界区不能提前 return
```

- [irq_guard.h](../firmware/Platform/irq_guard.h) 用 DMB 约束交接顺序。`volatile` 不提供复合操作原子性。`rgb.c` 的 active/pending/可写缓冲不能同时由 DMA 和前台改写。`Hid_ServiceKeys` 在短临界区内检查并提交报告；不得把重试或同步等待加进去。
- [scan_schedule.h](../firmware/Platform/scan_schedule.h) 从上次比较点定相，错过则计数，预留 4 µs 写比较和状态寄存器；无符号差跨计数器回绕。`test_irq` 验证嵌套屏蔽与 80 万个时间组合，不代替真实抢占测量。
- USB 是单槽邮箱，不是无限队列。OUT 回调先复制再置位，主循环复制到局部后解锁执行，发送前再比对会话，断开后不能把上个连接的回复给新设备。桌面一次只发一个命令。单 Bank Flash 操作仍可能延长取指停顿；只在松键且显式提交时写，不保证保存过程中零延迟。

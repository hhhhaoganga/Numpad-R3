# 固件开发 · STM32F411 R3

[手册首页](../README.md) · [模块与中断规范](../docs/firmware-design.md) · [USB 协议](../shared/README.md) · [更新与回退](../docs/flash.md) · [桌宠动画](../docs/pet.md)

## 常用命令（从仓库根执行）

```powershell
./tools/build.ps1 -Target Firmware                   # Release，-Os
./tools/build.ps1 -Target Firmware -Config Debug     # -Og -g3，调试符号在 ELF
./tools/build.ps1 -Target Tests
ctest --test-dir build/host --output-on-failure
./build/tests/ProtocolTest.exe
```

板端 ELF、MAP、HEX、BIN 在 `firmware/build/<配置>/`。调试器读 ELF，升级脚本用同名的 HEX 和 BIN，**不直接刷扁平 BIN**。根 CMake 构建 Windows 版仿真库与测试；`firmware/CMakeLists.txt` 才是 ARM 目标。开发分支不依赖旧磁盘绝对路径。`Numpad_R3.ioc` 是硬件配置输入，**日常构建不要重新生成**。若确需 CubeMX 修改，单独开分支并审查 `Core`、`USB_DEVICE`、CMake、启动文件和链接脚本差异，保留自定义描述符、IRQ 回调、TIM2、Flash 分区和 `.retained`。自动生成成功不等于合并成功。

## 一次按键经过哪里

```text
TIM2 CC1 → Matrix_Read → Keys_SampleAt → 消抖 / 物理状态 FIFO
                                          ↓
主循环 Runtime_Poll → Hid_ServiceKeys → Keys_Route → USB 键盘 / Consumer 报告
                                          └→ 计算器本地按键、触发涟漪
USB OUT → 单槽邮箱 → Hid_ServiceCommands → Commands_Run → 键位、模块、面板、性能
触摸采样 → Pad_Sample → 控件或页面 → dirty → Page_Render → Delta_Compare → SPI DMA
```

| 改动 | 入口与状态归属 | 第一组测试 |
|---|---|---|
| 启动和恢复 | `Core/Src/main.c` → `App/boot.c`、[runtime.c](App/runtime.c)。`Runtime_Init` 读配置、初始化面板、恢复禁用位，然后启动灯、屏和扫描。外部复位有 650 ms 二次复位窗口，普通上电不等此窗口。 | `irq`，另需实机复位与冷启动 |
| 矩阵与全键 | [matrix.c](BSP/matrix.c) 上拉行、开漏列，逐列拉低，固定稳定时间；[keyboard.c](App/keyboard.c) 管原始值、候选沿、稳定值、32 深度 FIFO 和物理峰值。输入和改键以不同坐标表示，查共享表。 | `keyboard`、`performance`、`test_netlist.py` |
| HID 与改键 | [hid_transport.c](App/usb/hid_transport.c) 管会话、收发和忙状态；[commands.c](App/usb/commands.c) 管应用分发；[keymap.c](App/keymap.c) 管持久化。媒体释放不能被下一次按下合并。 | `keymap`、`modules`、`ProtocolTest.exe` |
| 灯 | [engine.c](App/panel/effects/engine.c) 管动画时钟、效果选择和轮播；[dither.h](BSP/dither.h) 转定点通道预算；[rgb.c](BSP/rgb.c) 管三缓冲、TIM1 DMA 和故障熄灯。 | `dither`、`ripple_trace`、`v2` |
| 触控与 UI | `BSP/touch.c` 是实际采样，**不是 I²C**。LCD 传输完成后借 PA5/PB5，触控 DOUT 在 PA1，显示 MISO 在 PB4。`App/panel/touch.c` 管三点校准、菜单和脏行，`controls.c` 按当前可用模块分发。`BSP/cal_store.c` 管校准记录。 | `pad`、`delta`、`pet` |
| 显示与镜像 | [drawing.c](App/panel/drawing.c) 与 `apps/` 只画当前 8 行。`BSP/lcd_delta.c` 比较差异，`display.c` 管 SPI DMA；`snapshot.c` 发状态，`preview.c` 只在 PC 渲染目标启用。 | `delta`、`calc`、`pet`、跨端像素比较 |

## 容易误读的参数

- 本板运行时按 **96 MHz** 校验。TIM2 是 1 MHz 时间基。办公：周期 1000 µs / 按下消抖 5000 µs；均衡（默认）：250 / 1000；竞技：250 / 0。释放都是 5000 µs。切档前松键，竞技可能误触。4 kHz 是矩阵采样，不是 4 kHz 的 USB。USB FS 的轮询间隔为 1 ms，报告有变化才提交。
- LCD 使用 SPI1，PCLK2 为 96 MHz。`Display_Init()` 复位、读 ID、初始化时用 6 MHz（/16），`0x29` 开显示后切到 24 MHz（/4）写窗口与像素。重新探测时先恢复低速。`.ioc` 里的 6 MHz 是初始化值；触控仍使用 GPIO 时序。状态中的 `frames` 统计 MCU 完成的脏区绘制批次，不等于屏幕扫描频率。换屏或加长连接线后应检查花屏、色块和触控。
- `performance.c` 的延迟始于**首次检测**，止于 USB 传输完成中断内的时间采集，不包含机械行程、下次采样前等待和应用程序响应。最近 256 次按下统计在内存中，不能作为端到端结果。
- 17 颗 RGB 是一条串行灯链，不是 51 路 PWM。按 GRB 顺序、每灯 24 位，TIM1 每位 120 个时钟，8 个子帧保留低亮度细分。`rgb_budget(n)` 取 `max(n, round(255*n²/900))`，1–30 档，50% 对应 64、100% 对应 255。每子帧同一灯三通道合计不超过 255。这是码值，不是电流或热裕量测量。电源和压降要实测。USB 挂起时灭灯。
- 校准和改键属于不同分区。旧记录保留字节为 0，按禁用位解读即默认全开。固件首次启动不是清配置。刷回旧版后若在旧版保存改键，可能清掉模块禁用位。

## 预览与资源

先跑主机测试，`build/host/build/` 会有 `*.raw`。用 `.local/venv/Scripts/python.exe -X utf8 firmware/tools/preview.py` 生成六页拼图，`preview_panel.py` 生成三页版本。`assets.py` 转院徽，`pixel_pals.py` 转桌宠，`generate_labels.py` 从系统 `msyhbd.ttc` 生成字形。三者会写 `App` 中对应生成头，只有有意改素材时运行。字库生成依赖本机字体，普通构建直接使用已提交的头文件。`compare_ripples.py` 是旧式两套轨迹 A/B 绘图工具，需预先提供 v1/v2 文本，日常回归使用 `ripple_trace`。

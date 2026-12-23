# NUMPAD Display · Windows 扩展桌面与 USB 投屏

**扩展屏**会在 Windows 显示设置中增加一个独立桌面。**窗口投屏**只采集所选窗口的客户区。**像素时钟**由电脑端本地绘制。三种模式都能通过同一根 Type-C 线把画面发往 240 × 320 的 R3；均不注入触摸操作。原版 3.4.2 只能做电脑端预览，实际发送需要带 WinUSB 接口的实验固件。

![内置像素时钟，本地预览，不是设备实测帧率](display-lab.png)

## 构建与运行

在仓库根目录用 PowerShell 7 和 [开发环境](../README.md#第一次接手) 构建。发送端是独立的 .NET Framework 4.8 x64 WinForms 程序，不需要打开 Studio。编译需要 PATH 中的 x64 MinGW-w64 GCC 和 MSBuild；先退出要覆盖的 Display 实例。复制程序时请保留同目录的 `R3SoftwareDevice.dll`。

```powershell
./tools/build.ps1 -Target Display
& './build/display/NUMPAD Display.exe'
```

### Windows 扩展屏

1. 连接一台带实验固件的 R3，完成触摸校准并退出计算器，停止其他投屏。Studio 可以保持托盘运行。选 **画面来源 → Windows 扩展屏 / 独立桌面 → 启动扩展屏**。也可以用 `& './build/display/NUMPAD Display.exe' --extend`。默认竖屏 720 × 960，按 3:1 缩至面板。启动前勾选横屏可请求 800 × 600 并把画面顺时针旋转 90°。
2. 每次启用都会请求管理员确认。首次还会下载固定版本的 [Virtual Display Driver](https://github.com/VirtualDrivers/Virtual-Display-Driver/releases/tag/26.12.3) 并由 Windows 验证安装。仅使用 x64 Driver Only；驱动签名方为 SignPath Foundation，不是 Microsoft WHQL 签名。本地构建的 EXE 没有代码签名。遇到策略拒绝、文件来源不明或签名异常请停止，不导入证书或关闭签名检查。
3. 出现「正在扩展」后，点 **系统显示设置** 可核对新增屏幕。它放在最右侧屏幕的右边，顶边对齐。从该屏幕上半部向右拖动窗口，或选中窗口后按 **Win + Shift + →**。网页可放大字号；适合状态看板、歌词、时钟，不适合视频。Windows 模式的 60 Hz 不是 USB 实际帧率。
4. 停止前可将窗口移回原屏幕。点 **停止**、关闭程序、触摸键盘屏幕或断开设备时结束会话。临时设备移除，驱动包保留在 Windows 驱动存储。切换方向要先停止再启动。更改显示拓扑时程序会停止采集，避免显示器编号变化时误投其他屏幕。

**安装与故障定位**

- 首次下载的压缩包位于 `%LOCALAPPDATA%\NUMPAD\Display\VDD-26.12.3-x64.zip`，大小 189381 字节，SHA256 `9238068c6288e05445381e7bfb111d71e1a554d44f5f9293d5156d181c83c066`。断网环境也可先放入对应的上游原包。普通进程与安装助手分别验证字节。日志 `extension.log` 位于相同目录，记录启动、设备枚举、首帧确认和错误，不写入桌面图像。
- 驱动读取 `C:\VirtualDisplayDriver\option.txt`。助手只创建新目录，会话结束时仅清理内容未变的模式文件与空目录。已有同名目录或 `HKLM\SOFTWARE\MikeTheTech\VirtualDisplayDriver` 配置时，此版本拒绝启动，不覆盖其他 VDD。非正常断电残留时先确认没有在用的 VDD，检查文件归属，必要时手动备份移走，勿删除他人配置。
- 只有 `SWD\NUMPADR3\LCD` 新增为独立目标且原显示器位置、尺寸和方向保持不变才允许采集。若 Windows 将设备设为复制而非扩展，打开系统显示设置，只将新增的虚拟显示器改为扩展。遇到超时先查日志和设备管理器；原有投屏模式无需显示驱动。
- 不再使用时退出 Display 即可。若要移除驱动包，先用 `pnputil /enum-drivers /class Display` 核对原始名称 `mttvdd.inf`、提供者 MikeTheTech、版本 `26.12.3.103` 和本机分配的发布名称。确认没有其他程序共用后，在管理员终端用 `pnputil /delete-driver oemNN.inf`，把 `NN` 换成本机核对出的编号。若提示在用，不要强制删除。不要卸载显卡、GameViewer 或键盘接口。

**开发与验收**

- `DriverPackage.cs` 验包与预置；`DisplayOwner.cs` 在辅助进程中通过 `SoftwareDevice.c` 调用 [SwDeviceCreate](https://learn.microsoft.com/windows/win32/api/swdevice/nf-swdevice-swdevicecreate)，持有句柄直到收到停止信号或父进程退出。`MonitorModes.cs` 定义驱动模式。无需常驻系统服务。
- `ExtendedDesktop.cs` 在发送线程等待新路径稳定。`DisplayTopology.cs` 用 `QueryDisplayConfig` 和适配器路径核对设备，不写死 `DISPLAYn`。仅对新增目标使用 `ChangeDisplaySettingsEx`。`MonitorCapture.cs` 读取设备专属 DC 并合成该区域内的光标，采集前后均检查路径。`WindowCapture.cs` 负责等比缩放和旋转。画面经过下面的 R3D1 编码和 USB 确认流程；这不是 Type-C 的 DP Alt Mode，必须保持发送程序运行。
- 默认 `CastTests.exe` 用合成拓扑验证无新增、镜像、重叠、布局变化、无关虚拟显卡及驱动包校验失败。手动在 Display 中启动扩展屏后，另运行 `./build/tests/CastTests.exe --extension`，会在 R3 上短暂显示测试窗口并检查变色色块，不保存屏幕截图、不再次打开 USB。停止后核对显示器数量和布局恢复，然后再次启动，验证系统分配不同编号也能正确识别。
- 本机竖屏测试：Windows 从两块活动屏幕变成三块，新增 720 × 960，原两屏仍为 2880 × 1800 和 1920 × 1080。60 次测试色块采样全部匹配，收到键盘首帧确认；停止后恢复两屏，再次启动成功。这验证了桌面采集和传输，不等于用相机测得 LCD 实际帧率或色准。

### 指定窗口和内置时钟

1. 默认只在电脑上预览内置像素时钟，不会自动选择窗口、打开 USB 或修改开机启动项。指定 `--clock` 可直接投送内置时钟，不能通过此参数采集其他程序。
2. 点 **刷新窗口**，选择一个有标题的窗口，选择等比完整显示或居中裁切。横屏会先缩放至 320 × 240 再顺时针旋转。点 **本地预览** 核对内容。窗口内的文字、通知等也可能显示在键盘上。
3. 比较动态内容与静止画面。下拉框是采样上限，统计栏是有变化的帧数、编码数据量、平均每个更新帧的矩形数，不包含 USB 控制、总线开销。静态画面 0 fps 属正常现象。
4. 连接实验固件，完成触摸校准，退出计算器和测试色条。先试内置时钟，点 **开始投屏**。收到首帧确认后才显示「正在投屏」。此时统计只计入已确认的帧，不是屏幕物理扫描频率。
5. 点 **停止**、触碰键盘屏幕或在 Studio 切换页面可退出。断流超过约 2 秒时设备放弃会话，丢弃局部刷新基准并恢复本地界面。恢复后先松开触屏再点按。重新开始时必发完整画面。Studio 数字孪生仍重建本地页面，不镜像投屏像素。

**窗口模式的捕获边界：** 仅调用指定窗口的 `PrintWindow`，不回退到全屏截图。关闭、最小化或窗口身份不符时停止。部分硬件加速、受保护或无响应的窗口可能返回黑画面、旧画面或阻塞采集。此时换用普通窗口；若停止一直未完成可直接关闭发送端。窗口采集不在 UI 线程，设备端有独立超时。窗口尺寸上限为单边 8192、总计 16777216 像素。

## 构建实验固件与恢复

```powershell
./tools/build.ps1 -Target Firmware -DisplayLab
$lab = './firmware/build/Release-display/Numpad_R3.hex'
# 下面仅演示本次板上运行的代码与默认构建完全一致的情形。
$current = './firmware/build/Release/Numpad_R3.hex'
./tools/flash.ps1 -Hex $lab -FromHex $current  # 离线演练，不写入
Get-FileHash $lab
```

- 默认 `./tools/build.ps1 -Target Firmware` 仍是原 HID 固件。实验版使用相同分区和 HID 报告，USB 设备版本号 `0x0350` 用于区分复合接口，不代表发布了 3.5.0。**升级前单独留存当前已验证的 HEX/BIN 和摘要**，确保 `-FromHex` 指向板上实际程序对应的一对文件，而不是任意本地构建。
- 真机操作先退出 Display、Studio 和其他同步程序，准备 SWD 恢复条件，依照 [烧录与回退](flash.md) 完成目标核对、全片备份、分区升级和回读。严禁整片擦除或整段写入 BIN。烧录脚本检验 HID 与原功能，不等于投屏已验收。
- **无法枚举时**：断开 Type-C，按住物理 **Num + Enter** 插线再松开。本次启动跳过复合描述符，使用原 HID；不改键位、不清存档、不自动回滚。普通重启重新启用实验接口。只有固件能启动且矩阵正常时这个入口才有效。若 HID 仍不工作，停止反复尝试，按恢复文档检查 SWD 条件。不要把键盘或整台复合设备强制绑定到 WinUSB。
- 回退时目标 `-Hex` 改为之前备份的稳定版，`-FromHex` 改为**实际已刷入**的实验版。即使通过组合键临时恢复 HID，Flash 中仍是实验版。先离线校验，再按原流程授权目标摘要。

## 实现与协议 R3D1

- [协议常数](../shared/protocol/display.json) → `python tools/generate.py` 生成 C 和 C# 定义。原 HID 键盘、媒体和配置仍走接口 0。接口 1 为厂商接口，MS OS 2.0 功能描述符只为此接口声明 WinUSB。主机按 GUID、VID/PID 和 `MI_01` 枚举，找不到或多台时不打开任何设备。
- [发送端](../desktop/display/)：`WindowCapture` 采集和缩放，`Encoder565` 先量化再按 8 × 8 块与**已确认**的基准对比，横向合并连续变化块；`CastWorker` 只保留一帧在途，`CastLink` 负责传输和确认。压缩相对量化后的 RGB565 无损，缩放和 RGB565 量化本身会损失信息。
- [USB 分发](../firmware/App/usb/cast_usb.c)：Bulk OUT `0x02`，64 字节包。64 槽队列留一槽判满，满时暂停接收，取走包后重新挂接。中断只负责搬运及控制请求；[前台服务](../firmware/App/cast/service.c) 每轮最多处理 4 包或 1 个矩形。LCD 沿用 24 MHz SPI 和原 DMA 缓冲。最后一个矩形 DMA 完成才确认帧；不保证 LCD 面板扫描无撕裂。
- [C 解码器](../firmware/App/cast/stream.c)：不依赖 USB 分包，最多暂存一条 240 × 8 × 2 的数据，输出复用原显示条带，不申请整屏帧缓冲。首帧序号 1，必须按顺序覆盖 40 条全宽窗口。后续矩形按行优先排布、不重叠。无变化只做约 350 ms 的状态保活。坏包和计数不符需要新会话。

除 RGB565 按高字节先发以外，多字节整数字段均为小端。`wIndex=1` 用于以下两个接口控制请求。

| 消息 | 布局 |
|---|---|
| 启停 `41 52` | `wValue` 为非零的 16 位会话号，0 停止；无数据段 |
| 查询 `C1 51` | `wValue` 为会话号；回复 16 字节：`R3D1`、会话号 u16、状态 u8、块边长 u8、已完成帧号 u32、宽高各 u16 |
| Bulk 帧头 | `R3D1`、会话号 u16、连续帧号 u32、矩形数 u16 |
| 矩形头 | 横坐标、纵坐标、宽度、编码各 u8，负载字节数 u16；坐标和宽度单位为块，高度固定 1 块 |
| 矩形负载 | 0 原始像素；1 单色；2 颜色数 u8、2–16 色调色板和高位优先的 1/2/4 bit 索引；3 重复次数 u8 + RGB565 的游程序列 |

状态码：0 停止、1 活跃、2 输入错误、3 断流超时、4 本地退出或当前页面不允许、5 LCD 故障。

## 验证

```powershell
./tools/test.ps1 -Development
# 以下可选，要求 Windows 交互式会话，只创建并采集测试程序自己的窗口
./build/tests/CastTests.exe --window
```

`test_cast` 用 ST USB 头文件与外设替身检查描述符、队列反压、会话隔离、末条 DMA、触摸退出、回绕超时和恢复键。`CastTests` 将 Windows 编码结果送入同一份固件 C 解码器，比对 190 帧 RGB565，包括键盘页面、内置时钟、随机数据、四角与跨块变化，并另测畸形输入。`--window` 额外检查预览、窗口抓取、缩放、旋转、隐藏来源，输出 `build/tests/display-preview.png`。

## 真机测试与结果

`--hardware` **会接管 R3 屏幕约 23 秒**，不烧录、不改键位、不截取个人窗口。仅在连接一台运行实验固件、已完成校准且位于首页的 R3 时手动执行。先关掉其他 Display 发送端；不要使用测试过程中的键盘画面处理敏感信息。常规回归和 CI 不执行这个入口。

```powershell
# 在仓库根目录，先通过 ./tools/test.ps1 -Development 编译测试程序
./build/tests/CastTests.exe --hardware
```

[实机测试代码](../desktop/tests/CastHardware.cs) 使用和发送端相同的 WindowCapture、Encoder565 和 CastLink。曲线来自自建的 240 × 320 测试窗口，原始像素压力测试直接生成 RGB565 数组。采样上限和有变化的帧数不是同一指标。若需重现同时查询 HID 的负载，可并行读取状态和扫描统计；测试程序本身只走 WinUSB。

R3 样机，固件提交 `ba9fb48`，设备版本 `0x0350`，24 MHz SPI。Windows 同时枚举 `MI_00` (HidUsb) 和 `MI_01` (WinUSB)。下表为缩短发送端短帧确认等待后的一次本地记录；时间从写入 Bulk 前到收到该帧的 DMA 完成确认，不含窗口生成、LCD 物理扫描或用户看到画面所需的时间。速率按整个测试段统计，不是性能保证。

| 场景 | 测试段 | 已确认更新 | 平均图像负载 | 发送至确认中位数 |
|---|---:|---:|---:|---:|
| 像素时钟（20 次/秒采样） | 4.21 s | 11.88 帧/秒 | 2.4 KiB/s | 7.11 ms |
| 静态时钟，保持心跳 | 2.61 s | 0 帧 | 0 KiB/s | 无图像传输 |
| 三条滚动曲线（30 次/秒上限） | 5.52 s | 16.65 帧/秒 | 64.4 KiB/s | 42.01 ms |
| 全屏渐变，每帧 153852 字节（含协议头） | 4.51 s | 3.55 帧/秒 | 533.0 KiB/s | 283.71 ms |

停止图像和心跳 2.6 秒后读到设备超时状态，随后重建会话并收到新帧确认。并行进行 130 轮 HID 轮询，矩阵扫描统计为 4000 Hz，漏扫、键盘队列溢出和设备错误无新增；RGB 计数持续增长。此轮无物理按键样本，不能据此推断按键响应延迟或 USB 回报率。运行正式 Display 时还核对了托盘 Studio 状态同步与投屏可并行工作。

**仍需人工验证：** LCD 画面与颜色是否正确、长按和多键组合、触摸返回、拔插、物理组合键兼容启动与稳定版回退。样机读屏 ID 为 `0xFFFF`，只能从软件确认 SPI 传输完成，不能从 ID 或 ACK 得出面板实际成像结果。

# NUMPAD Studio 上位机开发

[手册首页](../README.md) · [面向使用者的说明](使用说明.txt) · [建模](../hardware/README.md) · [报文](../shared/README.md) · [诊断](../docs/engineering.md)

## 起步与断点

先在仓库根执行 `./tools/setup.ps1 -Development`。Visual Studio 打开 [Numpad.sln](../Numpad.sln)，选 `Debug | x64`，启动项目为 [Studio](Studio.csproj)。项目在编译前调用 `tools/build.ps1 -Target Resources`，产生 C 渲染 DLL 和前端，再编译 C#。不要把项目切成 Any CPU。命令行等价入口：

```powershell
./tools/build.ps1 -Target Studio -Config Debug
& './build/desktop/NUMPAD Studio.exe' --offline
```

Debug 项目预设 `--offline`，首次 F5 请核对调试参数。此模式用单独的 `WebView-dev` 数据目录，可用 F12；不枚举 HID、不读写自启首选项，不假装接上真键盘。可看模型、界面和本机曲线。需要连接态操作时，用下面的模拟测试；**确认要操作实机时**再移除参数启动。退出进程后再重编，避免文件被占用。普通运行的右上角关闭可能只是收进托盘。

```powershell
./tools/build.ps1 -Target UI        # 只构建浏览器资源；改完刷新离线窗口
. ./tools/common.ps1; Use-Node
npm.cmd --prefix desktop/frontend test
./tools/build.ps1 -Target Tests
./build/tests/ProtocolTest.exe      # 在内存中连到 C 测试桥，不用 USB
```

`test-map.cjs` 与 `test-twin.cjs` 用本机 Chrome 拦截 `studio.local`，注入模拟消息。可在前者设置 `MODULE_PREVIEW` 环境变量为输出 PNG 的绝对路径，重跑生成下图。`build/previews/` 另有改键、选键与窄窗口截图。`--preview` 是自动截图并退出的内部入口，不是交互调试参数。

![草稿中刚取消旋转光谱与像素桌宠，写入前设备不变](../docs/studio-modules.png)

## 跟一次“写入模块配置”

1. [modules.html](frontend/src/modules.html) 只展示板端编进来的位。[modules.ts](frontend/src/modules.ts) 的 `editModule` 只改本地草稿；写入按钮才执行 `applyModules`。例如上图将 4095 清除 bit 1 和 bit 10，得到 3069。若版号是 3，前端发 `modules:3:3069`，并置忙。
2. [bridge.ts](frontend/src/bridge.ts) 的 `post` 走 WebView2。断点设在 [WebView.cs](native/Shell/WebView.cs) 的 `WebMessageReceived`：只收本窗口指定来源的消息，检查能力、命令格式后入队并唤醒后台。不要让页面传任意文件路径、原始 USB 包或可执行命令。
3. [DeviceWorker.cs](native/Shell/DeviceWorker.cs) 的 `Loop()` 独占设备流，取出命令后调用 [Modules.cs](native/Device/Modules.cs) 的 `WriteModules`。先核对版本与可用位，`Ask` 发 `0x4E`，回读模块和键位。两者共享版本号，发生冲突需重读，不能自动重发写操作。
4. [Status.cs](native/Device/Status.cs) 汇总键盘状态；WPF Dispatcher 把 JSON 发给当前代 WebView。[studio.ts](frontend/src/studio.ts) 接收后 `receiveModules` 清忙并核对写入结果。不要用“队列已接收”替代“设备写入成功”。模块掩码变化会让 `lastPage` 失效，首页和灯效页重排后需要新快照。
5. 离线断点用 [Protocol3.cs](tests/Protocol3.cs) 的 `WriteModules` → [TestBridge3.c](tests/TestBridge3.c) → 固件 `Commands_Run`。`VerifyScreen` 比较模拟板端 RGB565 与 Studio 输出的 240×320 PNG 每个像素。它覆盖真实 C 业务逻辑，不包含 WinUSB、USB 中断、LCD 物理扫描和 WPF 窗口。

## 改功能时找哪些文件

| 需求 | 文件和边界 |
|---|---|
| 改按钮、弹窗和文案 | [index.html](frontend/src/index.html)、[studio.css](frontend/src/studio.css)；改键、模块、投屏各自独立模板。`build.cjs` 在三个 HTML 注释槽拼入模板，加载 `VERSION` 和共享布局，esbuild 打包 TS。用 Vue 解析器格式化，否则长插值可能被拆坏。不要手改 `build/desktop/ui`。 |
| 改键、按下保持、预设 | `keycodes.ts` 是可选输出；`keymap.ts` 处理编辑与读回；`profiles.ts` 用 WebView localStorage 的 `numpad.r3.keymaps.v1` 及 `.backup`。本机模板可多份，板上只有一份生效键位；“保存配置”和“写入键盘”是两件事。不要将键码当物理键索引。 |
| 三维键盘与背光 | `model.js` 处理网格、材质、拾取、旋转、爆炸和屏幕贴图；`effects.js` 计算本地灯效预览。WebGL 灯效是近似动画，LCD 才是共享渲染逻辑。详见[建模手册](../hardware/README.md)。 |
| 屏幕回读 | `Device/Display.cs` 分包，`Status.cs` 判定变化，`Services/Screen.cs` 调 [Screen.c](native/Screen.c) → `panel/preview.c`。每次恢复完整状态，不是视频。静态画面不重复发 PNG，窗口重建补首帧。`R3Legacy.dll` 是旧页面兼容的冻结二进制，不参与新页面开发。 |
| 电脑投屏 | [cast.ts](frontend/src/cast.ts) 与 `cast.html` / `cast.css` 管控件，[Casting.cs](native/Shell/Casting.cs) 持有会话，[CastOptions.cs](native/Services/CastOptions.cs) 校验选项与窗口令牌。发送端复用 [display/](display/) 下除 `DisplayLab.cs` 外的代码。详见[投屏手册](../docs/display-lab.md)。 |
| 电脑状态 | [Meter.cs](native/Services/Meter.cs) 用系统 CPU 时间差、最忙 GPU 引擎、内存与已连接无线网卡字节增量。Wi-Fi 是实时收发速率，不是协商带宽。首帧、网卡切换、计数器不可用时检查负值分支；CPU/GPU/内存不全时不下发。`DeviceWorker` 保留 60 点，约每秒推送，`Screen.Packet` 编码 13 字节，键盘约 6 秒失联后清图。 |
| 桌宠 | [PetSync.cs](native/Device/PetSync.cs) 校时、存档校验和替换；动作与成长在 [pet.c](../firmware/App/panel/apps/pet.c)。[逐帧说明](../docs/pet.md)。 |
| 托盘与自启 | `Shell/Program.cs` 管互斥量与启动；`Window.cs` 持窗口状态；`Tray.cs` 管 HKCU 设置，`WebView.cs` 管可见性、卸载和书签。`--tray` 可不创建浏览器，仍维护已开启的同步。仅 UI 线程访问控件；后台通过 Dispatcher 投递并复查 `viewGeneration`。 |

## 跟一次“启动扩展屏”

1. `cast:start:extend:0:0:0:30:1:-` 依次指定发送、扩展屏、竖屏、原生尺寸、等比、30 FPS 上限、均衡和无窗口令牌。`WebView.cs` 只接收本地页面；`--offline`、`--preview`、`--tray-test` 不进入真实投屏分支。键盘固件的 `bcdDevice` 必须匹配 `Wire.BcdDevice`，实际打开时还会检查唯一 WinUSB 接口与 R3D1 应答。
2. `CastWorker` 在独立线程采集、量化和发送。`ExtendedDesktop` 仅在扩展模式请求提升；`Program.Main` 必须在单实例检查之前识别 `--display-owner`。此助手不运行 WPF、HID 或采集线程。`SoftwareDevice.targets` 为 Studio 和独立调试器编译相同的 `R3SoftwareDevice.dll`。
3. `PollCast` 每 100 ms 取最新帧，状态变化才发 `{cast:…}`。USB 模式仅在设备确认后更新，`cast-frame:` 是独立的图片消息，前端解码后发 `cast:next`，不影响 USB 应答。`studio.ts` 先分流投屏事件，再处理 HID 快照；仅本地预览时不覆盖模型。托盘保留会话但不继续做 PNG 编码。恢复 WebView 重发状态及画面，不重启会话。结束时先请求停止，等线程释放设备后才允许再启动。
4. `ProtocolTest` 测白名单、令牌失效与真实的时钟预览线程；`test-twin.cjs` 调用 `check-cast.cjs` 测交互、画质热切、托盘书签与贴图。两者均不需要真机。真机检查请使用[投屏手册](../docs/display-lab.md)中的独立测试步骤，避免同时占用 WinUSB。

## 两个练习

**只改界面**：在 `modules.html` 改说明行，不动 `applyModules` 及位号；执行 `-Target UI`，在离线浏览器测试中检查 940 与 1440 两种宽度。若改了可访问名称，同时更新测试定位器。模板是运行时编译的，`tsc` 通过不代表模板能运行。

**增加一个同步量**：先写单位、取样间隔、缺失值与旧固件降级，再改 `Meter.Sample`。不要直接把第 14 字节塞进 `0x47`，后面是识别标签。设计新能力或新命令，更新协议生成物、固件校验、回显、显示、快照及模拟测试。碰到 UI 卡顿，先检查是不是每帧都序列化了整张 PNG，或者在主线程调了 `port.Read`。

**维护约束**：`R3` 和 `Studio` 各为一个按职责拆文件的 partial class，并非完全无状态；一次只打开一台 R3。前端 TS 与原生 Three.js 脚本并存，类型检查不覆盖所有 Vue 表达式和 JS。升级 `vendor` 或 `public` 中的固定依赖要记录来源、许可和摘要，更新 `vendor-lock.json`，不要为了过检查删掉锁。

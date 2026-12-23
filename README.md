# NUMPAD R3 · 可扩展数字小键盘

电子系统设计 · STM32F411CEU · 17 键 USB HID · Windows x64

独立数字键盘，带逐键 RGB 和触摸副屏。键位映射保存在键盘里。NUMPAD Studio 可配置灯效和按键、同步电脑状态，并用可旋转的 3D 模型显示按键与屏幕。副屏内置计算器、硬件监控、像素桌宠和院徽展示。

本分支已将[扩展桌面与窗口投屏](docs/display-lab.md)集成到 **NUMPAD Studio → 屏幕与同步 → 电脑投屏**，无需另开 Display。可临时增加一块 240 × 320 原生扩展屏，也可仅投送指定窗口或内置时钟。扩展屏和窗口投屏支持游戏、均衡、原色三档画质，动态压缩后静止约 400 ms 开始恢复原色。扩展屏需要管理员确认和虚拟显示驱动；三种发送模式共用可选 WinUSB 固件，默认固件不启用投屏接口。

## 下载与安装

[GitHub Releases](https://github.com/hhhhaoganga/Numpad-R3/releases/latest) · [烧录与回退](docs/flash.md) · [外壳与 PCB](hardware/README.md) · [MIT 许可证](LICENSE)

| 文件 | 用途 |
|---|---|
| `Studio-…-win-x64.msi` | Windows 安装版。安装后从开始菜单打开 **NUMPAD Studio**。 |
| `Studio-…-win-x64.zip` | 免安装版。完整解压后运行 `NUMPAD Studio.exe`，不要只复制 EXE。 |
| `Firmware-…zip` | 仅用于 R3。同包提供 HEX、BIN、离线校验与 USB 更新工具。**不要把 BIN 整片写入**，会覆盖配置区。 |
| `SHA256SUMS.txt` | 发布文件的 SHA-256 校验值。可用 `Get-FileHash 文件名` 核对。 |

安装版与免安装版二选一。需要 .NET Framework 4.8 和 WebView2 Runtime。先从托盘退出旧版，再打开新版。安装上位机不会自动刷机。[上位机使用说明](desktop/使用说明.txt)

![Studio 软件设置，离线测试中的模块草稿，尚未写入](docs/studio-modules.png)

## 第一次接手

开发环境为 Windows x64。按下表准备工具，打开 **PowerShell 7**。源码 ZIP 可解压构建；生成发行版需要完整 Git 历史和回退标签 `v3.3.1-baseline`。实测范围见[发布清单](docs/engineering.md)。

```powershell
git clone https://github.com/hhhhaoganga/Numpad-R3.git
cd Numpad-R3
./tools/setup.ps1 -Development   # 首次恢复 npm 锁文件、格式和图像工具；需要网络或已有缓存
./tools/build.ps1                # 编译完整 Release，校验协议、依赖和固件分区
./tools/test.ps1 -Development    # 可单独运行，含增量构建、前后端和素材一致性检查
& './build/desktop/NUMPAD Studio.exe' --offline
```

改动前先跑通。`test.ps1` 的最后一行应是 `PASS: offline R3 tests` 和完整 HEX 摘要。没有键盘、示波器、下载器或 FreeCAD 也能跑上述流程。`./tools/ci.ps1` 合并了第一、三步，适合全新 Windows 构建节点。

| 环境 | 验证过的配置 / 作用 |
|---|---|
| Windows x64 / PowerShell 7 / Git | 在仓库根运行。不要把源码放进云同步产物目录或解压到特别深的路径。 |
| Python 3.14 x64，命令 `python` | 生成协议、检查分区及素材。开发依赖在 `.local/venv`，无需全局 pip；手动运行 Python 脚本带 `-X utf8`。 |
| 主机 C 工具 | WinLibs MinGW-w64 UCRT x64 GCC 16.2、CMake（≥3.22）、Ninja 加入 PATH；不是 ARM 编译器，也不是 MSVC 的 `cl`。 |
| ARM 工具 | `arm-none-eabi-gcc` 14.3.1（STM32Cube `14.3.1+st.2`），配套 CMake 4.4.0、Ninja 1.13.2。脚本优先查 `%LOCALAPPDATA%/stm32cube/bundles`，否则查 PATH。无需重新生成 `.ioc`。 |
| Node.js 24.19.0 / npm / 桌面 Chrome | 恢复锁定的 TypeScript、esbuild、Prettier 与 Playwright。测试用系统 Chrome 的无头模式，不下载浏览器；运行发布版不需要它们。 |
| Studio | .NET Framework 4.8、WebView2 Runtime；Visual Studio 打开方案需 .NET 桌面开发和 4.8 targeting pack。命令行优先用 PATH 中的 MSBuild，若没有，使用 Windows 自带 Framework64 编译器。依赖 DLL 在 `desktop/vendor/`。 |
| 可选 | [USB 更新](docs/flash.md)才需 CubeProgrammer CLI、WinUSB 与 hidapi；[重建几何](hardware/README.md)才需 FreeCAD。 |

### 按任务找入口

| 我要做什么 | 先看这里 | 快速命令 |
|---|---|---|
| 改窗口、配置、改键面板、同步、托盘 | [Studio 开发](desktop/README.md) · [VS 方案](Numpad.sln) | `./tools/build.ps1 -Target Studio` |
| 改三维材质、外壳、PCB、轴位 | [建模与材料](hardware/README.md) · [装配图](hardware/enclosure/R3-装配预览.png) | `./tools/build.ps1 -Target UI` |
| 改中断、消抖、灯效和四个小程序 | [固件开发](firmware/README.md) · [模块与中断规范](docs/firmware-design.md) | `./tools/build.ps1 -Target Firmware` |
| 改桌宠动画、取景、喂养和成长 | [动作原理](docs/pet.md) · [原图](firmware/tools/pets-source.jpg) · [两档图集](docs/characters.png) | `./.local/venv/Scripts/python.exe -X utf8 firmware/tools/pet_frames.py` |
| 改键序、报文和能力位 | [接口手册](shared/README.md) · [唯一定义](shared/protocol/r3.json) | `python -X utf8 tools/generate.py --check` |
| 看日志、排查掉线、退回稳定版 | [诊断与发布](docs/engineering.md) · [烧录与回退](docs/flash.md) | `./tools/flash.ps1` **仅离线模拟** |
| 发给下一位同学 | [Git 与发布](docs/engineering.md) · [素材范围](firmware/ART-CREDITS.md) | `./tools/release.ps1` |

源码在 `firmware/`、`desktop/`、`shared/`、`tools/`、`hardware/`。常规构建写 `build/desktop`、`build/host`、`build/tests` 和 `firmware/build/Release`；候选包写 `dist/<版本>/<提交前12位>/`。`.local/` 含本机工具和可能存在的实机备份，**不要当作普通缓存清空**。`shared/generated/`、图像头、前端模型和锁定依赖是有来源的构建输入，随 Git 交接。旧版路径和旧脚本只查历史，不再作为入口。

## 许可

原创部分采用 [MIT](LICENSE)。第三方组件保留原许可，尤其是 STM32 USB Device Library；详见[第三方组件与素材说明](THIRD-PARTY.md)。提交问题时请隐去序列号、个人路径和 USB 备份。

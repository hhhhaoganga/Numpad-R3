# 工程规范、排障和发版

[手册首页](../README.md) · [Studio](../desktop/README.md) · [固件](../firmware/README.md) · [接口](../shared/README.md) · [建模](../hardware/README.md) · [升级](flash.md)

## Git 工作流

- `v3.3.1-baseline` 对应 `9bcabde`。公开历史从 3.3.1 的回退固件与摘要开始，不含旧版设备专用脚本。由默认分支运行 `git switch -c codex/简短任务名` 开始工作，不要用 `reset --hard` 覆盖同学的工作。回退普通改动用 `git revert <提交>`；取历史产物用独立 worktree。
- 一次提交解决一件事。协议与必需生成物同提交；接口先写失败用例；硬件差异写清版本。提交前 `git diff --check`、`./tools/format.ps1 -Check`、`./tools/test.ps1 -Development`。需要自动修排版时去掉 `-Check`。不要改厂商驱动的无关格式、手改生成物或提交 `build`、日志、存档、用户路径和本机备份。
- 评审说明应含动机、接口兼容、状态归属、失败行为、测试结果、是否实测以及回退方式。动中断需检查优先级、最坏运行时间、临界区、DMA 缓冲归属和时间回绕；动 Flash 需检查断写与分区；改 UI 附窄/宽视图；改结构附干涉检查。未实测就标未实测。
- 命名：C 对外用模块前缀和动词（`Map_SaveModules`），局部函数用 snake_case，中断适配以 `Isr` 标出；C# 按 `Shell/Device/Services` 划分，公开成员用 PascalCase；TS 新模块优先声明消息类型和组件方法。注释写单位、所有权、为什么不能改变顺序，不逐行复述语法。格式参考 `.editorconfig`、`.clang-format`、`pyproject.toml`、`desktop/frontend/.prettierrc`。

## 自动化检查覆盖什么

| 检查 | 运行方式与范围 |
|---|---|
| 生成与边界 | `tools/generate.py --check` 检查四端；`tools/audit.py` 检查固定依赖、必要素材、分层和 IRQ。它不是全程序静态分析。 |
| GCC 主机测试 | `./tools/build.ps1 -Target Tests`，`ctest --test-dir build/host --output-on-failure`。12 项：计算、键盘、配置、面板、差分、抖动、旧协议、桌宠、性能、IRQ、模块和涟漪轨迹。按名字选单项，如 `ctest --test-dir build/host -R '^modules$' -V`。 |
| 跨端 | `./build/tests/ProtocolTest.exe`，C# → 内存流 → C 指令处理 → DLL 绘制。包含丢旧序号、状态回读、保存、失效、切页和逐像素对照。 |
| Python / 浏览器 | `tools/test.ps1` 设置 `PYTHONPATH=tools` 后跑 unittest、真实网表、假 Flash、Playwright。浏览器测试是模拟 WebView 和键盘，不是设备验收。 |
| 固件和素材 | 完整 / 单灯无应用 ARM 构建；核对镜像、符号和摘要。`-Development` 再跑格式、桌宠与院徽重新转换、坐标与数字孪生检查。原始几何 FreeCAD 重建独立运行。 |

### 常见问题定位

- 找不到工具：`Get-Command python,gcc,cmake,ninja,git`，`gcc -dumpmachine` 必须是 x64 Windows 主机；ARM 和 Node 探测见 `tools/common.ps1`。`setup` 不会安装系统工具链。升级版本后换干净克隆排除旧 CMake 缓存。前端缺依赖重跑 `setup`，不要用 `npm update` 替代锁定恢复。测试缺 Chrome 时先安装桌面 Chrome。
- 窗口白屏、旧界面或 DLL 加载失败：完整解压，检查 `.exe.config`、`WebView2Loader.dll`、`R3Screen.dll`、`ui/index.html` 和 WebView2 Runtime。退出托盘后重编；`--offline` 打开 F12 查看模板和脚本错误。不要双击 HTML 代替 WebView 宿主。
- 运行日志：`Get-Content "$env:LOCALAPPDATA/NumpadStudio3/logs/studio.log" -Tail 40`。按 UTC 记录启动版本、连接、异常类型和写入返回码，连续相同事件合并，约 512 KiB 轮转为 `.1`。常规日志不写按键、报文、序列号或性能值。调试截图、`preview.log`、USB 备份另行保护。故障报告请附提交号、操作顺序、固件能力、最后成功步骤及脱敏日志。
- 找不到板：先排除 `--offline`、旧进程、充电线、多台设备、已停 DFU。退出 Studio 后由实机负责人运行 `./.local/venv/Scripts/python.exe -X utf8 tools/numpad.py --json list`（需 `-FlashTools`），再读 `tools/studio.py status`。普通 HID 和 DFU 驱动不同。不要为了修界面反复烧录。
- 改键或模块写入：2 松开按键；3 核对可用位和键码范围；4 先读回并检查供电，不要自动重试；5 重新载入，基于现值编辑。没有模块区先查设备能力是否 34h。按键在计算器本地消费不是 USB 漏报。
- 模型与板不同步：先查 `Status` 的 `View`、`lastPage`、掩码、分包代号、`LastImage`，再看 `viewGeneration` 与 `panelChanged`。只在背面缺零件检查 `parts.bin/json` 是否配套；关窗后暂停出图是托盘设计。电脑曲线断开先看配对、模块开关和 `Meter.Sample()` 的前三项。桌宠见[存档排障](pet.md)。

## 生成发布包

1. 功能版本变动先改 `VERSION` 和 `desktop/frontend/package.json`、锁文件根版本、`desktop/使用说明.txt`，运行 `python -X utf8 tools/generate.py`。提交全部变更，`git status --short` 应为空。发布前检查第三方声明，排除设备备份和个人配置。
2. `./tools/release.ps1` 从本地 Git **全新克隆当前提交**，在临时目录安装锁定依赖并做全套开发回归。拒绝脏树、错误基线、复用已有发布目录和测试中源码变化。用真实稳定版与候选映像在模拟 Flash 走升级和回退，比较 512 KiB。通过后才公布 `dist/<版本>/<提交前12位>/`。重复检查用 `./tools/release.ps1 -Verify 'dist/3.4.0/<实际目录>'`。
3. `Studio-…-win-x64.zip` 含 EXE、DLL、使用说明、许可和 UI；`Firmware-…zip` 与 `Firmware-3.3.1-baseline.zip` 为候选和回退映像；`Source-…zip` 是完整 HEAD 源码与建模素材，不带历史。`manifest.json` 记录提交、基线、包和包内各文件的大小与 SHA256。它能发现损坏，不是数字签名。可比较同工具链 ARM HEX 摘要；不承诺含时间戳的桌面程序和 ZIP 字节完全一致。
4. 生成 Windows 安装包时，**用下方带 `-WixBin` 的命令替代第 2 步**。下载 [WiX 3.14.1 官方便携工具](https://github.com/wixtoolset/wix3/releases/tag/wix3141rtm) 的 `wix314-binaries.zip`，本次使用的文件 SHA256 为 `6ac824e1642d6f7277d0ed7ea09411a508f6116ba6fae0aa5f2c7daa2ff43d31`。解压到 `.local/wix/`，确保 `candle.exe`、`light.exe`、`dark.exe` 和 `WixUIExtension.dll` 在该目录中。

```powershell
./tools/release.ps1 -WixBin .local/wix
$dir = "dist/$((Get-Content VERSION).Trim())/$(git rev-parse --short=12 HEAD)"
./tools/release.ps1 -Verify $dir
```

`tools/installer/Studio.wxs` 定义当前用户安装位置、升级与开始菜单入口。`tools/installer.py` 从便携包生成文件列表，用 `dark` 解包逐文件核对，不会在开发机安装软件。发布时只上传本版 MSI、便携 ZIP、固件 ZIP 及 `SHA256SUMS.txt`，源码由 GitHub 按标签提供。先建草稿，再核对下载文件；构建脚本不自动上传、不访问键盘。若更换了安装位置，先在原程序关闭开机自启，然后在新程序重新设置。卸载前也应先关闭自启、退出托盘。

## 实机验收记录（3.4.0）

2026-12-20，R3 样机通过 USB DFU 更新。目标 HEX SHA256：`069f8e65bea4ccf1e27950a39a993b35484745844e69c3508849bd64fc2fa588`。已完成 512 KiB 回读比对，配置和校准分区保持不变，重启后 HID 重新连接；已核对模块位、SPI、RGB DMA 和上位机状态收发。以下整机项目需单独验收，不以离线测试代替。

- [ ] 先核对稳定备份，按[烧录手册](flash.md)更新；重启后键位、三点校准、触摸与 17 灯正常。实测满亮带屏电流和电压。
- [ ] 17 键逐个点按、保持、同按再分批释放；测试重复映射和媒体键；三档切换、主机睡眠唤醒、断线重连不粘键。
- [ ] 切计算器、本地输入后返回，USB 无泄漏；关闭当前程序退首页；关全部程序，单灯轮播，断电后读回，再恢复全量。
- [ ] 桌宠切外观、喂养、重连恢复，电脑状态四项和时间，触摸与数字孪生同步；比较实际屏幕与软件画面。
- [ ] 退出、托盘、经授权的自启开关、静默启动和回到窗口；确认未留重复进程。需要时按记录的当前版本和基线验证回退。

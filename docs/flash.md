# R3 通过 Type-C 更新与回退

**禁止把 Numpad_R3.bin 从 0x08000000 整体写入，也不要执行整片擦除。** BIN 包含穿过配置分区的填充字节。升级用本项目同一提交的 `tools/flash.ps1` 和目标版本配对的 `.hex`、`.bin`。这是现有可运行 3.3.1 / 3.4 同布局设备的升级方案，不是空片量产或通用救砖工具。3.4.0 已在 R3 样机通过 USB 更新与回读。首次操作自己的设备前请备好 SWD 恢复条件。

## 1. 先离线检查

下载 `Firmware-…zip` 和 `SHA256SUMS.txt`。用 `Get-FileHash` 核对整个 ZIP 后，完整解压到简短的纯英文路径，例如 `D:\R3`，以免烧录工具无法识别路径。保留同名 HEX 和 BIN。打开 PowerShell 7，进入解压目录。只需 Python 3.11 或更新版即可离线检查，不用编译或连接设备。

```powershell
$hex = './Numpad_R3.hex'
./tools/flash.ps1 -Hex $hex
Get-FileHash -Algorithm SHA256 $hex
```

核对 `IMAGE-SHA256.txt` 中的 HEX 摘要。使用源码而非成品包时，在源码根运行 `./tools/build.ps1 -Target Firmware`，将 `$hex` 改为 `firmware/build/Release/Numpad_R3.hex`，并以自己审核的构建摘要为准。脚本检查 HEX 校验和、地址、与 BIN 一致性、102 个向量、初始栈和 HID 描述符，并用假 Flash 模拟两段写入。**Offline PASS 不代表设备已连接、已刷或已验收。**

## 2. 经设备负责人确认后，准备真机

1. Windows 需 STM32CubeProgrammer CLI（适配 2.23.0，放 PATH 或 STM32Cube 对应 bundle），DFU 接口用 WinUSB，正常运行的 HID 仍用系统驱动。不要将整块复合设备改绑为 WinUSB。
2. 在固件包根目录执行 `python -m venv .local/venv`，再执行 `./.local/venv/Scripts/python.exe -m pip install hidapi==0.16.0`。源码开发环境也可用 `./tools/setup.ps1 -FlashTools`。保存改键草稿、等待桌宠存档，从托盘彻底退出所有 Studio 和同步脚本。屏幕已接好、三点校准已保存。仅接一台 R3，数据线和供电可靠，无其他 DFU 设备，不按键、不碰触摸屏。
3. 以下是**实际读取**设备的命令；不要把含序列号的输出贴到公开仓库。

```powershell
$py = './.local/venv/Scripts/python.exe'
& $py -X utf8 tools/numpad.py --json list
& $py -X utf8 tools/studio.py status
```

核对设备、当前版本、96 MHz、SPI、RGB DMA、触控和错误计数。默认只信任冻结的 3.3.1 代码。若从另一份已知构建升级，准备**当前板上对应的** HEX/BIN，离线及写入命令都加 `-FromHex $current`。不要把目标文件误作当前文件。

## 3. 实际写入（默认不会执行）

```powershell
# 下面是模板。确认实机、备份与审核摘要后，才手动去掉最后命令的注释。
$sn = Read-Host '板上序列号，12 位十六进制'
$approved = Read-Host '已审核的目标 HEX SHA256'
# ./tools/flash.ps1 -Hex $hex -Serial $sn -Sha256 $approved -Write
```

需要同时满足 `-Write`、序列号、HEX 摘要和设备检查。脚本保存目标、当前键位及已有桌宠档；确认松键松屏、关灯、请求 ROM DFU，核对同一个序列号、WinUSB、STM32F411 和 ID 0x431。先读 512 KiB，核对旧代码，按下表更新。完整比对回读后才尝试启动，复查 HID、按键版本和键值、屏幕、时钟与灯光。常亮和已结束的涟漪可能不再刷新，检查已有帧及活动时钟。成功需看到 `PASS: USB update verified` 和 `.local/backups/<时间>/verified.json` 中 `boot: OK`。

| 扇区 | 地址（含两端） | 用途 |
|---|---|---|
| 0 | `08000000–08003FFF` | 最后更新；仅传 408 字节向量，其余应为 FF |
| 1、2 | `08004000–0800BFFF` | 保留；两个 16 KiB 配置日志区，键位与模块共享 |
| 3–6 | `0800C000–0805FFFF` | 先更新；336 KiB 程序 / 素材，末尾补 FF 清除旧版残留 |
| 7 | `08060000–0807FFFF` | 保留；末 8 KiB 从 `0807E000` 起存三点校准 |

## 4. 回退与中断处理

若 3.4 仍正常枚举且状态正常，使用 `Firmware-3.3.1-baseline.zip` 的一对文件和本次实际刷入的 3.4 文件。若只有固件 ZIP，可从公开仓库的 `v3.3.1-baseline` 标签取稳定映像。以下命令仅在完整 Git 克隆的根目录运行：

```powershell
git worktree add --detach .local/rollback v3.3.1-baseline
$stable = '.local/rollback/Numpad_R3.hex'
$current = 'firmware/build/Release/Numpad_R3.hex'   # 必须确实是板上的构建
./tools/flash.ps1 -Hex $stable -FromHex $current    # 离线预演
# 真写还需 -Serial、-Sha256（稳定版的摘要）和 -Write，仍用当前工程的工具
```

稳定版 HEX SHA256：`b35bdd504fbbd33a0969e1f374d388df61042ba8aa4303a19b923378b94a4c13`。旧版无法管理新模块；回退会保留分区字节，但在旧版另存键位可能清除禁用位。

**出现异常就停止。** `Unknown current code` 表示备份和已知程序不符，未获准写入，不要绕开校验。进 DFU 后若写入或回读失败，保持供电和连接，保留 `before-512k.bin`、摘要、CLI 日志及已有的 `after-512k.bin`；未确认程序完整时不要强行启动或循环重试。程序区更新不是双镜像事务，断电可能需要熟悉 SWD 的人员按分区恢复。已停在 DFU、固件不运行或空片不能走上述 HID 预检。下载器与屏幕若互相占位，应断电后安排恢复接线，不要硬插。备份可能含个人配置，不提交 Git。

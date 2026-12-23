# 第三方组件与素材说明

根目录 `LICENSE`（MIT）适用于 NUMPAD R3 的原创代码、文档和原创结构设计，不替代下列组件的许可，也不授予商标、院徽或第三方素材的独立使用权。源码和各安装包仅附带其中使用的组件。

## Windows 上位机

- HidSharp：James F. Bellinger，Apache-2.0，见 `HidSharp-LICENSE.txt`。
- Microsoft WebView2 SDK：见 `WebView2-LICENSE.txt`；WebView2 Runtime 由系统另行提供。
- Vue：MIT，见 `ui/vue-license.txt`。Three.js 与 OrbitControls：MIT，完整声明在 `ui/three.js` 文件开头。
- 上述文件在源码中分别位于 `desktop/vendor/` 与 `desktop/frontend/public/`。兼容旧固件画面的 `R3Legacy.dll` 为冻结的二进制文件。3.4 屏幕渲染库的入口为 `desktop/native/Screen.c`。

## 可选虚拟显示驱动

仅 NUMPAD Display 的扩展屏模式使用 [VirtualDrivers/Virtual-Display-Driver 26.12.3](https://github.com/VirtualDrivers/Virtual-Display-Driver/releases/tag/26.12.3) x64 Driver Only（[上游许可](https://github.com/VirtualDrivers/Virtual-Display-Driver/blob/26.12.3/LICENSE)）。驱动由用户启用功能时从上游下载，不在仓库或程序包内分发。`R3SoftwareDevice.dll` 是本项目编译的 Win32 设备生命周期辅助库，不是第三方显示驱动。

## STM32 固件

- STMicroelectronics 的 HAL 采用其原许可，见 `firmware/Drivers/STM32F4xx_HAL_Driver/LICENSE.txt` 与 `licenses/ST-HAL-BSD-3-Clause.txt`。
- Arm CMSIS 与 STM32F4 设备支持文件：Apache-2.0，见 `firmware/Drivers/CMSIS/LICENSE.txt` 和 `firmware/Drivers/CMSIS/Device/ST/STM32F4xx/LICENSE.txt`。
- STM32 USB Device Library（Copyright (c) 2015 STMicroelectronics）按 `firmware/Middlewares/ST/STM32_USB_Device_Library/LICENSE.txt` 中的 SLA0044 分发，**不适用 MIT**。仅限用于 ST 制造或委托制造的相应微控制器或微处理器。保留各文件中 ST、Arm 等原权利人的版权声明；Cube 生成的厂商代码和模板仍按原条款使用。

## 图像与硬件

桌宠原图由项目提供者确认使用 AI 生成，处理过程见 `firmware/ART-CREDITS.md`。品牌名称和电子学院院徽仅用于项目展示，不代表官方合作或背书。厂商元件库、模型及标识由各自权利人保留权利。

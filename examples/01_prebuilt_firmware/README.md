# 无线扩展模块预编译固件

本目录提供璞石示波器（DSTouch）无线扩展模块的完整合并 BIN，供用户通过图形烧录工具直接烧录，无需安装 ESP-IDF。需要修改源码时，可使用 [`firmware/`](../../firmware/) 中的工程。

## 固件说明

| 项目 | 说明 |
| --- | --- |
| 用途 | 璞石示波器无线扩展模块固件 |
| 固件文件 | [dstouch_esp32_flashtool_v1.0.0.bin](dstouch_esp32_flashtool_v1.0.0.bin) |
| 发布版本 | `1.0.0` |
| 适用示波器 | DS4T252、DS4T1012 |
| 适用模块 | ESP32-C5 无线扩展模块，8 MB Flash |
| 文件形式 | 包含引导程序、分区表和应用等烧录内容的完整合并 BIN |
| 文件大小 | 1,189,376 字节 |
| 烧录起始地址 | `0x00`，仅适用于本目录提供的完整合并固件 |

## 重新烧录与配置

**按完整合并 BIN 从 `0x00` 烧录时，不保留模块原有的 Wi-Fi 和设备参数配置。** 此文件包含模块配置存储区域，烧录前请记录需要恢复的 Wi-Fi 和设备设置；烧录完成后重新配网，并核对设备参数。

具体接线、工具设置、下载模式和复位步骤统一见下方的图文烧录流程。

## 文件校验

下载或复制文件后，可核对文件大小与 SHA-256。该文件的 SHA-256 为：

```text
36ae778ff9b48d823141547a4a2f32ae0f33d8278b8733125d258ff59fb90816
```

在项目根目录打开 PowerShell，执行：

```powershell
Get-FileHash -Algorithm SHA256 .\examples\01_prebuilt_firmware\dstouch_esp32_flashtool_v1.0.0.bin
```

输出的 `Hash` 应与上面的值一致，字母大小写不影响比较。文件校验一致后，再按烧录流程操作；烧录完成后仍需确认模块能够配网、连接并传输波形。

## 使用入口

- [使用现成 BIN：准备软件、接线、烧录和复位运行](../../docs/02_build_and_flash.md#prebuilt-firmware)。全部操作在同一篇文档内完成，接线图和烧录步骤统一维护在该文档。
- [修改源码并自行构建](../../docs/02_build_and_flash.md#source-build)。
- [已烧录模块：配网并连接 DSWave](../../docs/01_quick_start.md)。

## 第三方许可

分发本版本的 BIN 时，请随附[固件 1.0.0 第三方许可（TXT）](../../LICENSES/firmware_1.0.0_third_party.txt)。

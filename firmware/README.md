# 璞石示波器（DSTouch）无线扩展模块固件

本目录提供璞石示波器无线扩展模块的 ESP32-C5 固件源码，用于模块通过 Wi-Fi 与 DSWave 或外部网络客户端通信。

项目目录、使用路线和支持范围见[项目首页](../README.md)。固件版本定义见 [app_version.h](main/include/app_version.h)。

## 开发环境与默认配置

| 项目 | 默认配置 |
| --- | --- |
| 芯片 | ESP32-C5 |
| ESP-IDF | v5.5.3 |
| Flash | 8 MB，DIO，80 MHz |
| PSRAM | Quad，40 MHz |
| 应用与 Bootloader 日志级别 | Warning |
| 串口监视波特率 | 115200 |

工程默认配置保存在 [sdkconfig.defaults](sdkconfig.defaults)，Flash 分区由 [partitions.csv](partitions.csv) 定义，采用双 OTA 应用分区。

首次配置工程时，ESP-IDF 使用默认配置生成本机 `sdkconfig`。通过 `idf.py menuconfig` 修改并保存后，后续构建使用 `sdkconfig` 中的配置；修改 defaults 不会强制覆盖其中已保存的选择。

默认日志保留警告和错误。排障需要 Info 日志时，在 `menuconfig` 中调整对应日志级别并重新构建；应用与 Bootloader 的日志级别分别设置。

## 构建与烧录

开发环境安装、接线、进入下载模式、烧录、复位和串口调试统一见[开发环境、接线、烧录与调试](../docs/02_build_and_flash.md#source-build)。

在已加载 ESP-IDF v5.5.3 环境的终端中，进入本目录（公开仓库中的 `firmware/`），执行：

```powershell
idf.py build
```

构建成功时终端显示 `Project build complete`。随后按上述手册完成烧录，再按[快速开始](../docs/01_quick_start.md)进行配网、连接 DSWave 和波形传输检查。

## 工程文件

| 路径 | 用途 |
| --- | --- |
| `main/` | 固件应用源码、头文件和机型参数。 |
| `.clangd` | clangd 代码补全和静态诊断配置，不参与固件构建。 |
| `CMakeLists.txt` | ESP-IDF 工程构建入口。 |
| `partitions.csv` | Flash 分区表。 |
| `README.md` | 本文，说明固件开发环境、构建入口和工程文件。 |
| `sdkconfig.defaults` | 工程默认配置。 |

本机构建生成的 `build/`、`sdkconfig`、`sdkconfig.old` 和个人 IDE 配置不随源码提交。

## 外部开发与许可证

开发上位机或实体控制器时，请使用[公开网络接口](../docs/protocols/README.md)。固件中与示波器对接的实现不作为稳定对外 API。

本目录的源码范围仅为无线扩展模块，不包含璞石示波器固件或 DSWave 源码。项目自有固件代码采用 Apache-2.0，第三方代码的许可见[项目许可说明](../LICENSES/README.md)。

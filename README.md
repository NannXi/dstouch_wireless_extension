[项目来源：dreamsourcelab/dstouch_wireless_extension](https://gitee.com/dreamsourcelab/dstouch_wireless_extension)

# 璞石示波器（DSTouch）无线扩展

璞石示波器无线扩展模块通过 Wi-Fi 将示波器连接到 DSWave，用于上传、显示和分析采集波形；也可通过公开网络接口开发远程控制程序或实体按键控制器。

本项目提供无线扩展模块的 **ESP32-C5 固件源码、硬件设计资料、使用文档和开发示例**，不包含璞石示波器本体固件或 DSWave 源码。

下载并解压完整项目后，可双击根目录的 [index.html](index.html) 打开离线项目指南，查找和阅读文档。请保留完整目录，确保网页、图片和配套资源可用。

## 项目目录

根目录中的各部分用途如下。普通使用从 `docs/` 开始，需要开发或制作硬件时，再进入对应目录。

| 目录或文件 | 内容与用途 |
| --- | --- |
| [docs/](docs/README.md) | 使用手册和外部网络协议，包括模块安装、配网、连接 DSWave、构建烧录及客户端接入说明。 |
| [examples/](examples/README.md) | 预编译模块固件，以及实体按键控制器和 Python 网络客户端示例，子目录见下方。 |
| [firmware/](firmware/README.md) | ESP32-C5 无线扩展模块的完整 ESP-IDF 工程；修改模块功能或自行编译固件时使用。 |
| [hardware/](hardware/README.md) | KiCad 工程、原理图、PCB、Gerber、基础 BOM 和工程本地库；查看设计或准备制作模块时使用。 |
| `web/` | 离线网页阅读器 `reader.html`、配套资源 `html_assets/` 和文档更新脚本 `update_html_reader.py`；日常阅读从根目录 `index.html` 进入。 |
| [index.html](index.html) | 离线项目指南入口，提供项目地图、文档搜索和阅读导航。 |
| [LICENSE](LICENSE) | Apache-2.0 许可证全文，适用于本项目编写的固件和示例代码。 |
| [LICENSES/](LICENSES/README.md) | 许可资料目录，按固件、硬件和文档说明各自的适用许可，收录三份许可证全文和固件第三方许可声明。 |
| `.gitignore` | Git 文件忽略规则，用于排除构建产物、本地配置和缓存等文件。 |
| `README.md` | 本文，提供项目总览、目录说明和使用入口。 |

`examples/` 按内容分为三个子目录：

| 子目录 | 内容 |
| --- | --- |
| [01_prebuilt_firmware/](examples/01_prebuilt_firmware/README.md) | 无线扩展模块的完整合并 BIN、文件校验和烧录入口，无需自行编译。 |
| [02_physical_controller/](examples/02_physical_controller/README.md) | ESP32-S3 六键无线控制器工程，通过 Wi-Fi 控制璞石示波器。 |
| [03_network_client/](examples/03_network_client/README.md) | Python 命令行客户端，演示设备连接、SCPI 远程控制、参数读取和命令文件执行。 |

ESP32-S3 按键控制器与 ESP32-C5 无线扩展模块是两个独立工程，源码和固件不能混用。

## 从哪里开始

根据使用目标选择一条路线：

| 你的目标 | 阅读入口 |
| --- | --- |
| 连接 DSWave，查看采集波形 | 已有可用模块时，按[快速开始](docs/01_quick_start.md)完成安装、配网、连接和波形上传。 |
| 开发网络上位机 | 从[命令行远程控制示例](examples/03_network_client/README.md)走通一次控制流程，再按[开发接入导航](docs/protocols/README.md)查阅公开接口。 |
| 开发实体控制器 | 从 [ESP32-S3 无线按键演示](examples/02_physical_controller/README.md)开始，完成控制器接线、配置和运行检查。 |

需要先准备模块固件或查看硬件设计时，使用以下入口：

- **直接烧录现成固件：** 查看[预编译固件说明](examples/01_prebuilt_firmware/README.md)和[图文烧录流程](docs/02_build_and_flash.md#prebuilt-firmware)，无需安装 ESP-IDF。
- **修改源码并自行编译：** 查看[开发环境与源码构建](docs/02_build_and_flash.md#source-build)，环境要求、接线、烧录和调试步骤统一在该文档中说明。
- **查看或制作硬件：** 查看[硬件工程指南](hardware/README.md)，了解工程文件、BOM、装配约定和 Gerber 用法。

## 版本与支持范围

| 项目 | 当前范围 |
| --- | --- |
| 模块固件 | `1.0.0`，预编译固件和二次开发示例以此版本为基线。 |
| DSWave 操作说明 | 以 `1.3.0` 为文档基线，使用准备见快速开始。 |
| 模块支持型号 | DS4T252、DS4T1012。 |
| 两个开发示例 | 面向 DS4T252，参数档位和输入校验按该型号设置。 |
| 二次开发范围 | 通过公开网络接口实现 SCPI 远程控制和参数读取；不包含原始波形接收保存、解析和显示，查看波形请使用 DSWave。 |

二次开发以[公开网络协议](docs/protocols/README.md)为接入依据。固件内部实现不作为稳定外部 API，也不提供跨硬件或产品代际兼容承诺。

## 官网与交流

- [梦源科技官网](https://dreamsourcelab.cn/)
- [加入「梦源科技-璞石示波器-交流群」](https://qm.qq.com/q/bk3rcO5tzq)（QQ 群号 `272632389`）

也可用手机 QQ 扫描下方二维码入群。

<img src="docs/images/qq_group.png" alt="梦源科技璞石示波器 QQ 交流群二维码" width="224">

## 许可证

| 项目内容 | 许可证 |
| --- | --- |
| ESP32-C5 无线扩展固件中的项目自有代码、ESP32-S3 按键控制器和 Python 网络客户端示例代码 | [Apache-2.0](LICENSES/Apache-2.0.txt) |
| 无线扩展板的原创硬件设计，包括原理图、PCB 和相应制造资料 | [CERN-OHL-W-2.0](LICENSES/CERN-OHL-W-2.0.txt) |
| 公开网络协议说明、使用手册、各目录 README 和原创说明图 | [CC-BY-4.0](LICENSES/CC-BY-4.0.txt) |

第三方代码、器件库及其他第三方材料沿用各自的许可证。各项许可的适用范围见[项目许可说明](LICENSES/README.md)。

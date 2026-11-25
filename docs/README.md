# 文档中心

根据当前要完成的事情选择文档，无需按编号依次阅读。已烧录的模块可直接开始配网和连接 DSWave。

本项目编写的使用手册、公开网络协议说明和原创说明图采用 CC-BY-4.0，详见[项目许可说明](../LICENSES/README.md)。

二次开发支持通过 SCPI 远程控制设备和读取参数，不包含原始波形接收保存、解析和显示。需要查看波形时使用 DSWave，操作见快速开始。

## 按需查阅

```mermaid
flowchart TD
    goal{你要做什么？}
    goal -->|连接 DSWave| quick[快速开始]
    goal -->|烧录现成 BIN 或自行编译| flash[开发环境、接线、烧录与调试]
    goal -->|自行开发客户端| access[开发接入导航]
```

| 目标 | 对应文档 |
| --- | --- |
| 使用 DSWave | [快速开始](01_quick_start.md) |
| 烧录现成 BIN，无需安装 ESP-IDF | [预编译固件说明](../examples/01_prebuilt_firmware/README.md)；[完整烧录流程](02_build_and_flash.md#prebuilt-firmware) |
| 修改源码，自行构建和烧录 | [开发环境与源码构建](02_build_and_flash.md#source-build)，随后在同篇文档完成接线与烧录 |
| 自行开发客户端，通过网络控制模块 | [开发接入导航](protocols/README.md) |

## 文档清单

- [01_quick_start.md](01_quick_start.md)：安装、配网、连接 DSWave，以及同步和非同步波形传输。
- [02_build_and_flash.md](02_build_and_flash.md)：现成 BIN 与源码构建两条路线，以及共用的接线、供电、下载模式、复位、串口调试和配置清除说明。
- [protocols/README.md](protocols/README.md)：客户端接入路线、协议分工和当前可用范围。
  - [连接与模式](protocols/01_connection_and_modes.md)
  - [网络报文](protocols/02_network_protocol.md)
  - [SCPI 命令](protocols/03_scpi.md)

配网、连接或传输失败时，查看快速开始中的故障处理；构建、接线和烧录问题查看[问题速查](02_build_and_flash.md#troubleshooting)。

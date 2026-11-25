# 开发环境、接线、烧录与调试

本文适用于璞石示波器（DSTouch）无线扩展模块（ESP32-C5-WROOM-1），包含使用现成 BIN 和自行编译源码两种方式。从准备软件、接线、烧录到复位运行，均在本篇完成。已烧录且正常运行的模块直接阅读[快速开始](01_quick_start.md)。

配图可点击查看原图，便于核对接口丝印和接线细节。

## 1. 选择烧录方式

选择一条准备路线，再按箭头完成接线、烧录和运行检查。

![两条烧录路线：分别准备现成 BIN 或编译源码，共用接线与供电；分别设置图形工具或终端，再进入下载模式、烧录并复位运行](images/02_build_and_flash/flashing_routes.svg)

- **直接使用现成固件：** [从 2.1 开始](#prebuilt-firmware)，跳过 2.2 和 4.2。
- **修改源码后自行编译：** [从 2.2 开始](#source-build)，跳过 2.1 和 4.1。

<a id="prepare"></a>

## 2. 准备固件和软件

<a id="prebuilt-firmware"></a>

### 2.1 使用现成 BIN：准备合并固件和图形烧录工具

#### 获取固件

固件存放在 [`examples/01_prebuilt_firmware/`](../examples/01_prebuilt_firmware/README.md)。先阅读该目录说明，核对固件版本、适用硬件及对已有配置的影响，再将对应 BIN 保存到电脑。

下载或复制文件后，按[预编译固件说明](../examples/01_prebuilt_firmware/README.md#文件校验)核对文件大小与 SHA-256，确认文件一致后再烧录。

本路线使用包含引导程序、分区表和应用等烧录内容的**完整合并固件**，实际文件名和版本以预编译固件说明为准，从 **`0x00`** 地址烧录。该地址只适用于本项目提供的完整合并固件；自行编译得到的独立应用 BIN 不适用，应使用构建生成的烧录参数。

#### 准备图形烧录工具

工具下载及完整使用说明见[乐鑫官方 Flash 下载工具用户指南](https://docs.espressif.com/projects/esp-test-tools/zh_CN/latest/esp32/production_stage/tools/flash_download_tool.html)。需要了解图形界面、按钮或其他参数的含义时，可继续查阅该指南。本手册图示使用 `flash_download_tool_3.9.11.exe`。

<a href="images/02_build_and_flash/figure-08.png"><img src="images/02_build_and_flash/figure-08.png" alt="烧录软件启动文件" width="640"></a>

双击启动程序，按下表选择芯片与下载方式，然后点击 **OK**：

| 设置项 | 选项 |
| --- | --- |
| ChipType | ESP32-C5 |
| WorkMode | Develop |
| LoadMode | UART |

<a href="images/02_build_and_flash/flash_download_tool_01.png"><img src="images/02_build_and_flash/flash_download_tool_01.png" alt="烧录工具启动设置：ESP32-C5、Develop、UART" width="209"></a>

**准备完成的判据：** 已获取适用硬件的完整合并 BIN，并打开 ESP32-C5 的烧录软件主界面。接下来直接进入[第 3 节](#hardware-connection)，跳过 2.2 节。

<a id="source-build"></a>

### 2.2 自行编译：准备开发环境并构建

<a id="development-environment"></a>

#### 安装和检查开发环境

本工程使用 **VS Code + ESP-IDF v5.5.3**，目标芯片为 **ESP32-C5**。以下官方资料用于补充本手册未展开的工具用法，也便于进一步学习：

| 想了解的内容 | 官方资料 |
| --- | --- |
| VS Code 基本界面、资源管理器、命令面板和编辑器操作 | [VS Code 用户界面说明（英文）](https://code.visualstudio.com/docs/editing/getting-started/userinterface) |
| ESP-IDF 开发环境搭建与基本开发流程 | [ESP-IDF v5.5.3 入门指南（ESP32-C5）](https://docs.espressif.com/projects/esp-idf/zh_CN/v5.5.3/esp32c5/get-started/index.html) |
| 在 VS Code 中安装和配置 ESP-IDF 扩展 | [ESP-IDF 扩展安装说明](https://docs.espressif.com/projects/vscode-esp-idf-extension/zh_CN/latest/installation.html) |
| 使用扩展的图形界面完成构建、烧录和查看日志 | [构建项目](https://docs.espressif.com/projects/vscode-esp-idf-extension/zh_CN/latest/buildproject.html) · [烧录项目](https://docs.espressif.com/projects/vscode-esp-idf-extension/zh_CN/latest/flashdevice.html) · [监视输出](https://docs.espressif.com/projects/vscode-esp-idf-extension/zh_CN/latest/monitoroutput.html) |
| ESP-IDF 扩展的其他功能和完整教程 | [ESP-IDF 扩展官方文档](https://docs.espressif.com/projects/vscode-esp-idf-extension/zh_CN/latest/index.html) |

官方教程中的示例开发板和软件版本可能与本项目不同。本模块的版本要求、接线、固件选择和烧录参数按本手册对应章节执行。

安装时选择 **ESP-IDF v5.5.3**。使用 VS Code 打开仓库中的 `firmware/` 目录，即同时包含 `CMakeLists.txt`、`main/` 和 `partitions.csv` 的目录。在命令面板（`Ctrl+Shift+P`）中运行 **ESP-IDF: Open ESP-IDF Terminal**。本篇所有 `idf.py` 命令均在这个终端、`firmware/` 目录下执行。

```powershell
idf.py --version
```

输出应显示 `ESP-IDF v5.5.3`。若提示找不到 `idf.py` 或版本不符，先检查扩展选用的 ESP-IDF 环境。

<a id="project-configuration"></a>

#### 检查项目配置

| 项目 | 当前工程配置 |
| --- | --- |
| 目标芯片 | ESP32-C5（`esp32c5`） |
| Flash 配置容量 / 模式 / 频率 | 8 MB / DIO / 80 MHz |
| PSRAM | Quad / 40 MHz |
| CPU 频率 | 240 MHz |
| 分区表 | `partitions.csv` |
| 日志波特率 | 115200 |

这些值可在 [`firmware/sdkconfig.defaults`](../firmware/sdkconfig.defaults)、构建时的本地 `firmware/sdkconfig` 和 [`firmware/partitions.csv`](../firmware/partitions.csv) 中核对。表中的 Flash 容量是工程配置值，不代表所有硬件版本的实际芯片容量。

使用当前配置前，确认模块实际 Flash 容量至少为 8 MB；4 MB 硬件不能直接使用当前分区布局。沿用旧版 `sdkconfig` 时，应先核对 Flash 容量配置和分区表是否与当前工程一致。

`sdkconfig.defaults` 提供默认配置，实际构建使用本地 `sdkconfig`；已有 `sdkconfig` 时，默认配置不会自动覆盖其中的设置。不要为了执行教程而重置已有配置或修改分区表。

首次获取源码、尚无本地 `sdkconfig` 时，先执行：

```powershell
idf.py set-target esp32c5
```

已有 `sdkconfig` 且目标为 `esp32c5` 时，直接进入编译步骤。`set-target` 会清理构建目录并重新生成配置，原配置通常保存为 `sdkconfig.old`；确需切换目标时，先另外备份自己的配置。

#### 编译固件

```powershell
idf.py build
```

正常完成后，终端显示 `Project build complete`，并给出烧录提示。默认构建目录下的主要产物为：

| 文件 | 用途 |
| --- | --- |
| `build/bootloader/bootloader.bin` | 引导程序 |
| `build/partition_table/partition-table.bin` | 分区表 |
| `build/dstouch_ext_32.bin` | 独立应用固件，不能作为合并 BIN 从 `0x00` 烧录 |

修改源码后，再次执行 `idf.py build`。编译失败时先处理终端中的首个错误，成功后再烧录。

**准备完成的判据：** 环境版本正确，构建成功并生成烧录产物。保持 ESP-IDF 终端打开，继续第 3 节；本路线直接使用 `idf.py flash`，无需手工合并 BIN。

<a id="hardware-connection"></a>

## 3. 连接硬件与供电

### 3.1 工具准备

两种烧录方式均通过 USB 转 TTL 串口工具连接模块。模块由已开机的璞石示波器供电。

| 物品 | 要求 / 用途 |
| --- | --- |
| USB 转 TTL 工具 | 提供 GND、RX / RXD、TX / TXD 接点，串口信号电平适用于 3.3 V 模块；安装对应驱动 |
| 快速烧录用弹簧探针 | 4 Pin（4 针），针间距 1.25 mm，带连接线；标记其中一端 |
| 持续调试用焊线 | 需要反复下载或查看日志时，将下载孔焊线引出；焊接时断电 |
| 璞石示波器及扩展模块 | 模块插入主机对应接口，由开机的主机提供 3.3 V 电源 |

<a href="images/02_build_and_flash/figure-03.png"><img src="images/02_build_and_flash/figure-03.png" alt="USB 转 TTL 串口工具 UTS-T04 示例" width="600"></a>

图示为 UTS-T04，可使用符合上述要求的其他 USB 转 TTL 工具。本流程使用 GND、RX、TX 三路连接，USB 转 TTL 的 VCC 不连接模块。

<a href="images/02_build_and_flash/figure-04.png"><img src="images/02_build_and_flash/figure-04.png" alt="用于快速下载程序的手持弹簧探针" width="600"></a>

照片用于说明器材，不限定采购型号。

### 3.2 识别模块与下载接口

<a href="images/02_build_and_flash/figure-01.png"><img src="images/02_build_and_flash/figure-01.png" alt="元件面：模组、Link / RST 按键及 D1 指示灯位置" width="320"></a>
<a href="images/02_build_and_flash/figure-02.png"><img src="images/02_build_and_flash/figure-02.png" alt="背面：电路板标识与 J2 下载接口丝印" width="320"></a>

| 项目 | 图示设备信息 |
| --- | --- |
| 模组标识 | ESP32-C5-WROOM-1 |
| 板上标识 | `DSTOUCH_ESP32_V221_P20260921` |
| J2 接口顺序 | 从方形 GND 焊盘起：GND → BOOT → TX0 → RX0 |
| 复位按键 | RST |

接线以手中电路板丝印为准。若板型或接口排列与图示不同，应先取得对应硬件的接线说明。

### 3.3 选择探针或焊线接法

#### 方式一：弹簧探针，适合快速烧录

以探针上选定并标记的一端为 1 号，按下表接线：

| 探针序号 | 对应模块 J2 | 连接 USB 转 TTL |
| --- | --- | --- |
| 1（标记端） | GND（方形焊盘） | GND |
| 2 | BOOT | GND |
| 3 | TX0 | RX / RXD |
| 4 | RX0 | TX / TXD |

<a href="images/02_build_and_flash/figure-05.png"><img src="images/02_build_and_flash/figure-05.png" alt="探针标记端对准模块方形 GND 焊盘" width="640"></a>

当串口工具只有一个 GND 接点时，将探针第 1、2 路短接。图示锡桥位于探针侧，仅连接这两路接地线。图片方向可以变化，对位始终以针号和模块丝印为准。

<a href="images/02_build_and_flash/figure-06.png"><img src="images/02_build_and_flash/figure-06.png" alt="USB 转 TTL 工具与弹簧探针的完整接线" width="300"></a>

烧录时需要持续按压探针，保持四个触点接触稳定，直至软件提示完成。需要持续查看运行日志时，使用下面的焊线方式。

#### 方式二：焊线，适合反复下载和串口调试

将 J2 下载孔通过导线引出，BOOT 单独引出一根导线：

| 模块 J2 焊盘 | 连接 USB 转 TTL | 用途 |
| --- | --- | --- |
| GND | GND | 公共地线 |
| TX0 | RX / RXD | 接收模块发出的串口信息 |
| RX0 | TX / TXD | 向模块发送串口数据 |
| BOOT | 单独引出导线 | 进入下载模式时临时接 GND；正常运行时解除接地 |

<a href="images/02_build_and_flash/figure-13.png"><img src="images/02_build_and_flash/figure-13.png" alt="下载孔焊接导线引出示例" width="640"></a>

### 3.4 检查串口并由主机供电

1. 核对 GND、BOOT、TX0、RX0 的接线和引脚对应关系。
2. 将 USB 转 TTL 工具插入电脑，在 Windows 设备管理器中确认设备及其实际串口；未识别时先安装对应驱动。
3. 将扩展模块插入璞石示波器对应接口，再将主机开机，为模块供电。
4. 关闭占用该串口的串口助手、监视器或其他烧录程序。

<a href="images/02_build_and_flash/figure-07.png"><img src="images/02_build_and_flash/figure-07.png" alt="扩展模块接入璞石示波器并由主机供电" width="640"></a>

**连接完成的判据：** 接线与表格一致，主机已开机，电脑能识别 USB 转 TTL 串口。此时继续第 4 节准备烧录操作，进入下载模式的具体顺序见第 4.3 节。

下文命令中的 **`<实际串口>`** 必须替换成设备管理器中的端口，例如 `COM5`；示例端口不是固定值。

<a id="flash"></a>

## 4. 烧录程序

按所选路线完成 4.1 或 4.2，然后执行共用的 4.3。烧录前核对固件与硬件是否匹配；更新已有设备时，先阅读[配置保留条件](#configuration-reset)并记录需要恢复的设置。

### 4.1 使用现成 BIN：设置图形烧录工具

在第 2.1 节打开的烧录软件主界面中设置：

| 操作项 | 设置方法 |
| --- | --- |
| 固件文件 | 点击固件行的“…”选择本项目提供的完整合并 BIN，并勾选该行 |
| 地址 | 填写 `0x00`，仅用于上述完整合并固件 |
| COM | 选择 USB 转 TTL 的实际串口 |
| BAUD | 可设置为 `1152000`；截图使用 `115200` |

<a href="images/02_build_and_flash/flash_download_tool_02.png"><img src="images/02_build_and_flash/flash_download_tool_02.png" alt="烧录参数设置：选择合并 BIN 和 0x00 地址、实际串口及 115200 波特率，START 按钮在左下角" width="393"></a>

图中标号 **1** 对应固件行及烧录地址，**2** 对应 COM，**3** 对应 BAUD，**4** 对应 START。截图中的文件路径和 `COM13` 仅为示例，应分别选择自己的完整合并 BIN 和实际串口。

**波特率说明：** 本文烧录工具截图中的 BAUD 均为 `115200`，实际烧录时可设置为 `1152000`。如果下载不稳定，可改回 `115200` 重试。此处为烧录通信波特率，第 5.2 节查看运行日志时仍使用 `115200`。

确认固件行已勾选、地址和串口正确。**暂不点击 START**，跳过 4.2，继续 4.3 进入下载模式后再开始下载。

### 4.2 自行编译：准备 ESP-IDF 终端

保持第 2.2 节的 ESP-IDF 终端位于 `firmware/`，确认构建成功、实际串口已确定且未被其他程序占用。继续 4.3，进入下载模式后执行其中的烧录命令。

该路线由 ESP-IDF 按构建生成的参数写入引导程序、分区表和应用等烧录文件，无需手工填写各 BIN 地址。

<a id="download-mode"></a>

### 4.3 进入下载模式并开始下载

#### 第一步：按接线方式进入下载模式

模块保持主机供电。选择与你的接线方式对应的操作：

| 接线方式 | 操作顺序 |
| --- | --- |
| 弹簧探针 | 标记端对准方形 GND 焊盘，持续按压四个触点 → 按一下模块 **RST** → 保持探针接触，执行下面的下载操作 |
| 焊线 | 将 BOOT 导线临时接 GND → 按一下模块 **RST** → 解除 BOOT 接地 → 执行下面的下载操作 |

<a href="images/02_build_and_flash/figure-11.png"><img src="images/02_build_and_flash/figure-11.png" alt="主机供电时的探针对位及 RST 按键位置" width="640"></a>

探针方式下，从进入下载模式到烧录完成都要持续按压；复位使用板上标注 **RST** 的按键。

#### 第二步：启动对应的烧录操作

- **使用现成 BIN：** 点击图形烧录工具的 **START**。
- **自行编译：** 在已准备好的 ESP-IDF 终端执行：

```powershell
idf.py -p <实际串口> -b 115200 flash
```

等待写入和校验完成，期间保持主机供电和接线稳定。出现错误时按[问题速查](#troubleshooting)处理，再重新进入下载模式重试。

图形工具的烧录过程可对照以下两张截图：

**SYNC / 同步：** 工具正在与模块建立下载通信，此状态不表示烧录完成。若一直停在此处，按[问题速查](#troubleshooting)检查串口、接线和下载模式。

<a href="images/02_build_and_flash/flash_download_tool_03.png"><img src="images/02_build_and_flash/flash_download_tool_03.png" alt="烧录工具显示 SYNC / 同步，正在建立下载通信" width="393"></a>

**Download / 下载中：** 工具正在下载固件。保持主机供电和接线稳定；使用探针时继续按压，等待 FINISH。

<a href="images/02_build_and_flash/flash_download_tool_04.png"><img src="images/02_build_and_flash/flash_download_tool_04.png" alt="烧录工具显示 Download / 下载中，底部显示下载进度" width="393"></a>

#### 第三步：确认下载完成

| 烧录方式 | 下载完成的判据 |
| --- | --- |
| 图形工具 | 显示 **FINISH / 完成**，没有下载失败提示 |
| ESP-IDF | 烧录命令完成写入、校验并正常结束，没有错误退出 |

<a href="images/02_build_and_flash/flash_download_tool_05.png"><img src="images/02_build_and_flash/flash_download_tool_05.png" alt="烧录工具显示 FINISH / 完成" width="393"></a>

**烧录完成表示固件已写入，仍需执行第 5 节的复位与功能检查。**

<a id="run-and-debug"></a>

## 5. 复位运行与串口调试

### 5.1 退出下载模式并复位

1. 确认烧录已经完成。
2. 探针方式下，移开探针；焊线方式下，确认 BOOT 已解除接地，GND、TX0、RX0 可继续保留用于调试。
3. 保持主机开机供电，再按一下模块 **RST**，使模块正常启动。

接下来按[快速开始](01_quick_start.md)完成配网、连接 DSWave 和波形传输检查。需要查看启动过程或排查运行问题时，继续下面的串口调试步骤。

### 5.2 持续查看串口日志

使用第 3.3 节的焊线接法，保持 BOOT 解除接地、模块由主机供电。先关闭烧录工具对串口的占用，再选择下面一种查看方式；同一端口同时只由一个程序打开。

| 方式 | 操作 |
| --- | --- |
| 串口助手 | 打开 USB 转 TTL 对应的实际 COM 口，波特率设置为 `115200`，查看接收窗口 |
| ESP-IDF monitor | 在本工程 ESP-IDF 终端执行下面的命令，按 `Ctrl+]` 退出 |

```powershell
idf.py -p <实际串口> monitor
```

打开接收窗口后，需要重新观察完整启动过程时按一下模块 RST。以下为当前源码中的日志示例，是否输出取决于固件版本及日志级别；未出现某行日志本身不能证明启动失败。

| 日志片段 | 含义 |
| --- | --- |
| `reset reason = ...` | 启动时打印的复位原因 |
| `build for dstouch.` | 运行璞石示波器固件分支 |
| `has no config, go to run config service` | 未加载到完整 Wi-Fi 配置，进入配网分支 |
| `the config is exits, go to connect wifi.` | 已有 Wi-Fi 配置，开始连接路由器；不代表已连接成功 |

**运行检查的判据：** 模块没有持续重启或启动错误，并能按快速开始完成配网、连接和波形传输。串口有输出不能代替实际功能检查。

<a id="reflash-and-troubleshooting"></a>

## 6. 重新烧录、清除配置与问题处理

<a id="configuration-reset"></a>

### 6.1 配置保留与清除

**现成合并 BIN：** 按[对应固件的配置说明](../examples/01_prebuilt_firmware/README.md#重新烧录与配置)准备需要恢复的设置；当前提供的完整合并 BIN 不保留模块原有配置，烧录后需要重新配网并核对设备参数，不能套用下面普通 `idf.py flash` 的保留条件。

**自行编译：** 在分区布局不变、烧录范围不覆盖 NVS 的前提下，普通 `idf.py flash` 保留已存储的 Wi-Fi 和设备参数，因此重新烧录后不一定重新进入首次配网。

如果从旧版 `factory` 分区布局升级，NVS 的位置和大小已经变化，上述配置保留条件不成立。先记录需要恢复的 Wi-Fi 和设备设置，再按当前工程生成的完整烧录参数更新，不能只替换应用 BIN。启动后核对设置并按需重新配网。

只有明确需要清除全部配置时，才执行以下命令；先确认目标串口、记录需要保留的信息，并确保已有可用构建产物。按第 4.3 节进入下载模式后执行擦除；擦除结束后再次进入下载模式，再执行烧录：

```powershell
idf.py -p <实际串口> erase-flash
# 擦除结束后，按第 4.3 节重新进入下载模式，再执行下一条命令。
idf.py -p <实际串口> -b 115200 flash
```

`erase-flash` 会清除整片 Flash，包括固件、Wi-Fi 和设备参数。重新烧录后，按第 5 节复位运行并重新配网。

当前源码工程的分区表采用 8 MB Flash 双 OTA 槽布局：`ota_0` 偏移 `0x020000`、`ota_1` 偏移 `0x400000`，各 3968 KB；NVS 偏移 `0x009000`，大小 24 KB，另有 `otadata` 和 `phy_init` 分区。完整布局见 [`firmware/partitions.csv`](../firmware/partitions.csv)。本篇采用有线烧录流程。

<a id="troubleshooting"></a>

### 6.2 问题速查

| 现象 | 检查与处理 |
| --- | --- |
| 预编译固件目录没有 BIN，或文件校验不一致 | 重新获取完整项目或对应 BIN，并核对[固件说明](../examples/01_prebuilt_firmware/README.md#文件校验)中的文件大小与 SHA-256；也可按第 2.2 节自行构建 |
| 找不到 `idf.py` | 使用 ESP-IDF 扩展提供的终端，检查环境安装及选用版本 |
| 编译失败或目标芯片不符 | 检查 ESP-IDF 版本、本地配置及首个错误；不要盲目重置已有 `sdkconfig` |
| 找不到串口或串口无法打开 | 检查设备管理器、USB 转 TTL 驱动和实际端口，关闭占用串口的软件 |
| 一直停在 `Connecting...` 或图形工具无法开始下载 | 核对端口、主机供电、TX/RX 交叉接线及 GND；按第 4.3 节检查 BOOT 与 RST 的操作顺序 |
| 写入中途失败 | 检查主机供电、线缆和探针触点，确认使用 115200 烧录波特率，重新进入下载模式后重试 |
| 烧录完成但无法运行 | 移开探针或解除 BOOT 接地后按 RST；核对使用的是完整合并 BIN 还是独立应用 BIN，并检查固件与硬件是否匹配 |
| 日志乱码或没有输出 | 检查焊线、串口、115200 波特率和串口占用；确认 BOOT 已解除接地、模块正常启动，并核对固件日志级别 |
| 重新烧录后仍连接原 Wi-Fi | 按第 6.1 节区分合并 BIN 与普通源码烧录的配置保留条件；需要清除时再执行擦除操作 |

本节未覆盖的环境配置、扩展运行或其他通用软件问题，可进一步查阅 [ESP-IDF 扩展故障排除](https://docs.espressif.com/projects/vscode-esp-idf-extension/zh_CN/latest/troubleshooting.html)和[常见问题](https://docs.espressif.com/projects/vscode-esp-idf-extension/zh_CN/latest/faqs.html)。

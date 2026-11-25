# 命令行远程控制示例

通过公开 Wi-Fi/UDP 接口控制 DS4T252。启动后输入一条命令，执行一个操作；把多条命令写入文本文件，即可按顺序执行自己的测量任务。

只有一个 Python 标准库程序 [control_cli.py](control_cli.py)，无需安装第三方依赖。支持发现、登录、SCPI、参数读取和核对；等待输入或执行任务时，后台持续处理心跳和下行分片 ACK。波形负载确认后丢弃，不接收保存完整波形，不显示波形或判断信号合格。

**模块版本要求：** 本示例适配模块固件 **`1.0.0`**，使用会话 token、40 字节波形头和本机退出同步请求，支持参数设置、读取和 `expect` 核对。

**适用机型：DS4T252。** 本示例的命令输入和档位校验按 DS4T252 设置。开发 DS4T1012 客户端时，应按对应型号调整参数档位与输入校验。

首次使用时，按本文的操作步骤与成功判据核对设备实际状态。

登录成功后，客户端在内存中保存模块返回的 token，自动附加到 SCPI、参数查询、心跳、ACK 和 LOGOUT，无需手动填写 token。断开后清除 token，不自动重连或恢复任务。旧版发现响应仍可显示，但不承诺兼容旧登录或旧参数布局；运行前用 `discover` 核对模块版本为 `1.0.0`。

## 常用参数直接输入

连接并 `sync` 后，直接输入 `timebase 100us` 等指令，每行修改一个参数。输入 `查看` 读取当前参数；不使用编号菜单。

输入 `help` 查看全部功能，输入 `help timebase`、`help ch1.scale`、`help depth` 查看用法和全部支持档位；`help interpolation`、`help collect_mode` 查看插值方式和采集模式的可选值。帮助无需连接设备。以下命令可逐条输入，也可直接写进 UTF-8 命令文件：

```text
sync
wait 0.5
ch1.enabled on
ch1.unit V
ch1.coupling DC
ch1.ratio 1x
ch1.scale 1V
timebase 100us
depth 20k
trigger.mode auto
trigger.edge rising
trigger.source ch1
trigger.position 10000
params
```

先确认设备已进入受控状态。`timebase 100us` 表示每格 100 微秒，`ch1.scale 1V` 表示协议电压档位 1 V/格，`depth 20k` 表示 20000 个采样点。数值和单位紧连，不写 `/div`；时间支持 ns/us/ms/s，释抑还支持 ps；量程支持 uV/mV/V，倍率支持小数和 x。单位不区分大小写，也接受 µs、μs、×。不支持的档位会被拒绝，通过对应 `help` 查看支持值。

`ch1` 可替换为 `ch2`。`help` 还会列出反相、带宽、触发迟滞、释抑等全部已支持的设置。垂直位置和触发电平使用 10～245 的 ADC 码，不能直接输入电压；垂直档位使用 V/div，不提供 A/div 输入。采样率只读。

`查看` 默认显示带单位的易读列表，`查看 --json` 输出原始 JSON；英文命令 `params`、`params --json` 保留兼容。`expect` 仍使用原始字段和协议单位，例如 `expect time_base_ps 1000000000`；输入 `help expect` 查看全部字段。原始 SCPI 仍可使用，`help scpi` 列出支持的命令。这些友好命令只是本 Python 示例的输入方式，不是新增的设备协议。

## 1. 准备

- Windows 电脑安装 Python 3.10 或更高版本。
- DS4T252 无线模块已烧录并完成[配网](../../docs/01_quick_start.md)，电脑与模块处于同一 IPv4 局域网，允许 UDP 通信。
- 退出 DSWave 或断开其设备连接；模块仅有一个有效会话。同一电脑的新登录可能替换旧会话并使旧 token 失效，因此不要同时运行多个客户端。发现响应会报告连接状态，发现设备不代表当前可以登录。
- 在设备本机确认信号接线、输入电平、探头倍率、通道及触发设置。示例不会替用户选择完整的测量配置。

已有模块无需为了运行本示例重新编译。需要更新固件时，见[构建与烧录](../../docs/02_build_and_flash.md)。

## 2. 逐条输入命令

在仓库根目录打开 PowerShell：

```powershell
python examples/03_network_client/control_cli.py
```

出现 `dstouch>` 提示符后，每输入一行按一次回车。先发现设备：

```text
discover
```

返回列表中包含模块 IP、名称和产品标识；新版响应还显示 `firmware_version`、`compatible_firmware_versions`、`connection_state` 和 `reconnect_remaining_seconds`。连接状态定义为 `idle`（空闲）、`online`（已有连接）、`reconnecting`（重连保护中）；剩余时间单位为秒。当前固件在已有客户端连接时不回应发现，因此不会通过搜索列出该在线模块。`[]` 表示本次未发现，不会自动选择设备或登录；先断开其他 DSWave 窗口或客户端的连接再搜索。多网卡或广播受限时，可指定当前子网的广播地址：`discover 广播地址`。

按发现结果连接。**以下 `192.0.2.10` 是文档示例地址，必须替换为真实模块 IP。**

```text
connect 192.0.2.10
params
sync
```

登录成功才会建立会话并开始心跳。`sync` 只是发送同步请求；确认璞石示波器（DSTouch）已受控、本机触摸禁用后，再发送设置和采集命令。例如设置 100 µs/div，然后核对并开始采集：

```text
timebase 100us
expect time_base_ps 1000000000
run
```

在璞石示波器上确认实际采集状态。结束时逐条输入：

```text
stop
wait 1
local
quit
```

`stop` 和 `local` 是独立命令；前者只请求停止采集，后者请求恢复本机操作。固定等待时间不保证波形已经传完，也不代替设备状态确认。会话存续期间会继续 ACK 并丢弃波形。

已知 IP 时，也可在启动参数中连接：

```powershell
python examples/03_network_client/control_cli.py --host 192.0.2.10
```

仍需把地址替换为实际 IP；程序不会自动发送同步或采集命令。

## 3. 用命令文件连续执行任务

每行一条，空行和 `#` 后的内容视为注释。文件使用 UTF-8，支持 BOM。它是本工具读取的命令列表，不是 PowerShell、Python 或系统 shell 脚本；不会执行任意系统命令。

仓库提供 [capture_task.txt](capture_task.txt)：进入同步 → 设置 CH1、时基和深度 → 读回核对 → RUN → 等待 → STOP → 恢复本机操作。文件不指定真实设备地址，也不强制固定某种输入信号。

其他命令文件可按用途选用：

| 文件 | 用途 | 是否发起采集 | 文件末尾恢复本机操作 |
| --- | --- | --- | --- |
| [capture_task.txt](capture_task.txt) | 设置 CH1、100 µs/div、20 kSa，核对后执行一次采集流程 | 是 | 发送 `local` |
| [set_parameters.txt](set_parameters.txt) | 批量设置并核对 CH1、100 µs/div、2 MSa 及触发位置 | 否 | 发送 `local` |
| [check_task.txt](check_task.txt) | 用原始 SCPI 设置并核对 CH1 耦合、单位与垂直档位 | 否 | 发送 `local` |
| [demo.txt](demo.txt) | 设置时基、双通道垂直档位和探头比率 | 否 | 保持同步 |
| [run_task.txt](run_task.txt) | 使用当前参数 RUN、等待 5 秒、STOP，再等待 30 秒 | 是 | 保持同步 |
| [verify_units.txt](verify_units.txt) | 查看单位帮助，设置并核对时基、CH1 和 2 MSa 深度；需事先进入同步模式 | 否 | 保持同步 |

上表描述命令文件自身的操作。用 `source` 执行后仍保持会话；用 `--file` 执行完毕会退出程序并尝试 LOGOUT。固定等待时间不能证明传输已经结束，是否恢复本机操作仍需在仪器上确认。

**运行前先查看和修改命令文件，确认其中的时间、深度以及设备当前量程、倍率和触发设置适合实际信号。** 建议先用交互方式走通同样的命令和实机观察，再用于重复任务。

直接执行文件，结束后退出程序并释放会话：

```powershell
python examples/03_network_client/control_cli.py --host 192.0.2.10 --file examples/03_network_client/capture_task.txt
```

已在交互终端中连接时，可直接执行文件，成功结束后仍保持连接：

```text
source examples/03_network_client/capture_task.txt
```

路径包含空格时加双引号，例如 `source "D:\measurements\capture task.txt"`；相对路径以启动程序时的当前目录为准。文件中不支持嵌套 `source`。

### 顺序与失败处理

- 执行前检查整个文件的命令、参数格式及公开范围；如果存在这类错误，不执行文件中的任何命令。直接 `--file` 启动时，这项检查在登录前完成。
- 命令逐条执行；SCPI 发送完成即进入下一条，不等于设备执行完成。需要核对结果时在设置后加 `expect`，需要延时则加 `wait`。
- `params`、`expect` 最多查询 3 次，约 3 秒超时。`expect` 不一致或超时、登录失败、断线等错误会停止文件中的后续命令，并尝试释放连接；不会继续 RUN。
- 配置不是原子事务，中途失败不回滚已发送的设置。修正后重新连接、核对实际状态再执行。
- `quit` 停止当前文件的后续命令并退出。`--file` 执行完毕、EOF 或 Ctrl+C 也会退出并尝试发送 LOGOUT。
- 批量执行（`--file` 或标准输入）正常结束返回 `0`，检测到的文件、连接或执行错误返回 `1`；执行期间 Ctrl+C 返回 `130`，启动参数用法错误返回 `2`。交互命令出错时打印错误并返回提示符，之后正常退出不一定返回 `1`。退出码 `0` 不证明每条 SCPI 或采集在设备端执行成功。

## 4. 命令速查

| 命令 | 作用与结果 |
| --- | --- |
| `discover [广播地址]` | 约 2 秒内发送发现请求并汇总响应；仅未连接时使用 |
| `connect IPv4` | 登录模块；同一会话的业务、心跳、ACK 使用同一个 UDP socket |
| `sync` | 发送进入同步模式的 SCPI；需现场确认设备受控 |
| `interpolation linear` / `interpolation sine` | 设置全局插值方式为线性 / 正弦 |
| `collect_mode realtime` / `collect_mode single` | 设置全局采集模式为实时 / 单次；不自动发送 RUN 或 STOP |
| `:命令 0x参数,...` | 发送一条公开 SCPI，按白名单和参数范围校验；返回“已发送”，无执行回执 |
| `查看 [--json]` / `params [--json]` | 读取易读参数列表；加 --json 输出原始字段和协议单位 |
| `expect 字段 值` | 读取参数直到该字段匹配或约 3 秒超时；值支持十进制和 `0x` 十六进制 |
| `run` | 发送 RUN；按模块保存的配置开始采集 |
| `stop` | 发送 STOP；保留同步模式，可能触发波形上传 |
| `local` | 发送非同步请求以恢复本机操作；保持网络连接，不自动发送 STOP |
| `wait 秒数` | 允许 0～86400 秒及小数；需已连接，等待期间保持心跳和 ACK |
| `source 文件路径` | 交互模式中执行命令文件；不自动重新连接或隐式切换模式 |
| `disconnect` | 发送 LOGOUT 并关闭本地 socket；可随后重新发现或连接 |
| `help` / `quit` | 打印帮助 / 释放连接并退出 |

`sync`、`local`、`run`、`stop` 只是对应公开 SCPI 的简写，没有隐藏的额外业务命令。其他参数设置可输入本工具支持的原始 SCPI，使用 `help scpi` 查看列表，命令关键字区分大小写；完整公开定义见[SCPI 命令白名单](../../docs/protocols/03_scpi.md)。

插值方式和采集模式可使用上述友好命令，也可直接发送 `:Interpolation 0x0,0x1`、`:COLLECTmode 0x0,0x1`。两项都是全局设置，原始 SCPI 的第一参数固定填 `0`，第二参数仅接受 `0/1`，具体含义见[插值方式和采集模式](../../docs/protocols/03_scpi.md#43-插值方式和采集模式)。

已连接模块、发送 `sync` 并确认仪器受控后，可逐条执行或写入命令文件：

```text
interpolation sine
expect interpolation 1
collect_mode single
expect collect_mode 1
查看
```

预期两个字段均读回 `1`，易读列表显示插值方式 `sine`、采集模式 `single`。读回匹配后仍需核对仪器设置和采集表现；模式设置本身不表示采集已经开始、结束或上传。参数不匹配或超时时，命令文件停止后续操作，不继续 RUN。

本工具要求 SCPI 的每个参数都有 `0x` 前缀，避免把十进制误当成十六进制，并自动补为协议推荐的 16 位宽度和换行。例如十进制 1000 应输入 `0x3E8`，而 `0x1000` 表示十进制 4096。不需要手写字面的 `\n`。

工具按 DS4T252 公开档位校验，模式使能只接受 `0/1`，兼容参数按文档示例固定发送。位置码超出 `10～245` 时拒绝发送；本工具按 ADC 码值调节位置，不提供位置码与电压之间的换算。

## 5. 参数读取与成功判据

`params --json` 输出扁平 JSON；`params` 显示易读列表。JSON 和 `expect` 的常用字段如下，其他字段及枚举见[参数数据](../../docs/protocols/02_network_protocol.md#8-参数数据)：

| 字段 | 单位或含义 |
| --- | --- |
| `time_base_ps` | 10 格总采样时间，ps；不是每格时间 |
| `depth` | 总采样点数；按新版参数负载偏移 16 读取 |
| `interpolation` | 插值方式：0 线性（linear），1 正弦（sine）；负载偏移 24，小端 `uint16` |
| `collect_mode` | 采集模式：0 实时（realtime），1 单次（single）；负载偏移 26，小端 `uint16` |
| `sample_rate_divider` / `max_sample_rate_sps` | 原始分频值 / 最高采样率 Sa/s；负载偏移分别为 28 / 32 |
| `sample_rate_sps` | 由最高采样率除以分频值计算；任一为零时 JSON 为 `null`、易读列表显示未知；非整除时保留小数 |
| `ch1.enabled`、`ch2.enabled` | 1 开启，0 关闭；SCPI 中 CH1、CH2 的通道参数分别为 0、1 |
| `ch1.vdiv_uv`、`ch2.vdiv_uv` | µV/div |
| `ch1.ratio_x1000`、`ch2.ratio_x1000` | 探头倍率乘以 1000 |
| `ch1.offset_code`、`ch1.trigger_level_code` | CH1 垂直位置、触发位置的 ADC 码；CH2 同理 |
| `trigger.mode` / `trigger.type` | 模式 0 Auto、1 Normal；类型 0 上升沿、1 下降沿 |
| `trigger.channel` / `trigger.position` | 通道索引 / 触发采样点索引 |
| `trigger.margin` / `trigger.holdoff_ps` | 迟滞档位 / 释抑时间 ps |

例如 100 µs/div 的 10 格总时间是 1 ms，对应 `time_base_ps = 1000000000`。`expect time_base_ps 1000000000` 只核对这个字段，不验证所有参数。

`查看` 将插值方式和采集模式显示为对应枚举名称；收到公开范围外的值时显示“未知值”，JSON 保留原始整数，不自行解释成其他模式。`expect interpolation 1` 和 `expect collect_mode 1` 使用原始数值，不使用 `sine` 或 `single` 文本。

原有命令文件和 `expect depth` 继续使用；`sample_rate_sps` 保留为计算字段，`expect` 目标仍仅接受非负整数。要核对非整数采样率，分别核对原始分频值与最高采样率。未知采样率不匹配任何数值目标；采样率字段不能用来证明刚发送的参数已生效。

**必须区分：** SCPI 的“已发送”、下行分片 ACK、参数读回匹配、示波器实际执行，分别是不同的结果。参数查询没有事务号，模块也会主动发送参数；`expect` 只核对查询期间新收到的参数内容，不能保证严格对应某一次请求，更不能证明设备已执行。

RUN/STOP、进入同步和恢复本机操作以璞石示波器上的实际状态为准。这里没有图形界面的人工确认框，也没有固定测量任务的自动配置。

## 6. 退出与故障恢复

`disconnect` 和程序退出使用公开 LOGOUT 流程，不自动附带 STOP 或非同步命令；如果任务需要它们，应在文件中明确写出。LOGOUT 没有响应，模块收到退出后按[结束会话规则](../../docs/protocols/01_connection_and_modes.md#7-结束客户端会话logout)处理恢复。

普通 `disconnect`、Ctrl+C 或程序结束不等待整帧波形传输。退出即停止心跳和 ACK，可能结束尚未完成的传输；本示例不保存波形，也不将退出表示成“波形已完整接收”或“设备已恢复”。LOGOUT 丢失或异常退出时，仍需等待设备离线处理并现场核对。登录响应丢失时，客户端没有 token，不能发送有效 LOGOUT，应重新发现并按设备返回的连接状态处理。

收到设备的 `EXIT_CTRL_MODE`（`user_cmd=11`）后，示例自动按[本机请求退出流程](../../docs/protocols/01_connection_and_modes.md#64-本机请求退出同步模式)结束会话。已有 RUN 请求时只发送一次 STOP；已有 STOP 或已观察到未完成传输时沿用接收状态。未请求采集且没有未完成传输，或上一轮已结束并完成空闲等待时，直接 LOGOUT，不再请求新波形。需要等待传输时，暂停后续控制、保持心跳和 ACK，收到头与结束事件、完成 ACK 且空闲至少 1 秒后退出；从退出请求起最多等待 30 秒。模式切换本身不清除采集／传输待处理标志；这些标志仅记录客户端请求和收到的事件，不确认仪器真实状态。重复事件不重复 STOP 或延长期限，失败或超时明确提示未确认传输结束。退出流程开始后的 `disconnect` 或程序清理也等待该有限流程完成。命令文件中止，不自动继续。

本示例每次 `connect` 都以 token 为零申请新会话，不保留断线 token，也不实现 OTA 重连。模块普通重连保护为 30 秒，OTA 重连保护为 60 秒，同源 IP 可提前新登录并替换旧 token。实际操作以发现结果和登录错误中的剩余时间为准，手动连接后重新 `sync` 并核对参数。

| 现象 | 处理 |
| --- | --- |
| 发现列表为空 | 先断开其他 DSWave 窗口或客户端的设备连接；已连接模块不会回应发现。再核对广播地址、防火墙和网络 |
| 登录被拒绝 | 原客户端仍在线，先释放其会话再重试 |
| 登录超时 | 核对 IP、网络和固件；重新 discover，等待设备离线或重连保护结束后手动重试 |
| 等待原客户端重连 | 按返回的剩余秒数等待，再 discover / connect；不要循环抢占连接 |
| 旧版登录响应或 token 无效 | 核对模块固件版本；本示例要求新版 token 协议，断开后重新发现并连接 |
| 提示先 sync | 当前会话未发送同步请求；先 sync，并在设备上确认受控 |
| SCPI 发送成功但没有效果 | 检查实际模式、参数支持范围；用 params/expect 核对，并观察设备状态 |
| params/expect 超时或不一致 | 文件会停止；交互模式可检查后重试。不要绕过失败继续 RUN |
| 心跳超时 | 会话关闭，不自动重连或重新采集；恢复网络后 connect，再核对模式和配置 |
| 提示设备请求退出同步 | 等待自动退出，确认仪器恢复触摸；命令文件不会接着执行，重新连接前核对仪器 |
| 采样率显示未知 | 当前记录的分频值或最高采样率为零；其余参数仍可读取，不猜测采样率 |
| 输入路径找不到 | 相对路径相对于启动目录；带空格时用双引号。`#` 表示注释，不用于文件路径 |
| 设备黑屏、无响应或无法恢复触摸 | 停止任务，尝试断开并核对设备；仍无响应则按正常流程重启、排查固件和整机控制流程 |

发现、会话及参数布局统一查阅[网络报文](../../docs/protocols/02_network_protocol.md)。完整参数响应和退出请求首次收到立即 ACK，其他分片按整批收齐或接收空闲合并确认；新批次到达后不再确认迟到的旧批次。

## 7. 二次开发与首次使用检查

| 功能 | 代码入口 |
| --- | --- |
| 文本命令及文件预检查 | `parse_line()`、`parse_scpi()`、`prepare_script()` |
| 发现、登录、心跳 | `NetworkClient.dispatch()`、`handle_packet()`、`tick()` |
| 参数偏移、解析和核对 | `PARAMETER_LAYOUT`、`decode_parameters()`、`handle_fragment()` |
| 可靠分片 ACK 与去重 | `handle_fragment()` |
| 逐条执行和失败停止 | `execute_command()`、`execute_script()` |
| 设备请求退出、释放 | `begin_device_exit()`、`finish_device_exit()`、`disconnect()`、`main()` 的 `finally` |

这是一份可阅读、可修改的示例，不承诺为稳定 SDK。新增控制能力时优先增加命令文件中的公开 SCPI，不必增加界面或复制一套固件。完整接口以[开发接入导航](../../docs/protocols/README.md)为准。

首次使用时，在自己的设备和网络环境中确认以下操作结果：

- 交互控制与命令文件都按预期顺序执行；非法文件不执行前半段，参数不一致或超时后不执行后续 RUN。
- 对照仪器核对存储深度、时基及通道参数；有效分频时采样率计算正确，分频或最高采样率为零时显示未知。
- 切换插值方式和采集模式，对照仪器、易读显示与 JSON；原始 SCPI 和友好命令结果一致，非法输入在发送前被拒绝，未知读回值不映射为有效模式。
- 等待或输入期间保持心跳和 ACK；断线不自动继续任务，Ctrl+C 与正常退出后确认本机操作恢复。
- 在空闲、采集和 STOP 传输中分别从仪器端请求退出；重复请求、结束事件缺失、传输失败或断网不导致重复 RUN 或无限等待。

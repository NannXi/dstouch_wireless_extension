"""DSTouch 公共 Wi-Fi/UDP 命令行示例，仅依赖 Python 标准库。"""

import argparse
import ipaddress
import json
import math
import queue
import re
import select
import socket
import struct
import sys
import threading
import time
from collections import OrderedDict
from concurrent.futures import Future
from decimal import Decimal
from pathlib import Path


DISCOVERY_PORT = 63333
SERVICE_PORT = 8888
CLIENT_LOGIN_KEY = 0x18192A3B4C5D6FBB
HEARTBEAT_INTERVAL_S = 1.0
HEARTBEAT_TIMEOUT_S = 3.0
REQUEST_TIMEOUT_S = 3.0
DISCOVERY_TIMEOUT_S = 2.0
ACK_RECEIVE_IDLE_S = 0.2
ACK_COMPLETE_MASK = (1 << 32) - 1
EXIT_TRANSFER_TIMEOUT_S = 30.0
TRANSFER_QUIET_S = 1.0

# DS4T252 的公开档位；时基在协议中是 10 格总时间，单位 ps。
TIME_BASE_VALUES_PS = {
    value * unit_ps * 10
    for unit_ps, values in ((1000, (5, 10, 20, 50, 100, 200, 500)),
                           (1_000_000, (1, 2, 5, 10, 20, 50, 100, 200, 500)),
                           (1_000_000_000, (1, 2, 5, 10, 20, 50, 100, 200, 500)),
                           (1_000_000_000_000, (1, 2, 5, 10)))
    for value in values
}
VDIV_VALUES_UV = {value * 1000 for value in (1, 2, 5, 10, 20, 50, 100, 200, 500, 1000, 2000, 5000)}
PROBE_RATIO_VALUES = {100, 200, 500, 1000, 2000, 5000, 10000, 20000, 50000,
                      100000, 200000, 500000, 1000000}
# 每个元组对应命令参数。None 表示公开协议中未进一步限制的 uint64。
SCPI_RULES = {
    ":CONTROLenabled": ({0}, {0, 1}),
    ":Work:RUN": ({2}, {0}),
    ":Work:STOP": ({2}, {0}),
    ":SAMPLEtime": (TIME_BASE_VALUES_PS,),
    ":STORAGEdepth": ({20000, 200000, 2000000},),
    ":Interpolation": ({0}, {0, 1}),
    ":COLLECTmode": ({0}, {0, 1}),
    ":TRIGger:Mode": ({0, 1},),
    ":TRIGger:Type": ({0, 1},),
    ":TRIGger:Channel": ({0, 1}, {1}),
    ":TRIGger:Margin": (range(16),),
    ":TRIGger:SAMPLEindex": (None,),
    ":TRIGger:HOLDtime": (None,),
    ":ANALOG:CHANNEL:Enable": ({0, 1}, {0, 1}),
    ":ANALOG:CHANNEL:Invert": ({0, 1}, {0, 1}),
    ":ANALOG:CHANNEL:Coupling": ({0, 1}, {0, 1}),
    ":ANALOG:CHANNEL:BWlimit": ({0, 1}, {0, 1}),
    ":ANALOG:CHANNEL:Offset": ({0, 1}, range(10, 246)),
    ":ANALOG:CHANNEL:TRIGGERlevel": ({0, 1}, range(10, 246)),
    ":ANALOG:CHANNEL:Vdiv": ({0, 1}, VDIV_VALUES_UV),
    ":PROBEunit": ({0, 1}, {0, 1}),
    ":PROBEfactor": ({0, 1}, PROBE_RATIO_VALUES),
}
SCPI_ALIASES = {
    "sync": ":CONTROLenabled 0x0,0x1",
    "local": ":CONTROLenabled 0x0,0x0",
    "run": ":Work:RUN 0x2,0x0",
    "stop": ":Work:STOP 0x2,0x0",
}

# (负载偏移, 小端类型)。只解释公开字段，不解析波形或未支持的字段。
PARAMETER_LAYOUT = {
    "time_base_ps": (8, "Q"), "depth": (16, "Q"),
    "interpolation": (24, "H"), "collect_mode": (26, "H"),
    "sample_rate_divider": (28, "I"), "max_sample_rate_sps": (32, "Q"),
    "trigger.mode": (120, "H"), "trigger.type": (122, "H"), "trigger.channel": (124, "H"),
    "trigger.margin": (128, "Q"), "trigger.position": (136, "Q"), "trigger.holdoff_ps": (144, "Q"),
}
for channel_index, channel_offset in enumerate((40, 80), 1):
    for field_name, field_offset, field_type in (
        ("enabled", 0, "H"), ("invert", 2, "H"), ("coupling", 4, "H"),
        ("bandwidth", 6, "H"), ("offset_code", 8, "H"), ("trigger_level_code", 10, "H"),
        ("vdiv_uv", 16, "Q"), ("unit", 24, "H"), ("ratio_x1000", 32, "Q"),
    ):
        PARAMETER_LAYOUT[f"ch{channel_index}.{field_name}"] = (channel_offset + field_offset, field_type)

HELP_TEXT = """命令（每行一条）：
  discover [广播地址]    发现设备，默认 255.255.255.255；不会自动连接
  connect IPv4          登录指定模块并保持心跳
  sync                  请求同步模式；请在设备上确认受控
  :SCPI命令 0x参数,...  发送公开 SCPI，关键字区分大小写，参数使用十六进制
  查看 [--json]         只读取当前参数，不修改设置；英文命令 params 仍可用
  expect 字段 值        读回并核对一个字段，最多等待 3 秒；值可十进制或 0x 十六进制
  run / stop            分别发送开始 / 停止采集请求；stop 不退出同步模式
  local                 请求恢复本机操作，保留网络连接；不隐含 stop
  wait 秒数             等待期间仍处理心跳和 ACK，例如 wait 0.5
  source 文件路径       执行 UTF-8 命令文件（仅交互模式；路径可加双引号）
  disconnect            发送 LOGOUT 并断开；设备恢复需现场确认
  help [命令]           查看全部功能或指定参数的支持档位
  quit                  释放连接并退出

空行和 # 后的内容作为注释。发送成功、参数匹配和设备实际执行是不同的结果。
"""


TIME_UNITS_PS = {"ps": 1, "ns": 1000, "us": 1_000_000, "ms": 1_000_000_000, "s": 1_000_000_000_000}
# 名称: (SCPI, 单位换算或枚举, 中文说明)。通道命令使用 ch1/ch2 前缀。
SETTING_RULES = {
    "timebase": (":SAMPLEtime", TIME_UNITS_PS, "每格时基，例如 timebase 100us"),
    "depth": (":STORAGEdepth", {"": 1, "sa": 1, "k": 1000, "ksa": 1000, "m": 1_000_000, "msa": 1_000_000}, "采样深度，例如 depth 20k"),
    "interpolation": (":Interpolation", {"linear": 0, "sine": 1}, "插值方式：线性 / 正弦"),
    "collect_mode": (":COLLECTmode", {"realtime": 0, "single": 1}, "采集模式：实时 / 单次"),
    "trigger.mode": (":TRIGger:Mode", {"auto": 0, "normal": 1}, "触发模式"),
    "trigger.edge": (":TRIGger:Type", {"rising": 0, "falling": 1}, "触发边沿"),
    "trigger.source": (":TRIGger:Channel", {"ch1": 0, "ch2": 1}, "触发源；须选择已开启通道"),
    "trigger.margin": (":TRIGger:Margin", None, "触发迟滞档位 0～15"),
    "trigger.position": (":TRIGger:SAMPLEindex", None, "触发采样点索引（十进制）；应小于深度"),
    "trigger.holdoff": (":TRIGger:HOLDtime", TIME_UNITS_PS, "释抑时间，例如 trigger.holdoff 1us"),
    "enabled": (":ANALOG:CHANNEL:Enable", {"off": 0, "on": 1}, "通道开关"),
    "invert": (":ANALOG:CHANNEL:Invert", {"off": 0, "on": 1}, "波形反相"),
    "coupling": (":ANALOG:CHANNEL:Coupling", {"dc": 0, "ac": 1}, "耦合方式"),
    "bandwidth": (":ANALOG:CHANNEL:BWlimit", {"full": 0, "20mhz": 1}, "带宽限制"),
    "scale": (":ANALOG:CHANNEL:Vdiv", {"uv": 1, "mv": 1000, "v": 1_000_000}, "垂直档位，例如 ch1.scale 1V（协议电压档位）"),
    "unit": (":PROBEunit", {"v": 0, "a": 1}, "通道单位"),
    "ratio": (":PROBEfactor", {"": 1000, "x": 1000}, "探头倍率，例如 ch1.ratio 1x"),
    "offset": (":ANALOG:CHANNEL:Offset", None, "垂直位置 ADC 码 10～245，暂不支持电压换算"),
    "level": (":ANALOG:CHANNEL:TRIGGERlevel", None, "触发电平 ADC 码 10～245，暂不支持电压换算"),
}
CHANNEL_SETTINGS = {"enabled", "invert", "coupling", "bandwidth", "scale", "unit", "ratio", "offset", "level"}
QUANTITY_SETTINGS = {"timebase", "depth", "trigger.holdoff", "scale", "ratio"}


def setting_key(name):
    if name.startswith(("ch1.", "ch2.")) and name[4:] in CHANNEL_SETTINGS:
        return name[4:]
    return name if name in SETTING_RULES and name not in CHANNEL_SETTINGS else None


def parse_setting(name, token):
    key = setting_key(name)
    scpi, choices, _ = SETTING_RULES[key]
    token = token.lower().replace("µ", "u").replace("μ", "u").replace("×", "x")
    if key in QUANTITY_SETTINGS:
        match = re.fullmatch(r"(\d+(?:\.\d+)?)([a-z]*)", token)
        if not match or match[2] not in choices:
            raise ValueError(f"数值或单位错误；输入 help {name} 查看用法")
        value = Decimal(match[1]) * choices[match[2]]
        if key == "timebase":
            value *= 10
        if value != value.to_integral_value() or not 0 <= value <= 0xFFFFFFFFFFFFFFFF:
            raise ValueError("数值精度或范围超出协议限制")
        value = int(value)
    elif choices is not None:
        if token not in choices:
            raise ValueError(f"可选值：{', '.join(choices)}")
        value = choices[token]
    else:
        if not re.fullmatch(r"\d+", token):
            raise ValueError("请输入非负十进制整数")
        value = int(token)
        if value > 0xFFFFFFFFFFFFFFFF:
            raise ValueError("数值超出 uint64 范围")
    values = [int(name[2]) - 1, value] if key in CHANNEL_SETTINGS else [value]
    if key in ("interpolation", "collect_mode"):
        values.insert(0, 0)  # 全局设置的第一参数为兼容占位，不表示通道。
    if key == "trigger.source":
        values.append(1)
    try:
        return parse_scpi(scpi + " " + ",".join(f"0x{item:X}" for item in values))
    except ValueError as error:
        raise ValueError(f"{error}；输入 help {name} 查看支持档位") from error


def format_quantity(value, units):
    if value == 0:
        return f"0 {units[-1][0]}"
    for unit, factor in units:
        if value >= factor and value % factor == 0:
            return f"{value // factor} {unit}"
    return str(value)


def setting_help(name):
    key = setting_key(name)
    scpi, choices, description = SETTING_RULES[key]
    if key == "timebase":
        options = [format_quantity(value // 10, (("s", 10**12), ("ms", 10**9), ("us", 10**6), ("ns", 1000))) for value in sorted(TIME_BASE_VALUES_PS)]
    elif key == "scale":
        options = [format_quantity(value, (("V", 10**6), ("mV", 1000))) for value in sorted(VDIV_VALUES_UV)]
    elif key == "depth":
        options = ["20k", "200k", "2M"]
    elif key == "ratio":
        options = [f"{value / 1000:g}x" for value in sorted(PROBE_RATIO_VALUES)]
    elif key == "trigger.holdoff":
        options = ["非负时间，单位 ps/ns/us/ms/s；最小精度 1 ps，最大 uint64 ps"]
    else:
        options = list(choices) if choices else [description]
    return f"{name} 值：{description}\n可选值：" + "、".join(options) + f"\n对应公开命令：{scpi}"


def help_text(topic=None):
    topic = {"params": "查看"}.get(topic, topic)
    if topic in SCPI_ALIASES:
        return {"sync": "sync：请求同步；确认设备受控后再设置参数。", "local": "local：请求恢复本机操作，不隐含 STOP 或传输完成。", "run": "run：发送开始采集请求，需先 sync。", "stop": "stop：发送停止请求，可能触发传输；保持连接以继续 ACK。"}[topic]
    if topic and setting_key(topic):
        return setting_help(topic)
    if topic == "expect":
        return "expect 字段 值：按原始协议单位核对，支持十进制或 0x；不使用带单位输入。\n字段：" + ", ".join((*PARAMETER_LAYOUT, "sample_rate_sps"))
    if topic == "scpi":
        return "公开 SCPI（参数使用十六进制，关键字区分大小写）：\n" + "\n".join(SCPI_RULES)
    if topic:
        lines = [line for line in HELP_TEXT.splitlines() if line.strip().startswith(topic + " ") or line.strip().startswith(topic + " /")]
        if lines:
            return "\n".join(lines)
        raise ValueError("未知帮助项；输入 help 查看全部命令")
    settings = []
    for key, (_, _, description) in SETTING_RULES.items():
        name = "ch1." + key if key in CHANNEL_SETTINGS else key
        settings.append(f"  {name} 值    {description}")
    return HELP_TEXT + "\n参数设置（ch1 可替换为 ch2）：\n" + "\n".join(settings) + "\n\nhelp timebase / help ch1.scale：查看全部档位；help expect：查看核对字段；help scpi：列出公开 SCPI。\n单位紧跟数值，例如 100us、1V、20k；不含 /div。采样率仅可读。"


def format_parameters(parameters):
    time_value = format_quantity(parameters["time_base_ps"] // 10, (("s", 10**12), ("ms", 10**9), ("us", 10**6), ("ns", 1000), ("ps", 1)))
    sample_rate = parameters["sample_rate_sps"]
    sample_rate_text = "尚未取得有效分频/最高采样率" if sample_rate is None else f"{sample_rate} Sa/s（只读，按分频计算）"
    lines = ["模块读回参数（不证明设备已执行）：", f"时基：{time_value}/格", f"采样率：{sample_rate_text}", f"采样深度：{format_quantity(parameters['depth'], (('MSa', 1_000_000), ('kSa', 1000), ('Sa', 1)))}"]
    for name, value in parameters.items():
        if name in ("time_base_ps", "sample_rate_sps", "sample_rate_divider", "max_sample_rate_sps", "depth"):
            continue
        key = name.split(".")[-1]
        mapped_key = {"interpolation": "interpolation", "collect_mode": "collect_mode", "type": "trigger.edge", "channel": "trigger.source", "mode": "trigger.mode", "enabled": "enabled", "invert": "invert", "coupling": "coupling", "bandwidth": "bandwidth", "unit": "unit"}.get(key)
        if mapped_key:
            choices = SETTING_RULES[mapped_key][1]
            display = next((label for label, code in choices.items() if code == value), f"未知值({value})")
        elif key == "vdiv_uv":
            display = format_quantity(value, (("V", 10**6), ("mV", 1000), ("uV", 1))) + "/格（协议电压档位）"
        elif key == "ratio_x1000":
            display = f"{value / 1000:g}x"
        elif key == "holdoff_ps":
            display = format_quantity(value, (("s", 10**12), ("ms", 10**9), ("us", 10**6), ("ns", 1000), ("ps", 1)))
        else:
            display = f"{value}" + ("（ADC 码）" if key.endswith("_code") else "")
        labels = {"interpolation": "插值方式", "collect_mode": "采集模式", "mode": "触发模式", "type": "触发边沿", "channel": "触发源", "margin": "触发迟滞档位", "position": "触发采样点索引", "holdoff_ps": "触发释抑", "enabled": "开关", "invert": "反相", "coupling": "耦合", "bandwidth": "带宽", "offset_code": "垂直位置", "trigger_level_code": "触发电平", "vdiv_uv": "量程", "unit": "单位", "ratio_x1000": "探头倍率"}
        prefix = name.split(".")[0].upper() + " " if name.startswith("ch") else ""
        lines.append(f"{prefix}{labels[key]}：{display}")
    return "\n".join(lines)


def unicast_ipv4(value):
    address = ipaddress.IPv4Address(value)
    if address.is_multicast or address.is_unspecified or int(address) == 0xFFFFFFFF:
        raise ValueError("请填写设备的单播 IPv4 地址")
    return str(address)


def parse_scpi(text):
    parts = text.split(None, 1)
    if len(parts) != 2 or parts[0] not in SCPI_RULES:
        raise ValueError("未知 SCPI 或缺少参数；请按公开 SCPI 文档的大小写输入")
    command = parts[0]
    tokens = [value.strip() for value in parts[1].split(",")]
    rules = SCPI_RULES[command]
    if len(tokens) != len(rules):
        raise ValueError(f"{command} 需要 {len(rules)} 个参数")
    if any(re.fullmatch(r"0[xX][0-9a-fA-F]{1,16}", token) is None for token in tokens):
        raise ValueError("SCPI 参数必须是 0x 开头的十六进制整数，例如 0x3E8 表示十进制 1000")
    arguments = tuple(int(token, 16) for token in tokens)
    for index, (value, rule) in enumerate(zip(arguments, rules), 1):
        if rule is not None and value not in rule:
            raise ValueError(f"{command} 第 {index} 个参数超出 DS4T252 公开范围或本示例支持值")
    normalized = command + " " + ",".join(f"0x{value:016X}" for value in arguments) + "\n"
    if len(normalized.encode("ascii")) + 6 > 100:
        raise ValueError("SCPI 报文超过 100 字节")
    return command, arguments, normalized


def parse_line(line, allow_source=False):
    text = line.split("#", 1)[0].strip()
    if not text:
        return None
    if text.startswith(":"):
        return "scpi", parse_scpi(text)
    parts = text.split(None, 1)
    command, remainder = parts[0], parts[1] if len(parts) == 2 else ""
    # 路径单独处理，避免把 Windows 路径的反斜杠当作转义符。
    if command == "source":
        if not allow_source:
            raise ValueError("命令文件中不支持嵌套 source；请将任务写在同一个文件中")
        path = remainder.strip()
        if len(path) >= 2 and path[0] == path[-1] and path[0] in "\"'":
            path = path[1:-1]
        if not path:
            raise ValueError("source 需要文件路径")
        return command, path
    tokens = text.split()
    command, arguments = tokens[0], tokens[1:]
    if command == "查看":
        command = "params"
    if setting_key(command):
        if len(arguments) != 1:
            raise ValueError(f"需要一个值；输入 help {command} 查看用法")
        return "scpi", parse_setting(command, arguments[0])
    if command == "help" and len(arguments) <= 1:
        topic = arguments[0] if arguments else None
        help_text(topic)
        return "help", topic
    if command == "params" and arguments == ["--json"]:
        return "params", "json"
    if command in SCPI_ALIASES and not arguments:
        return "scpi", parse_scpi(SCPI_ALIASES[command])
    if command in ("help", "quit", "params", "disconnect") and not arguments:
        return command, None
    if command == "connect" and len(arguments) == 1:
        return command, unicast_ipv4(arguments[0])
    if command == "discover" and len(arguments) <= 1:
        return command, str(ipaddress.IPv4Address(arguments[0] if arguments else "255.255.255.255"))
    if command == "wait" and len(arguments) == 1:
        seconds = float(arguments[0])
        if not math.isfinite(seconds) or not 0 <= seconds <= 86400:
            raise ValueError("wait 的秒数必须在 0～86400 之间")
        return command, seconds
    if command == "expect" and len(arguments) == 2:
        field, token = arguments
        if field not in PARAMETER_LAYOUT and field != "sample_rate_sps":
            raise ValueError("未知参数字段；使用 查看 --json 查看字段名")
        value = int(token, 16 if token.lower().startswith("0x") else 10)
        if not 0 <= value <= 0xFFFFFFFFFFFFFFFF:
            raise ValueError("expect 的目标值必须是 uint64 范围内的非负整数")
        return command, (field, value)
    raise ValueError("命令或参数不正确；输入 help 查看用法")


def prepare_script(text, filename):
    commands = []
    for line_number, line in enumerate(text.splitlines(), 1):
        try:
            parsed = parse_line(line)
        except ValueError as error:
            raise ValueError(f"{filename}:{line_number}: {error}") from error
        if parsed is not None:
            commands.append((line_number, parsed))
    return commands


def decode_parameters(payload):
    if len(payload) != 152 or struct.unpack_from("<H", payload)[0] != 1:
        raise ValueError("参数负载长度或命令号不匹配")
    parameters = {name: struct.unpack_from("<" + field_type, payload, offset)[0]
                  for name, (offset, field_type) in PARAMETER_LAYOUT.items()}
    divider = parameters["sample_rate_divider"]
    max_sample_rate_sps = parameters["max_sample_rate_sps"]
    # 初始分频可能为 0；未知采样率不能伪装成 0 Sa/s，也不能阻止读取其他参数。
    parameters["sample_rate_sps"] = None
    if divider and max_sample_rate_sps:
        quotient, remainder = divmod(max_sample_rate_sps, divider)
        parameters["sample_rate_sps"] = quotient if remainder == 0 else max_sample_rate_sps / divider
    return parameters


class NetworkClient(threading.Thread):
    """网络线程独占 socket；终端等待输入时仍维持心跳、接收并确认分片。"""

    def __init__(self):
        super().__init__(daemon=True)
        self.requests = queue.Queue()
        self.running = True
        self.udp_socket = None
        self.peer = None
        self.state = "disconnected"
        self.sync_requested = False
        self.session_token = 0
        self.pending = None
        self.last_heartbeat_s = 0.0
        self.next_heartbeat_s = 0.0
        self.last_warning_s = 0.0
        self.received_masks = OrderedDict()
        self.pending_ack_batches = set()
        self.last_fragment_s = 0.0
        self.run_requested = False
        self.stop_requested = False
        self.transfer_head_seen = False
        self.transfer_end_seen = False
        self.exit_control_deadline_s = 0.0
        self.start()

    def call(self, action, value=None):
        if not self.is_alive():
            raise RuntimeError("网络线程已退出，请重新启动程序")
        future = Future()
        self.requests.put((action, value, future))
        timeout_s = (value if action == "wait" else 0) + EXIT_TRANSFER_TIMEOUT_S + 8
        return future.result(timeout=timeout_s)

    def finish(self, result=None, error=None):
        if self.pending is not None:
            future = self.pending["future"]
            self.pending = None
            if error is None:
                future.set_result(result)
            else:
                future.set_exception(error)

    def close_socket(self):
        if self.udp_socket is not None:
            self.udp_socket.close()
        self.udp_socket = None
        self.peer = None
        self.state = "disconnected"
        self.sync_requested = False
        self.session_token = 0
        self.received_masks.clear()
        self.pending_ack_batches.clear()
        self.last_fragment_s = 0.0
        self.run_requested = False
        self.stop_requested = False
        self.transfer_head_seen = False
        self.transfer_end_seen = False
        self.exit_control_deadline_s = 0.0

    def open_socket(self):
        self.udp_socket = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.udp_socket.bind(("0.0.0.0", 0))
        self.udp_socket.setblocking(False)

    def send_command(self, command, payload=b""):
        if not self.session_token:
            raise ValueError("尚未取得有效会话 token；请重新连接")
        self.udp_socket.sendto(struct.pack("<HI", command, self.session_token) + payload, self.peer)

    def send_ack(self, batch_id):
        received_mask = self.received_masks[batch_id]
        # token 插在命令号后；原 ACK 的两个对齐字节仍需保留。
        self.send_command(103, struct.pack("<2xII", batch_id, received_mask))
        self.pending_ack_batches.discard(batch_id)

    def flush_pending_acks(self):
        for batch_id in self.received_masks:
            if batch_id in self.pending_ack_batches:
                self.send_ack(batch_id)

    def disconnect(self):
        try:
            # 未收到登录 token 时无法发送有效 LOGOUT，需等待模块离线处理。
            if self.udp_socket is not None and self.peer is not None and self.session_token:
                try:
                    self.flush_pending_acks()
                finally:
                    self.send_command(101)
        finally:
            self.close_socket()

    def dispatch(self, action, value, future):
        if self.exit_control_deadline_s:
            # 将文件执行/清理请求留到退出完成后再返回，避免主线程提前关闭 socket。
            if self.pending is not None:
                if action not in ("disconnect", "shutdown"):
                    raise RuntimeError("正在处理设备退出请求，请等待")
                self.finish(error=RuntimeError("当前操作已取消，正在处理设备退出请求"))
            self.pending = {"action": action, "future": future}
            return
        if action in ("disconnect", "shutdown"):
            self.finish(error=RuntimeError("当前操作已取消，正在释放连接"))
            try:
                self.disconnect()
                future.set_result("已结束本地会话；取得 token 的会话已尝试发送 LOGOUT，请确认设备恢复本机操作。")
            finally:
                if action == "shutdown":
                    self.running = False
            return
        if self.pending is not None:
            raise RuntimeError("上一条命令尚未结束")
        now_s = time.monotonic()
        if action in ("discover", "connect"):
            if self.state != "disconnected":
                raise ValueError("请先 disconnect，再发现或连接设备")
            self.open_socket()
            self.state = "discovering" if action == "discover" else "connecting"
            self.pending = {"action": action, "future": future,
                            "deadline_s": now_s + (DISCOVERY_TIMEOUT_S if action == "discover" else REQUEST_TIMEOUT_S)}
            if action == "discover":
                self.udp_socket.setsockopt(socket.SOL_SOCKET, socket.SO_BROADCAST, 1)
                self.pending.update(target=value, devices={}, next_query_s=0.0)
            else:
                self.peer = (value, SERVICE_PORT)
                # 新会话 token=0；保留固件结构体的字段对齐和末尾填充。
                self.udp_socket.sendto(struct.pack("<H6xQI4x", 100, CLIENT_LOGIN_KEY, 0), self.peer)
            return
        if self.state != "connected":
            raise ValueError("尚未连接；请先 connect 设备IPv4")
        if action == "scpi":
            command, arguments, normalized = value
            if command != ":CONTROLenabled" and not self.sync_requested:
                raise ValueError("请先输入 sync，并确认设备已进入受控状态")
            self.send_command(4, normalized.encode("ascii"))
            if command == ":CONTROLenabled":
                self.sync_requested = arguments[1] != 0
            if command == ":Work:STOP":
                self.run_requested = False
                self.stop_requested = True
                self.transfer_head_seen = False
                self.transfer_end_seen = False
            elif command == ":Work:RUN":
                self.run_requested = True
                self.stop_requested = False
                self.transfer_head_seen = False
                self.transfer_end_seen = False
            future.set_result("已发送（未确认设备执行）：" + normalized.strip())
        elif action in ("params", "expect", "wait"):
            self.pending = {"action": action, "future": future, "value": value,
                            "deadline_s": now_s + (value if action == "wait" else REQUEST_TIMEOUT_S),
                            "next_query_s": 0.0, "queries_sent": 0, "last_actual": None}
        else:
            raise ValueError("不支持的网络操作")

    def warn_packet(self):
        now_s = time.monotonic()
        if now_s - self.last_warning_s >= 1:
            print("[提示] 忽略格式不符合公开协议的报文；请检查固件版本。", file=sys.stderr, flush=True)
            self.last_warning_s = now_s

    def begin_device_exit(self):
        if self.exit_control_deadline_s:
            return
        self.exit_control_deadline_s = time.monotonic() + EXIT_TRANSFER_TIMEOUT_S
        self.sync_requested = False
        if self.run_requested:
            self.transfer_head_seen = False
            self.transfer_end_seen = False
            self.send_command(4, parse_scpi(SCPI_ALIASES["stop"])[2].encode("ascii"))
            self.run_requested = False
            self.stop_requested = True
        elif not self.stop_requested and not self.transfer_head_seen:
            self.finish_device_exit("设备请求退出同步，当前没有待停止的 RUN 或未完成传输")
            return
        print("[提示] 设备请求退出同步：停止后续操作，等待传输结束后自动 LOGOUT（最多 30 秒）。", file=sys.stderr, flush=True)

    def finish_device_exit(self, reason):
        action = self.pending["action"] if self.pending is not None else None
        try:
            self.disconnect()
        finally:
            if action == "shutdown":
                self.running = False
        message = reason + "；已尝试 LOGOUT，请确认本机触摸恢复，不自动继续任务。"
        if action in ("disconnect", "shutdown"):
            self.finish(message)
        else:
            self.finish(error=RuntimeError(message))
        print("[提示] " + message, file=sys.stderr, flush=True)

    def handle_discovery(self, packet, source):
        # 保留旧发现响应的前缀解析；新字段仅在长度足够时读取。
        if len(packet) < 68 or source[1] != DISCOVERY_PORT:
            return
        fields = [packet[start:end].split(b"\0", 1)[0].decode("ascii")
                  for start, end in ((2, 17), (17, 32), (32, 52), (52, 68))]
        device_id, name, product_id, address = fields
        address = unicast_ipv4(address)
        if device_id and name and address == source[0]:
            device = {"ip": address, "name": name, "product": product_id}
            if len(packet) >= 84:
                device["firmware_version"] = packet[68:84].split(b"\0", 1)[0].decode("ascii")
            if len(packet) >= 214:
                device["compatible_firmware_versions"] = packet[84:212].split(b"\0", 1)[0].decode("ascii")
                device["connection_state"] = {0: "idle", 1: "online", 2: "reconnecting"}.get(packet[212], f"unknown({packet[212]})")
                device["reconnect_remaining_seconds"] = packet[213]
            self.pending["devices"][address] = device

    def handle_fragment(self, packet):
        if not 10 <= len(packet) <= 1472:
            raise ValueError("分片长度错误")
        _, section_index, batch_id, user_command = struct.unpack_from("<HHIH", packet)
        expected_size = {1: 152, 6: 40, 8: 0, 9: 0, 10: 0, 11: 0}.get(user_command)
        if section_index >= 32 or (expected_size is not None and len(packet) - 10 != expected_size):
            raise ValueError("分片序号或负载长度错误")
        if user_command in (1, 6) and struct.unpack_from("<H", packet, 10)[0] != user_command:
            raise ValueError("分片与负载命令号不匹配")
        if self.received_masks:
            newest_batch_id = next(reversed(self.received_masks))
            batch_delta = (batch_id - newest_batch_id) & 0xFFFFFFFF
            if batch_delta >= 0x80000000:
                return  # 固件已经推进到新批次，不再发送旧批次 ACK。
            if batch_delta:
                self.pending_ack_batches.clear()
        previous_mask = self.received_masks.get(batch_id, 0)
        received_mask = previous_mask | (1 << section_index)
        self.received_masks[batch_id] = received_mask
        self.received_masks.move_to_end(batch_id)
        self.pending_ack_batches.add(batch_id)
        self.last_fragment_s = time.monotonic()
        if len(self.received_masks) > 8:
            expired_batch_id, _ = self.received_masks.popitem(last=False)
            self.pending_ack_batches.discard(expired_batch_id)
        if previous_mask & (1 << section_index):
            return
        if received_mask == ACK_COMPLETE_MASK or user_command in (1, 11):
            self.send_ack(batch_id)
        if user_command == 1:
            parameters = decode_parameters(packet[10:])
            if self.exit_control_deadline_s:
                return  # 自动退出期间不让参数响应恢复命令文件。
            pending = self.pending
            if pending is None or pending["action"] not in ("params", "expect") or not pending["queries_sent"]:
                return
            if pending["action"] == "params":
                self.finish(parameters)
            else:
                field, expected = pending["value"]
                pending["last_actual"] = parameters[field]
                if parameters[field] == expected:
                    self.finish(f"模块读回匹配：{field} = {expected}（不证明设备已执行）")
        elif user_command in (9, 10):
            if self.exit_control_deadline_s:
                self.finish_device_exit("退出期间波形传输失败或取消")
                return
            self.stop_requested = False
            self.transfer_head_seen = False
            self.transfer_end_seen = False
            print("[提示] 收到波形传输失败或取消事件；已安排 ACK，不作为 SCPI 执行回执。", file=sys.stderr, flush=True)
        elif user_command == 6:
            self.transfer_head_seen = True
        elif user_command == 8:
            self.transfer_end_seen = True
        elif user_command == 11:
            self.begin_device_exit()
        # 波形负载不保留；累计接收位图用于确认分片，不验证整帧。

    def handle_packet(self, packet, source):
        if len(packet) < 2:
            return
        command = struct.unpack_from("<H", packet)[0]
        if self.state == "discovering":
            if command == 666:
                self.handle_discovery(packet, source)
            return
        if source != self.peer:
            return
        if self.state == "connecting":
            if command == 100 and len(packet) == 8:
                self.finish(error=RuntimeError("收到旧版登录响应；本示例要求支持会话 token 的新版固件"))
                self.close_socket()
            elif command == 100 and len(packet) == 16:
                error, session_token, remaining_seconds = struct.unpack_from("<iIH", packet, 4)
                if error:
                    reason = {1: "已有客户端在线", 2: "设备正在等待原客户端重连", 3: "会话 token 无效"}.get(error, f"未知错误码 {error}")
                    self.finish(error=RuntimeError(f"登录被拒绝：{reason}；重连保护剩余 {remaining_seconds} 秒。可 discover 查看状态后手动重试。"))
                    self.close_socket()
                elif session_token == 0:
                    self.finish(error=RuntimeError("登录响应的会话 token 为零；请检查固件协议"))
                    self.close_socket()
                else:
                    self.session_token = session_token
                    self.state = "connected"
                    self.last_heartbeat_s = time.monotonic()
                    self.next_heartbeat_s = 0.0
                    self.finish("登录成功。可输入 查看 读取参数；修改参数请先 sync，再输入 timebase 100us 等指令；help 可查看用法。")
            return
        if command == 104 and len(packet) == 2:
            self.last_heartbeat_s = time.monotonic()
        elif command == 500:
            self.handle_fragment(packet)

    def tick(self):
        now_s = time.monotonic()
        if self.state == "connected":
            if now_s - self.last_heartbeat_s >= HEARTBEAT_TIMEOUT_S:
                raise TimeoutError("心跳超时，连接已关闭；请核对设备状态后重新连接")
            if now_s >= self.next_heartbeat_s:
                self.send_command(102)
                self.next_heartbeat_s = now_s + HEARTBEAT_INTERVAL_S
        transfer_quiet = (self.transfer_head_seen and self.transfer_end_seen and not self.pending_ack_batches
                          and now_s - self.last_fragment_s >= TRANSFER_QUIET_S)
        if self.exit_control_deadline_s:
            if transfer_quiet:
                self.finish_device_exit("已收到波形结束事件并完成待发 ACK")
            elif now_s >= self.exit_control_deadline_s:
                self.finish_device_exit("退出等待超时，未确认传输结束")
            return
        if transfer_quiet:
            # 只结束本地传输等待，不把波形结束当作仪器 STOP 执行回执。
            self.stop_requested = False
            self.transfer_head_seen = False
            self.transfer_end_seen = False
        pending = self.pending
        if pending is None:
            return
        action = pending["action"]
        if now_s >= pending["deadline_s"]:
            if action == "discover":
                self.finish(list(pending["devices"].values()))
                self.close_socket()
            elif action == "wait":
                self.finish(f"等待 {pending['value']:g} 秒结束。")
            elif action == "expect" and pending["last_actual"] is not None:
                field, expected = pending["value"]
                self.finish(error=ValueError(f"参数不一致：{field}，目标 {expected}，最近读回 {pending['last_actual']}"))
            else:
                self.finish(error=TimeoutError("登录超时，未取得会话 token；请 discover 查看连接状态，等待设备离线或重连保护结束后手动重试" if action == "connect" else "参数读回超时"))
                if action == "connect":
                    self.disconnect()
            return
        if action == "discover" and now_s >= pending["next_query_s"]:
            local_port = self.udp_socket.getsockname()[1]
            self.udp_socket.sendto(struct.pack("<HH", 666, local_port), (pending["target"], DISCOVERY_PORT))
            pending["next_query_s"] = now_s + 0.5
        elif action in ("params", "expect") and now_s >= pending["next_query_s"] and pending["queries_sent"] < 3:
            self.send_command(1)
            pending["queries_sent"] += 1
            pending["next_query_s"] = now_s + 1.0

    def run(self):
        try:
            while self.running:
                try:
                    self.tick()  # 先检查心跳期限，不向已离线会话继续下发操作。
                    try:
                        action, value, future = self.requests.get_nowait()
                    except queue.Empty:
                        pass
                    else:
                        try:
                            self.dispatch(action, value, future)
                        except (ValueError, RuntimeError, OSError) as error:
                            if self.pending is not None and self.pending["future"] is future:
                                self.finish(error=error)
                            elif not future.done():
                                future.set_exception(error)
                            if isinstance(error, OSError):
                                self.close_socket()
                    if self.udp_socket is None:
                        time.sleep(0.02)
                        continue
                    if select.select([self.udp_socket], [], [], 0.02)[0]:
                        for _ in range(64):
                            try:
                                packet, source = self.udp_socket.recvfrom(65535)
                            except BlockingIOError:
                                break
                            try:
                                self.handle_packet(packet, source)
                            except (ValueError, UnicodeError):
                                self.warn_packet()
                            if self.udp_socket is None:
                                break
                    elif (self.state == "connected" and self.pending_ack_batches
                          and time.monotonic() - self.last_fragment_s >= ACK_RECEIVE_IDLE_S):
                        self.flush_pending_acks()
                except OSError as error:
                    if self.pending is not None and self.pending["action"] == "shutdown":
                        self.running = False
                    self.finish(error=error)
                    self.close_socket()
                    print(f"[网络错误] {error}", file=sys.stderr, flush=True)
        finally:
            self.finish(error=RuntimeError("网络线程已结束"))
            self.close_socket()


def print_result(result):
    if isinstance(result, (dict, list)):
        print(json.dumps(result, ensure_ascii=False, indent=2), flush=True)
    elif result is not None:
        print(result, flush=True)


def execute_command(client, parsed):
    action, value = parsed
    if action == "quit":
        return False
    if action == "help":
        print(help_text(value))
    elif action == "params":
        result = client.call("params")
        print_result(result if value == "json" else format_parameters(result))
    else:
        print_result(client.call(action, value))
    return True


def execute_script(client, commands, filename):
    for line_number, parsed in commands:
        detail = parsed[1][2].strip() if parsed[0] == "scpi" else f"{parsed[0]} {parsed[1] if parsed[1] is not None else ''}".strip()
        print(f"[{filename}:{line_number}] {detail}", flush=True)
        try:
            if not execute_command(client, parsed):
                return False
        except (ValueError, RuntimeError, OSError) as error:
            raise RuntimeError(f"{filename}:{line_number}: {error}；后续命令未执行") from error
    print("命令文件执行结束（不代表设备执行或波形传输完成）。", flush=True)
    return True


def main():
    parser = argparse.ArgumentParser(description="DSTouch 命令行远程控制：交互输入或执行命令文件")
    parser.add_argument("--host", help="启动后登录此 IPv4 地址；不自动进入同步模式")
    parser.add_argument("--file", "-f", type=Path, help="执行 UTF-8 命令文件后退出")
    arguments = parser.parse_args()
    # 文件先整体检查命令格式，再联网，避免后半段拼写错误导致前半段已经执行。
    try:
        host = unicast_ipv4(arguments.host) if arguments.host else None
        script_name = str(arguments.file) if arguments.file else "<stdin>"
        commands = (prepare_script(arguments.file.read_text(encoding="utf-8-sig"), script_name)
                    if arguments.file else None)
        if commands is None and not sys.stdin.isatty():
            commands = prepare_script(sys.stdin.read().lstrip("\ufeff"), script_name)
    except (OSError, ValueError) as error:
        print(f"错误：{error}", file=sys.stderr)
        return 1
    client = NetworkClient()
    exit_code = 0
    try:
        if host:
            print_result(client.call("connect", host))
        if commands is not None:
            execute_script(client, commands, script_name)
        else:
            print(help_text())
            while True:
                try:
                    line = input("dstouch> ")
                except EOFError:
                    break
                try:
                    parsed = parse_line(line, allow_source=True)
                    if parsed is None:
                        continue
                    if parsed[0] == "source":
                        path = Path(parsed[1])
                        task = prepare_script(path.read_text(encoding="utf-8-sig"), str(path))
                        try:
                            keep_running = execute_script(client, task, str(path))
                        except (ValueError, RuntimeError, OSError):
                            try:
                                print_result(client.call("disconnect"))
                            except (ValueError, RuntimeError, OSError) as cleanup_error:
                                print(f"释放连接失败：{cleanup_error}", file=sys.stderr)
                            raise
                        if not keep_running:
                            break
                    elif not execute_command(client, parsed):
                        break
                except EOFError:
                    break
                except (ValueError, RuntimeError, OSError) as error:
                    print(f"错误：{error}", file=sys.stderr, flush=True)
    except KeyboardInterrupt:
        print("\n已中断；正在释放连接。", file=sys.stderr)
        exit_code = 130
    except (ValueError, RuntimeError, OSError) as error:
        print(f"错误：{error}", file=sys.stderr)
        exit_code = 1
    finally:
        try:
            print_result(client.call("shutdown"))
            client.join(timeout=1)
        except (ValueError, RuntimeError, OSError) as error:
            print(f"释放连接失败：{error}；请确认设备状态。", file=sys.stderr)
            if exit_code == 0:
                exit_code = 1
    return exit_code


if __name__ == "__main__":
    raise SystemExit(main())

#!/usr/bin/env python3
"""Send one ephemeral Tuya login command to CircuitCheck on its STM32 USB port.

Tuya specification: https://developer.tuya.com/en/docs/iot/MQTT-protocol?id=Kb65nphxrj8f1
No real credentials in the source, arguments, environment, log, or files.
"""
import argparse
import getpass
import hashlib
import hmac
import re
import sys
import time
import warnings

REGIONS = ("cn", "eu-central", "us-west", "us-east", "eu-west", "in", "sg")
DEVICE = re.compile(r"[A-Za-z0-9]{8,32}")
PORT = re.compile(r"(?:COM[1-9][0-9]{0,3}|/dev/(?:tty(?:USB|ACM)[0-9]+|cu\.(?:usbserial|usbmodem)[A-Za-z0-9._-]+))",
                  re.IGNORECASE | re.ASCII)
SECRET = re.compile(r"[!-~]{1,128}")


class OperatorError(Exception):
    """Failure whose public message must not contain device credentials."""


class RedactingParser(argparse.ArgumentParser):
    def error(self, message):
        # argparse normally echoes unknown arguments, possibly including a secret
        # pasted by mistake. Never print argument values in our usage errors.
        self.print_usage(sys.stderr)
        self.exit(2, "参数有误。请参考 --help；Device Secret 只能在隐藏提示中输入。\n")


def command(region, epoch, device, secret):
    """Build one CC1 frame, never print it. Secret octets are not put on UART."""
    if region not in REGIONS:
        raise OperatorError("区域无效。")
    if not isinstance(epoch, int) or not 1_000_000_000 <= epoch <= 4_294_967_295:
        raise OperatorError("电脑时钟无效，请先同步时间。")
    if not DEVICE.fullmatch(device):
        raise OperatorError("Device ID 必须是 8–32 位英文字母或数字。")
    if not SECRET.fullmatch(secret):
        raise OperatorError("Device Secret 为空或含空格/控制字符，请从平台重新复制。")
    data = f"deviceId={device},timestamp={epoch},secureMode=1,accessType=1".encode("ascii")
    proof = hmac.new(secret.encode("ascii"), data, hashlib.sha256).hexdigest()
    return f"CC1 {REGIONS.index(region)} {epoch} {device} {proof}\r\n".encode("ascii")


def prompt_secret():
    try:
        with warnings.catch_warnings():
            warnings.simplefilter("error", getpass.GetPassWarning)
            return getpass.getpass("Device Secret（输入时不显示）: ")
    except (getpass.GetPassWarning, EOFError, OSError):
        raise OperatorError("当前窗口不支持隐藏输入。请直接在 PowerShell 或系统终端运行。") from None


def serial_module():
    try:
        import serial  # pyserial; tests do not import it or open serial devices.
        if not hasattr(serial, "Serial"):
            raise ImportError
        return serial
    except ImportError:
        raise OperatorError("缺少 pyserial。请在本机运行 python -m pip install pyserial。") from None


def open_port(serial, port):
    """Explicit port, no flow-control or intentional DTR/RTS reset pulse."""
    if not PORT.fullmatch(port):
        raise OperatorError("请明确指定 COM 端口（如 COM8）或 /dev/ttyUSB…、/dev/ttyACM… 端口。")
    uart = serial.Serial(port=None, baudrate=115200, bytesize=8, parity="N", stopbits=1,
                         timeout=0.3, write_timeout=3, xonxoff=False, rtscts=False, dsrdtr=False)
    uart.dtr = False
    uart.rts = False
    uart.port = port.upper() if port.lower().startswith("com") else port
    uart.open()
    return uart


def write_frame(uart, frame):
    if uart.write(frame) != len(frame):
        raise OperatorError("串口只写入了部分数据，未确认配置。")


def main(argv=None):
    p = RedactingParser(description="仅向 STM32 的 USB 串口写入一条临时涂鸦登录配置。")
    p.add_argument("--port", required=True, help="STM32 的 USB 串口，例如 COM8；不是模组的 AT 口")
    p.add_argument("--region", required=True, choices=REGIONS, help="涂鸦设备所在数据中心")
    p.add_argument("--device-id", required=True, help="Device ID（不是 Product ID）")
    args = p.parse_args(argv)
    try:
        if not PORT.fullmatch(args.port):
            raise OperatorError("请明确指定 STM32 的 COM 或 USB 串口。")
        if not DEVICE.fullmatch(args.device_id):
            raise OperatorError("Device ID 必须是 8–32 位英文字母或数字。")
        serial = serial_module()
        secret = prompt_secret()
        try:
            frame = command(args.region, int(time.time()), args.device_id, secret)
        finally:
            del secret
        try:
            with open_port(serial, args.port) as uart:
                write_frame(uart, frame)
        finally:
            del frame
    except OperatorError as exc:
        print(str(exc), file=sys.stderr)
        return 1
    except (OSError, ValueError):
        print("串口打开或写入失败。关闭占用该端口的软件，再核对端口号。", file=sys.stderr)
        return 1
    except KeyboardInterrupt:
        print("\n已取消，未确认配置。", file=sys.stderr)
        return 130
    print("已向 STM32 串口写入配置，尚不代表设备上云。请查看板端 cell_state。")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

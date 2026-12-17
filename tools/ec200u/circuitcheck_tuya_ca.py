#!/usr/bin/env python3
"""Verify or explicitly install the fixed public Tuya CA on an EC200U native AT port.

Quectel EC200U&EG91xU FILE Application Note V1.4, sections 2.3.2/4/5 & 4.
No arbitrary AT input, overwrite, deletion, modem reset, or remote access.
"""
import argparse
import base64
from hashlib import sha256
from pathlib import Path
import re
import sys
import time

from circuitcheck_tuya_config import OperatorError, open_port, serial_module, write_frame

TARGET = b"UFS:cc-tuya-g2.pem"
PEM = Path(__file__).with_name("cc-tuya-g2.pem")
PIN = "45140b3247eb9cc8c5b4f0d7b53091f73292089e6e5a63e2749dd3aca9198eda"
MAX_CERT = 4096
FILE_LINE = re.compile(rb'\+QFLST:\s*"([^"]+)"\s*,\s*([0-9]{1,8})')


def pinned(pem):
    if not 0 < len(pem) <= MAX_CERT:
        return False
    match = re.fullmatch(rb"\s*-----BEGIN CERTIFICATE-----\r?\n([A-Za-z0-9+/=\r\n]+)"
                         rb"-----END CERTIFICATE-----\s*", pem)
    if not match:
        return False
    try:
        der = base64.b64decode(b"".join(match[1].splitlines()), validate=True)
    except ValueError:
        return False
    return sha256(der).hexdigest() == PIN


class AT:
    def __init__(self, uart):
        self.uart = uart
        self.buffer = bytearray()

    def send(self, command):
        write_frame(self.uart, command + b"\r")

    def lines(self, timeout):
        """Bounded response parser retaining payload bytes after CONNECT."""
        end = time.monotonic() + timeout
        while time.monotonic() < end:
            try:
                pos = self.buffer.index(b"\n")
            except ValueError:
                if len(self.buffer) > 1024:
                    raise OperatorError("模组状态行超长，已停止。")
                self.buffer += self.uart.read(max(1, min(self.uart.in_waiting, 1024)))
            else:
                line = bytes(self.buffer[:pos]).strip()
                del self.buffer[:pos+1]
                if line:
                    yield line
        raise OperatorError("模组 AT 应答超时，未完成证书验证。")

    def exact(self, size, timeout=5):
        end = time.monotonic() + timeout
        while len(self.buffer) < size and time.monotonic() < end:
            self.buffer += self.uart.read(size - len(self.buffer))
        if len(self.buffer) < size:
            raise OperatorError("证书读回不完整，停止。")
        data = bytes(self.buffer[:size])
        del self.buffer[:size]
        return data

    def identify(self):
        self.send(b"ATI")
        manufacturer = model = False
        for line in self.lines(3):
            if line == b"Quectel":
                manufacturer = True
            elif re.fullmatch(rb"EC200U(?:[-_][A-Z0-9_-]+)?", line.upper()):
                model = True
            elif line == b"OK":
                if manufacturer and model:
                    return
                raise OperatorError("端口未确认是 Quectel EC200U 原生 AT 口；不会写入。")
            elif line.startswith((b"ERROR", b"+CME ERROR")):
                raise OperatorError("端口无法确认是 EC200U；不会写入。")

    def file_size(self):
        # Listing the whole UFS cleanly distinguishes missing from a generic
        # ERROR on devices with numeric CME reporting disabled.
        self.send(b'AT+QFLST="UFS:*"')
        size = None
        for line in self.lines(3):
            match = FILE_LINE.fullmatch(line)
            if match:
                name = match[1].lower()
                if name in (TARGET.lower(), TARGET[4:]):
                    if size is not None:
                        raise OperatorError("证书文件查询结果不明确，不会写入。")
                    size = int(match[2])
            elif line == b"OK":
                return size
            elif line.startswith((b"ERROR", b"+CME ERROR", b"+QFLST:")):
                raise OperatorError("证书文件状态无法确认，不会写入。")

    def connect(self, command, operation):
        self.send(command)
        for line in self.lines(4):
            if line == b"CONNECT":
                return
            if line.startswith((b"ERROR", b"+CME ERROR", b"OK")):
                raise OperatorError(f"模组拒绝{operation}；未删除或覆盖文件。")

    def finish(self, label, size):
        pattern = re.compile(rb"\+" + label + rb":\s*([0-9]{1,8})\s*,\s*(?:0[xX])?[0-9A-Fa-f]{1,8}")
        count = None
        for line in self.lines(12):
            match = pattern.fullmatch(line)
            if match:
                count = int(match[1])
            elif line == b"OK":
                if count != size:
                    raise OperatorError("模组回报的证书长度不一致。")
                return
            elif line.startswith((b"ERROR", b"+CME ERROR")):
                raise OperatorError("模组证书传输失败。")

    def readback(self, size):
        if not 0 < size <= MAX_CERT:
            raise OperatorError("同名证书文件长度异常，不会覆盖或删除。")
        self.connect(b'AT+QFDWL="' + TARGET + b'"', "读取证书")
        data = self.exact(size)
        self.finish(b"QFDWL", size)
        if not pinned(data):
            raise OperatorError("同名证书的 SHA-256 不符，不会覆盖或删除。")

    def upload(self, pem):
        size = str(len(pem)).encode("ascii")
        self.connect(b'AT+QFUPL="' + TARGET + b'",' + size + b",10,0", "新建证书")
        write_frame(self.uart, pem)  # exact bytes, no newline or Ctrl-Z appended
        self.finish(b"QFUPL", len(pem))


def prepare(uart, pem, install=False):
    """Return 'present', 'missing' or 'installed'; never replace existing bytes."""
    if not pinned(pem):
        raise OperatorError("随包证书的 SHA-256 不符，不会写入。")
    at = AT(uart)
    at.identify()
    size = at.file_size()
    if size is not None:
        at.readback(size)
        return "present"
    if not install:
        return "missing"
    at.upload(pem)
    size = at.file_size()
    if size != len(pem):
        raise OperatorError("写入后证书大小校验失败；未执行清理或覆盖。")
    at.readback(size)
    return "installed"


def main(argv=None):
    p = argparse.ArgumentParser(description="只核验或安装随包指定的公共 Tuya 根证书。")
    p.add_argument("--port", required=True, help="EC200U 原生 USB 的 AT 串口，不是 STM32 串口")
    p.add_argument("--install", action="store_true", help="仅在不存在时新建证书并校验读回")
    args = p.parse_args(argv)
    try:
        pem = PEM.read_bytes()
        if not pinned(pem):
            raise OperatorError("随包证书的 SHA-256 不符，不会写入。")
        with open_port(serial_module(), args.port) as uart:
            result = prepare(uart, pem, args.install)
    except OperatorError as exc:
        print(str(exc), file=sys.stderr)
        return 1
    except (OSError, ValueError):
        print("无法读取随包证书，或无法打开/操作指定的 EC200U AT 口。", file=sys.stderr)
        return 1
    except KeyboardInterrupt:
        print("\n已停止。若刚开始上传，请先重新运行只读核验；工具不会覆盖。", file=sys.stderr)
        return 130
    if result == "missing":
        print("没有找到指定证书，未写入。明确选择 --install 才会写入。")
        return 2
    print("公共根证书已读回，SHA-256 一致。这个结果不代表设备已上云。")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

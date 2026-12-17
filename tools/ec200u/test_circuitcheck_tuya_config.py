"""No serial dependency, internet calls or hardware; only program fixtures."""
from contextlib import redirect_stderr, redirect_stdout
import getpass
from io import StringIO
import re
from types import SimpleNamespace
from unittest import TestCase, mock
import warnings

import circuitcheck_tuya_config as cli

# Public synthetic example directly from the Tuya MQTT Standard Protocol.
DEVICE = "6c828cba434ff40c074wF2"
EPOCH = 1607635284
KEY = "ffad8eb66ae8c717"
DIGEST = "9088f1608df4744e2a933ff905ffdde58dc7213510f25ad786a89896a5ea1104"


class FakeUART:
    def __init__(self, **options):
        self.options = options
        self.writes = []
        self.closed = False
        self.res = None
        self.opened = False

    def open(self):
        self.opened = True

    def write(self, data):
        assert self.opened and not self.closed
        self.writes.append(bytes(data))
        return len(data) if self.res is None else self.res

    def __enter__(self):
        return self

    def __exit__(self, *err):
        self.closed = True


class ConfigTests(TestCase):
    def test_public_tuya_hmac_vector_and_region_indices(self):
        self.assertEqual(len(DIGEST), 64)
        for index, region in enumerate(("cn", "eu-central", "us-west", "us-east", "eu-west", "in", "sg")):
            frame = cli.command(region, EPOCH, DEVICE, KEY)
            self.assertEqual(frame, f"CC1 {index} {EPOCH} {DEVICE} {DIGEST}\r\n".encode("ascii"))
            self.assertNotIn(KEY.encode(), frame)

    def test_validation(self):
        for args in (
            ("bogus", EPOCH, DEVICE, KEY), ("cn", -1, DEVICE, KEY),
            ("cn", 4294967296, DEVICE, KEY), ("cn", EPOCH, DEVICE+"\r", KEY),
            ("cn", EPOCH, "𝟡"+DEVICE, KEY), ("cn", EPOCH, DEVICE, KEY+"\n"),
            ("cn", EPOCH, DEVICE, "")
        ):
            with self.subTest(args=args[:3]), self.assertRaises(cli.OperatorError):
                cli.command(*args)

    def assert_main(self, uart, expected_status=0, port="cOm8"):
        out, err = StringIO(), StringIO()
        module = SimpleNamespace(Serial=lambda **kw: uart)
        with mock.patch.object(cli, "serial_module", return_value=module), \
             mock.patch.object(cli, "prompt_secret", return_value=KEY) as prompt, \
             mock.patch.object(cli.time, "time", return_value=EPOCH), \
             redirect_stdout(out), redirect_stderr(err):
            status = cli.main(["--port", port, "--region", "cn", "--device-id", DEVICE])
        self.assertEqual(status, expected_status)
        combined = out.getvalue() + err.getvalue()
        self.assertNotIn(KEY, combined)
        self.assertNotIn(DIGEST, combined)
        if uart.opened:
            prompt.assert_called_once_with()
            self.assertTrue(uart.closed)
        return out.getvalue(), err.getvalue()

    def test_usb_login_write_never_claims_cloud_link(self):
        uart = FakeUART()
        out, _ = self.assert_main(uart)
        self.assertEqual(uart.port, "COM8")
        self.assertFalse(uart.rts or uart.dtr)
        self.assertIn("尚不代表设备上云", out)
        self.assertEqual(uart.writes, [f"CC1 0 {EPOCH} {DEVICE} {DIGEST}\r\n".encode()])

    def test_explicit_serial_only(self):
        uart = FakeUART()
        self.assert_main(uart, 1, "/dev/stdout")
        self.assertFalse(uart.opened)
        self.assertEqual(uart.writes, [])

    def test_short_write(self):
        uart = FakeUART()
        uart.res = 4
        _, err = self.assert_main(uart, 1)
        self.assertIn("部分", err)

    def test_hidden_prompt_refuses_fallback_echo(self):
        def noisy_fallback(*args):
            warnings.warn("would echo", getpass.GetPassWarning)
            self.fail("getpass must stop before it reads an echoed password")
        with mock.patch.object(cli.getpass, "getpass", side_effect=noisy_fallback), \
             self.assertRaisesRegex(cli.OperatorError, "隐藏输入"):
            cli.prompt_secret()

    def test_usage_does_not_echo_accidentally_pasted_secret(self):
        out, err = StringIO(), StringIO()
        with redirect_stdout(out), redirect_stderr(err), self.assertRaises(SystemExit) as e:
            cli.main(["--port", "COM8", "--region", "cn", "--device-id", DEVICE, "--secret", KEY])
        self.assertEqual(e.exception.code, 2)
        self.assertNotIn(KEY, out.getvalue()+err.getvalue())

    def test_serial_options(self):
        fake = SimpleNamespace(Serial=FakeUART)
        uart = cli.open_port(fake, "COM14")
        self.assertEqual(uart.options, dict(port=None, baudrate=115200, bytesize=8,
                                            parity="N", stopbits=1, timeout=0.3,
                                            write_timeout=3, xonxoff=False,
                                            rtscts=False, dsrdtr=False))
        self.assertTrue(re.fullmatch(r"COM\d+", uart.port))

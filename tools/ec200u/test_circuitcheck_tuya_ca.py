"""Fake native AT channel only; no module was accessed or modified."""
from unittest import TestCase
import circuitcheck_tuya_ca as ca
from circuitcheck_tuya_config import OperatorError

PEM = ca.PEM.read_bytes()


class FakeAT:
    def __init__(self, flash=None, identity=b"Quectel\r\nEC200U-CN\r\nRevision: TEST ONLY"):
        self.pending = bytearray()
        self.data = []
        self.flash = flash
        self.identity = identity
        self.write_expected = None
        self.corrupt_read = False
        self.error_list = False
        self.error_on_create = False

    @property
    def in_waiting(self):
        return len(self.pending)

    def read(self, size):
        n = min(size, 97)
        data = bytes(self.pending[:n])
        del self.pending[:n]
        return data

    def write(self, payload):
        self.data.append(bytes(payload))
        if self.write_expected:
            assert self.flash is None
            assert len(payload) == self.write_expected
            self.flash = bytes(payload)
            self.pending += b"\r\n+QFUPL: %d,fa01\r\n\r\nOK\r\n" % len(payload)
            self.write_expected = None
        elif payload == b"ATI\r":
            self.pending += b"ATI\r\n\r\n" + self.identity + b"\r\n\r\nOK\r\n"
        elif payload == b'AT+QFLST="UFS:*"\r':
            if self.error_list:
                self.pending += b"\r\nERROR\r\n"
            else:
                self.pending += b'\r\n+QFLST: "UFS:other.dat",42\r\n'
                if self.flash is not None:
                    self.pending += b'+QFLST: "' + ca.TARGET + b'",%d\r\n' % len(self.flash)
                self.pending += b"\r\nOK\r\n"
        elif payload.startswith(b'AT+QFUPL="' + ca.TARGET + b'",'):
            if self.flash is not None or self.error_on_create:
                self.pending += b"\r\n+CME ERROR: 407\r\n"
            else:
                self.write_expected = int(payload.split(b",")[1])
                self.pending += b"\r\nCONNECT\r\n"
        elif payload == b'AT+QFDWL="' + ca.TARGET + b'"\r':
            read = self.flash if not self.corrupt_read else self.flash.replace(b"MI", b"XI", 1)
            self.pending += b"\r\nCONNECT\r\n" + read
            self.pending += b"\r\n+QFDWL: %d,FA01\r\n\r\nOK\r\n" % len(read)
        else:
            raise AssertionError("Unexpected command, especially no QFDEL/other writes allowed")
        return len(payload)


class CertificateTests(TestCase):
    def test_fixed_public_der_pin_and_strict_single_certificate(self):
        self.assertTrue(ca.pinned(PEM))
        self.assertTrue(ca.pinned(PEM.replace(b"\n", b"\r\n")))
        self.assertFalse(ca.pinned(PEM.replace(b"MI", b"XI", 1)))
        self.assertFalse(ca.pinned(PEM + PEM))

    def test_verify_only_missing_is_nonmutating(self):
        uart = FakeAT()
        self.assertEqual(ca.prepare(uart, PEM), "missing")
        self.assertEqual(uart.data, [b"ATI\r", b'AT+QFLST="UFS:*"\r'])
        self.assertIsNone(uart.flash)

    def test_explicit_install_verifies_length_and_readback(self):
        uart = FakeAT()
        self.assertEqual(ca.prepare(uart, PEM, install=True), "installed")
        self.assertEqual(uart.flash, PEM)
        self.assertEqual(uart.data[3], PEM)
        self.assertTrue(uart.data[-1].startswith(b"AT+QFDWL"))
        self.assertTrue(any(command.startswith(b"AT+QFUPL") for command in uart.data))

    def test_does_not_upload_existing_or_damaged_existing_file(self):
        for flash in (PEM, PEM.replace(b"MI", b"XI", 1)):
            uart = FakeAT(flash=flash)
            if flash == PEM:
                self.assertEqual(ca.prepare(uart, PEM, install=True), "present")
            else:
                with self.assertRaisesRegex(OperatorError, "SHA-256"):
                    ca.prepare(uart, PEM, install=True)
            self.assertEqual(len(uart.data), 3)
            self.assertEqual(uart.flash, flash)
            self.assertTrue(uart.data[-1].startswith(b"AT+QFDWL"))

    def test_readback_mismatch_and_file_already_exists_error_never_overwrite(self):
        uart = FakeAT()
        uart.corrupt_read = True
        with self.assertRaisesRegex(OperatorError, "SHA-256"):
            ca.prepare(uart, PEM, install=True)
        uart = FakeAT()
        uart.error_on_create = True
        with self.assertRaisesRegex(OperatorError, "拒绝"):
            ca.prepare(uart, PEM, install=True)
        self.assertNotIn(PEM, uart.data)

    def test_identity_failure_or_ambiguous_list_fails_before_write(self):
        uart = FakeAT(identity=b"Quectel\r\nUNKNOWN")
        with self.assertRaisesRegex(OperatorError, "未确认"):
            ca.prepare(uart, PEM, install=True)
        self.assertEqual(uart.data, [b"ATI\r"])
        uart = FakeAT()
        uart.error_list = True
        with self.assertRaisesRegex(OperatorError, "无法确认"):
            ca.prepare(uart, PEM, install=True)
        self.assertEqual(len(uart.data), 2)

    def test_bundled_certificate_checked_before_any_serial_bytes(self):
        uart = FakeAT()
        with self.assertRaisesRegex(OperatorError, "随包"):
            ca.prepare(uart, PEM + b"garbage", install=True)
        self.assertEqual(uart.data, [])

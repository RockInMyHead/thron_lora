import importlib.util
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location("bridge", ROOT / "usb_tcp_bridge.py")
bridge = importlib.util.module_from_spec(spec)
spec.loader.exec_module(bridge)


class FramingTests(unittest.TestCase):
    def test_every_byte_and_fragmentation(self):
        payload = bytes(range(128))
        payload2 = bytes(range(128, 256))
        d = bridge.Decoder()
        result = []
        for b in b"ESP-ROM boot text\r\n" + bridge.encode(2, payload) + bridge.encode(1, payload2):
            result += list(d.feed(bytes([b])))
        self.assertEqual(result, [(2, payload), (1, payload2)])

    def test_bad_crc_recovery(self):
        data = bytearray(bridge.encode(1, b"TEST123"))
        data[3] ^= 1
        d = bridge.Decoder()
        self.assertEqual(list(d.feed(data + bridge.encode(4))), [(4, b"")])

    def test_overflow_recovery(self):
        d = bridge.Decoder()
        self.assertEqual(list(d.feed(b"\x7e" + b"X" * 10000 + bridge.encode(5))), [(5, b"")])

    def test_no_truncated_escape_frame(self):
        d = bridge.Decoder()
        self.assertEqual(list(d.feed(b"\x7e\x04\x7d\x7e" + bridge.encode(3))), [(3, b"")])

    def test_reject_long_payload(self):
        with self.assertRaises(ValueError):
            bridge.encode(1, b"X" * 129)


if __name__ == "__main__":
    unittest.main()

"""Exercise the actual PC bridge against a pseudo-serial LAST and a TCP server."""
import importlib.util
import os
from pathlib import Path
import pty
import select
import socket
import subprocess
import sys
import threading
import time
import unittest

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location("bridge_integration", ROOT / "usb_tcp_bridge.py")
bridge = importlib.util.module_from_spec(spec)
spec.loader.exec_module(bridge)


@unittest.skipIf(sys.platform == "win32", "PTY test needs POSIX")
class CarrierIntegration(unittest.TestCase):
    def test_bidirectional_raw_tcp_and_disconnect(self):
        greeting = b"\xff\xfd\x18\x1b[2J" + "Привет".encode("cp1251")
        request = bytes(range(128))
        server = socket.socket()
        server.bind(("127.0.0.1", 0))
        server.listen(1)
        received = bytearray()
        done = threading.Event()
        server_error = []

        def serve():
            try:
                server.settimeout(8)
                conn, _ = server.accept()
                with conn:
                    conn.settimeout(8)
                    conn.sendall(greeting)
                    while len(received) < len(request):
                        data = conn.recv(128)
                        if not data:
                            break
                        received.extend(data)
                    conn.sendall(bytes(received))
                    done.wait(5)
            except Exception as exc:
                server_error.append(exc)

        master, slave = pty.openpty()
        port = os.ttyname(slave)
        thread = threading.Thread(target=serve, daemon=True)
        thread.start()
        proc = subprocess.Popen(
            [sys.executable, "-B", "-u", str(ROOT / "usb_tcp_bridge.py"), "--serial", port,
             "--host", "127.0.0.1", "--port", str(server.getsockname()[1])],
            stdout=subprocess.PIPE, stderr=subprocess.PIPE,
        )
        decoder = bridge.Decoder()
        responses = []
        returned = bytearray()
        sent_request = False
        try:
            # Wait until pyserial has opened and configured the PTY.
            readable, _, _ = select.select([proc.stdout], [], [], 8)
            self.assertTrue(readable, "Bridge did not start")
            self.assertIn(b"USB carrier ready", proc.stdout.readline())
            os.write(master, b"ESP-ROM\r\n" + bridge.encode(3))
            deadline = time.monotonic() + 8
            while time.monotonic() < deadline:
                readable, _, _ = select.select([master], [], [], 0.1)
                if readable:
                    for kind, payload in decoder.feed(os.read(master, 4096)):
                        responses.append(kind)
                        if kind == 2:
                            returned.extend(payload)
                            os.write(master, bridge.encode(6))
                if 4 in responses and not sent_request:
                    os.write(master, bridge.encode(1, request))
                    sent_request = True
                if returned == greeting + request and 7 in responses:
                    break
            self.assertEqual(bytes(received), request)
            self.assertEqual(bytes(returned), greeting + request)
            self.assertIn(7, responses)
            done.set()  # EOF must stop the bridge instead of silently reconnecting.
            stdout, stderr = proc.communicate(timeout=8)
            self.assertEqual(proc.returncode, 1)
            self.assertIn(b"WMS closed the connection", stderr)
            self.assertFalse(server_error)
        finally:
            done.set()
            if proc.poll() is None:
                proc.terminate()
                proc.communicate(timeout=3)
            os.close(master)
            os.close(slave)
            server.close()
            thread.join(timeout=1)


if __name__ == "__main__":
    unittest.main()

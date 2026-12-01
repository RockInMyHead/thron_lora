import importlib.util
from pathlib import Path
import socket
import unittest
ROOT=Path(__file__).resolve().parents[1]
spec=importlib.util.spec_from_file_location('source_bridge',ROOT/'usb_tcp_bridge.py')
bridge=importlib.util.module_from_spec(spec);spec.loader.exec_module(bridge)
class SourceIPTests(unittest.TestCase):
 def test_explicit_source_is_observed_by_server(self):
  with socket.socket() as server:
   server.bind(('127.0.0.1',0));server.listen(1);server.settimeout(2)
   with bridge.open_wms('127.0.0.1',server.getsockname()[1],'127.0.0.1') as client:
    conn,addr=server.accept()
    with conn:self.assertEqual(addr[0],'127.0.0.1');self.assertEqual(client.getsockname()[0],'127.0.0.1')
 def test_invalid_source_rejected(self):
  with self.assertRaises(ValueError):bridge.open_wms('127.0.0.1',23,'invalid')
 def test_cp1251_and_vt100_are_not_transcoded(self):
  payload=b'\x1b[2J\x1b[H'+ 'ПРИВЕТ'.encode('cp1251')
  self.assertEqual(list(bridge.Decoder().feed(bridge.encode(1,payload))),[(1,payload)])
if __name__=='__main__':unittest.main()

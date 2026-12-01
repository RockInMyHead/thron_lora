import asyncio,unittest
from forwarder import bridge
class Tests(unittest.IsolatedAsyncioTestCase):
 async def test_binary_and_half_close(self):
  async def upstream(r,w):
   while True:
    b=await r.read(4096)
    if not b:break
    w.write(b);await w.drain()
   w.write(b'FINAL');await w.drain();w.close();await w.wait_closed()
  target=await asyncio.start_server(upstream,'127.0.0.1',0)
  proxy=await asyncio.start_server(lambda r,w:bridge(r,w,'127.0.0.1',target.sockets[0].getsockname()[1],{'127.0.0.1'}),'127.0.0.1',0)
  try:
   r,w=await asyncio.open_connection('127.0.0.1',proxy.sockets[0].getsockname()[1]);data=bytes(range(256))*1024
   w.write(data);await w.drain();w.write_eof()
   reply=await asyncio.wait_for(r.read(),5);self.assertEqual(reply,data+b'FINAL');w.close();await w.wait_closed()
  finally:proxy.close();target.close();await proxy.wait_closed();await target.wait_closed()
 async def test_reject_peer(self):
  proxy=await asyncio.start_server(lambda r,w:bridge(r,w,'127.0.0.1',1,set()),'127.0.0.1',0)
  try:
   r,w=await asyncio.open_connection('127.0.0.1',proxy.sockets[0].getsockname()[1]);self.assertEqual(await asyncio.wait_for(r.read(),2),b'');w.close();await w.wait_closed()
  finally:proxy.close();await proxy.wait_closed()
if __name__=='__main__':unittest.main()

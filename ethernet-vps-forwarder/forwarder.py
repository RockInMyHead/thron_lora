"""Bounded transparent TCP forwarder. No Telnet parsing or reconnect/replay."""
import argparse,asyncio,logging
log=logging.getLogger('ethernet-vps')
async def bridge(reader,writer,host,port,allowed):
 peer=writer.get_extra_info('peername');up=None;tasks=[];counts=[0,0]
 try:
  if peer[0] not in allowed:
   log.warning('REJECT peer=%s',peer);return
  log.info('ACCEPT peer=%s',peer)
  remote,up=await asyncio.wait_for(asyncio.open_connection(host,port,limit=32768),10)
  log.info('VPS CONNECTED endpoint=%s:%s peer=%s',host,port,peer)
  async def pipe(src,dst,index):
   while True:
    data=await src.read(32768)
    if not data:
     if dst.can_write_eof():dst.write_eof();await dst.drain()
     return
    dst.write(data);await dst.drain();counts[index]+=len(data)
    log.info('TRANSFER peer=%s direction=%s bytes=%s total=%s',peer,'LAST->VPS' if index==0 else 'VPS->LAST',len(data),counts[index])
  tasks=[asyncio.create_task(pipe(reader,up,0)),asyncio.create_task(pipe(remote,writer,1))]
  done,pending=await asyncio.wait(tasks,return_when=asyncio.FIRST_EXCEPTION)
  for t in done:
   if t.exception():raise t.exception()
 except Exception as exc:log.warning('SESSION ERROR peer=%s error=%r',peer,exc)
 finally:
  for t in tasks:
   if not t.done():t.cancel()
  if tasks:await asyncio.gather(*tasks,return_exceptions=True)
  for w in (writer,up):
   if w is not None:
    w.close()
    try:await w.wait_closed()
    except Exception:pass
  log.info('CLOSED peer=%s sent=%s received=%s',peer,*counts)
async def main(a):
 server=await asyncio.start_server(lambda r,w:bridge(r,w,a.target_host,a.target_port,set(a.allow)),a.listen,a.port,limit=32768)
 log.info('LISTEN %s:%s -> %s:%s',a.listen,a.port,a.target_host,a.target_port)
 async with server:await server.serve_forever()
if __name__=='__main__':
 p=argparse.ArgumentParser();p.add_argument('--listen',required=True);p.add_argument('--port',type=int,default=2323);p.add_argument('--target-host',required=True);p.add_argument('--target-port',type=int,default=23);p.add_argument('--allow',action='append',required=True);p.add_argument('--log',required=True);a=p.parse_args()
 logging.basicConfig(level=logging.INFO,format='%(asctime)s %(message)s',handlers=[logging.StreamHandler(),logging.FileHandler(a.log)])
 try:asyncio.run(main(a))
 except KeyboardInterrupt:pass

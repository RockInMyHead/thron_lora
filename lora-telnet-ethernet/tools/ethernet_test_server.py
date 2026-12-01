"""Direct-cable Telnet acceptance fixture, not a warehouse WMS."""
import argparse, socket, time
from pathlib import Path
p=argparse.ArgumentParser();p.add_argument('--host',default='169.254.5.117');p.add_argument('--port',type=int,default=2323);a=p.parse_args()
log=Path(__file__).resolve().parents[1]/'ethernet-session.log'
def note(t):
 line=time.strftime('%Y-%m-%d %H:%M:%S')+' '+t
 print(line,flush=True)
 with log.open('a') as f:f.write(line+'\n')
with socket.socket() as srv:
 srv.setsockopt(socket.SOL_SOCKET,socket.SO_REUSEADDR,1);srv.bind((a.host,a.port));srv.listen(1)
 note(f'LISTEN {a.host}:{a.port} TEST SERVER ONLY')
 c,addr=srv.accept()
 with c:
  note(f'CONNECTED {addr}');c.settimeout(1)
  c.sendall(bytes([255,251,1,255,251,3,255,253,3,255,253,31,255,253,24]))
  text='\x1b[2J\x1b[HETHERNET TELNET TEST\r\nПРИВЕТ 12345\r\nВведите TEST123 и нажмите Enter:\r\n'
  c.sendall(text.encode('cp1251'));note('SENT CP1251 welcome and IAC negotiations')
  state='text';cmd=0;sub=bytearray();line=bytearray();cr=False
  while True:
   try:b=c.recv(1024)
   except socket.timeout:continue
   if not b:note('DISCONNECTED');break
   note('RX hex='+b.hex())
   for v in b:
    if state=='iac':
     if v in (251,252,253,254):cmd=v;state='option'
     elif v==250:sub.clear();state='sub'
     else:state='text'
    elif state=='option':
     note(f'IAC cmd={cmd} opt={v}')
     if cmd==251 and v==24:c.sendall(bytes([255,250,24,1,255,240]))
     state='text'
    elif state=='sub':
     if v==255:state='subiac'
     elif len(sub)<128:sub.append(v)
    elif state=='subiac':
     if v==240:note('SUB hex='+sub.hex());state='text'
     else:state='sub'
    elif v==255:state='iac'
    elif v in (10,0) and cr:cr=False
    elif v in (13,10):
     msg=bytes(line);line.clear();cr=v==13;note('INPUT '+repr(msg.decode('cp1251','replace')))
     reply='\r\nПОЛУЧЕНО: '+msg.decode('cp1251','replace')+'\r\nПРИВЕТ 12345\r\n'
     c.sendall(reply.encode('cp1251').replace(b'\xff',b'\xff\xff'))
    else:
     cr=False
     if len(line)<512:line.append(v)

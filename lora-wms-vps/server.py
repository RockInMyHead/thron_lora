"""Standalone VPS WMS simulator, not customer warehouse software."""
import argparse, socket, sqlite3, time
from pathlib import Path
p=argparse.ArgumentParser();p.add_argument('--host',default='169.254.5.117');p.add_argument('--port',type=int,default=23);p.add_argument('--allow-source',action='append',required=True);a=p.parse_args()
log=Path(__file__).resolve().parent/'session.log'
def note(t):
 line=time.strftime('%Y-%m-%d %H:%M:%S')+' '+t
 print(line,flush=True)
 with log.open('a') as f:f.write(line+'\n')
MENU = "1. Приёмка товара (1057)\r\n2. Статус документа 1057\r\n"
PRODUCT = "4601234567893"
CELL = "A-01-03"

class Receiving:
    def __init__(self, path):
        self.db = sqlite3.connect(path)
        self.db.execute("""CREATE TABLE IF NOT EXISTS receipts (
            document INTEGER PRIMARY KEY, barcode TEXT NOT NULL,
            quantity INTEGER NOT NULL, cell TEXT NOT NULL
        )""")
        self.stage = "menu"
        self.quantity = 0

    def receipt(self):
        row = self.db.execute(
            "SELECT quantity, cell FROM receipts WHERE document = 1057"
        ).fetchone()
        if row:
            return f"Принято. Документ 1057, количество {row[0]}, ячейка {row[1]}."
        return "Документ 1057 ожидает приёмки."

    def handle(self, value):
        value = value.strip().upper()
        if value == "PING":
            return "PONG"
        if value == "0":
            self.stage = "menu"
            return MENU
        if self.stage == "menu":
            if value == "2":
                return self.receipt()
            if value == "1":
                if self.receipt().startswith("Принято"):
                    return self.receipt()
                self.stage = "product"
                return "Документ 1057. Отсканируйте штрихкод товара."
            return MENU
        if self.stage == "product":
            if value != PRODUCT:
                return "Товар не найден. Повторите ввод штрихкода."
            self.stage = "quantity"
            return "Перчатки рабочие. Введите количество от 1 до 9999."
        if self.stage == "quantity":
            if not (value.isascii() and value.isdecimal() and 1 <= int(value) <= 9999):
                return "Введите количество от 1 до 9999."
            self.quantity = int(value)
            self.stage = "cell"
            return "Отсканируйте ячейку хранения."
        if self.stage == "cell":
            if value != CELL:
                return "Ячейка не найдена. Повторите ввод."
            self.stage = "confirm"
            return (f"Перчатки рабочие, {self.quantity} шт., ячейка {CELL}.\r\n"
                    "OK — подтвердить. 0 — отменить.")
        if value != "OK":
            return "Введите OK для подтверждения или 0 для отмены."
        with self.db:
            self.db.execute(
                "INSERT INTO receipts VALUES (1057, ?, ?, ?) ON CONFLICT(document) DO NOTHING",
                (PRODUCT, self.quantity, CELL),
            )
        return self.receipt()

with socket.socket() as srv:
 srv.setsockopt(socket.SOL_SOCKET,socket.SO_REUSEADDR,1);srv.bind((a.host,a.port));srv.listen(1)
 note(f'LISTEN {a.host}:{a.port} TEST SERVER ONLY')
 c,addr=srv.accept()
 with c:
  note(f'CONNECTED {addr}')
  if addr[0] not in a.allow_source:
   note('REJECT source not allowed');raise SystemExit(0)
  receiving = Receiving(log.with_name('receipts.sqlite3'))
  c.settimeout(1)
  c.sendall(bytes([255,251,1,255,251,3,255,253,3,255,253,31,255,253,24]))
  text='\x1b[2J\x1b[HWMS VPS TEST SERVER\r\nПРИВЕТ 12345\r\n'+MENU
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
     if msg.strip().isdigit():reply+='ОПЕРАТОР: '+msg.decode('cp1251')+'\r\nТестовая сессия на удалённой ВМ активна.\r\n'
     if msg.strip().upper()==b'PING':reply+='PONG\r\n'
     if msg.strip().upper() != b'TEST123':
      reply = '\r\n' + receiving.handle(msg.decode('cp1251','replace')) + '\r\n'
     c.sendall(reply.encode('cp1251').replace(b'\xff',b'\xff\xff'))
    else:
     cr=False
     if len(line)<512:line.append(v)

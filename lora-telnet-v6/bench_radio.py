#!/usr/bin/env python3
"""Synthetic bench: USB INPUT -> real LoRa relay -> LAST -> local Telnet server.
Requires input_bench on INPUT; normal relay and concentrator_usb on other boards.
No UART/MAX3232/Thor or production WMS is exercised by this test.
"""
import argparse
import hashlib
import json
from pathlib import Path
import re
import socket
import subprocess
import sys
import threading
import time
import traceback

import serial
from usb_tcp_bridge import Decoder, encode


def open_port(name):
    p = serial.Serial(port=None, baudrate=115200, timeout=.02, write_timeout=3)
    p.dtr = False
    p.rts = False
    p.port = name
    p.open()
    return p


class Input:
    def __init__(self, port, trace):
        self.port = open_port(port)
        self.trace = open(trace, 'wb')
        self.decoder = Decoder()
        self.lock = threading.Lock()
        self.condition = threading.Condition()
        self.ack = threading.Event()
        self.data = bytearray()
        self.running = True
        self.error = None
        self.thread = threading.Thread(target=self.loop, daemon=True)
        self.thread.start()

    def send_frame(self, kind, payload=b''):
        with self.lock:
            self.port.write(encode(kind, payload))

    def loop(self):
        try:
            while self.running:
                b = self.port.read(self.port.in_waiting or 1)
                self.trace.write(b)
                self.trace.flush()
                for kind, payload in self.decoder.feed(b):
                    if kind == 3:
                        self.send_frame(4)
                    elif kind == 6:
                        self.ack.set()
                    elif kind == 1:
                        with self.condition:
                            self.data.extend(payload)
                            self.condition.notify_all()
                        self.send_frame(7)
        except Exception as exc:
            if self.running:
                self.error = str(exc)

    def send(self, b):
        for offset in range(0, len(b), 128):
            self.ack.clear()
            self.send_frame(2, b[offset:offset+128])
            if not self.ack.wait(10):
                raise TimeoutError('USB INPUT acknowledgement timeout: ' + str(self.error))

    def take(self, n, timeout):
        end = time.monotonic() + timeout
        with self.condition:
            while len(self.data) < n:
                remaining = end - time.monotonic()
                if remaining <= 0:
                    raise TimeoutError('INPUT received %d/%d bytes' % (len(self.data), n))
                self.condition.wait(min(remaining, .2))
            result = bytes(self.data[:n])
            del self.data[:n]
            return result

    def close(self):
        self.running = False
        self.thread.join(2)
        self.port.close()
        self.trace.close()


class TelnetServer:
    def __init__(self):
        self.listener = socket.socket()
        self.listener.bind(('127.0.0.1', 0))
        self.listener.listen(1)
        self.port = self.listener.getsockname()[1]
        self.conn = None
        self.lock = threading.Lock()
        self.condition = threading.Condition()
        self.data = bytearray()
        self.echo = False
        self.running = True
        self.events = []
        self.error = None
        self.state, self.command, self.sub = 'text', 0, bytearray()
        self.thread = threading.Thread(target=self.loop, daemon=True)
        self.thread.start()

    def send_wire(self, b):
        with self.lock:
            self.conn.sendall(b)

    def send(self, b):
        self.send_wire(b.replace(b'\xff', b'\xff\xff'))

    def feed(self, b):
        out = bytearray()
        for c in b:
            if self.state == 'text':
                if c == 255:
                    self.state = 'iac'
                else:
                    out.append(c)
            elif self.state == 'iac':
                if c == 255:
                    out.append(255)
                    self.state = 'text'
                elif c in (251, 252, 253, 254):
                    self.command, self.state = c, 'option'
                elif c == 250:
                    self.sub.clear()
                    self.state = 'sub'
                else:
                    self.state = 'text'
            elif self.state == 'option':
                self.events.append({'command': self.command, 'option': c})
                if self.command == 251 and c == 24:
                    self.send_wire(bytes([255, 250, 24, 1, 255, 240]))
                self.state = 'text'
            elif self.state == 'sub':
                if c == 255:
                    self.state = 'sub_iac'
                else:
                    self.sub.append(c)
            elif self.state == 'sub_iac':
                if c == 240:
                    self.events.append({'subnegotiation_hex': self.sub.hex()})
                    self.state = 'text'
                elif c == 255:
                    self.sub.append(255)
                    self.state = 'sub'
                else:
                    self.state = 'sub'
        return bytes(out)

    def loop(self):
        try:
            self.listener.settimeout(20)
            self.conn, _ = self.listener.accept()
            self.conn.settimeout(.2)
            self.send_wire(bytes([255,253,0,255,251,0,255,253,24,255,253,31,255,251,1,255,251,3,255,253,3]))
            while self.running:
                try:
                    b = self.conn.recv(4096)
                except socket.timeout:
                    continue
                if not b:
                    break
                data = self.feed(b)
                if data:
                    with self.condition:
                        self.data.extend(data)
                        self.condition.notify_all()
                    if self.echo:
                        self.send(data)
        except Exception as exc:
            if self.running:
                self.error = str(exc)

    def take(self, n, timeout):
        end = time.monotonic() + timeout
        with self.condition:
            while len(self.data) < n:
                remaining = end - time.monotonic()
                if remaining <= 0:
                    raise TimeoutError('Telnet server received %d/%d bytes; error=%s' % (len(self.data), n, self.error))
                self.condition.wait(min(remaining, .2))
            result = bytes(self.data[:n])
            del self.data[:n]
            return result

    def wait_negotiation(self):
        end = time.monotonic()+20
        while time.monotonic()<end:
            subs = [x.get('subnegotiation_hex') for x in self.events]
            if '18005654313030' in subs and '1f00500018' in subs:
                assert {'command':251,'option':0} in self.events
                assert {'command':253,'option':0} in self.events
                return
            time.sleep(.1)
        raise TimeoutError('Telnet negotiation failed: %s / %s' % (self.events, self.error))

    def close(self):
        self.running = False
        if self.conn:
            self.conn.close()
        self.listener.close()
        self.thread.join(2)


def counts(paths):
    sends = retries = rx = 0
    for p in paths:
        data = p.read_bytes() if p.exists() else b''
        matches = re.findall(rb'SEND seq=\d+ to=\d+ try=(\d+) bytes=\d+', data)
        sends += len(matches)
        retries += sum(int(m)>1 for m in matches)
        rx += len(re.findall(rb'RX origin=\d+ seq=\d+ dir=\d+ bytes=\d+ q=\d+', data))
    return {'radio_send_attempts':sends,'radio_retries':retries,'radio_rx_deliveries':rx}


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--input', required=True)
    ap.add_argument('--relay', required=True)
    ap.add_argument('--last', required=True)
    ap.add_argument('--output', required=True, type=Path)
    ap.add_argument('--quick', action='store_true')
    ap.add_argument('--duplex-only', action='store_true', help='Simultaneous distinct 4096-byte streams')
    ap.add_argument('--stress-only', action='store_true', help='4096-byte transfers in each direction')
    ap.add_argument('--faults-only', action='store_true', help='Controlled relay-reset gap and server disconnect')
    args = ap.parse_args()
    root = args.output
    root.mkdir(parents=True, exist_ok=True)
    result = {'status':'running','fixture':'synthetic local Telnet, real 3-node radio, USB instead of Thor UART',
              'ports':{'input':args.input,'relay':args.relay,'last':args.last},'trials':[]}
    def save():
        (root/'results.json').write_text(json.dumps(result,ensure_ascii=False,indent=2)+'\n')
    save()
    server = TelnetServer()
    inp = Input(args.input, root/'input.serial.bin')
    relay = open_port(args.relay)
    stop = threading.Event()
    def relay_reader():
        with (root/'relay.serial.bin').open('wb') as f:
            while not stop.is_set():
                b = relay.read(relay.in_waiting or 1)
                f.write(b)
                f.flush()
    monitor = threading.Thread(target=relay_reader,daemon=True)
    monitor.start()
    bridge_log = (root/'bridge.log').open('wb')
    bridge = subprocess.Popen([sys.executable,'-B','-u',str(Path(__file__).with_name('usb_tcp_bridge.py')),
                               '--serial',args.last,'--host','127.0.0.1','--port',str(server.port),
                               '--serial-log',str(root/'last.serial.bin')],stdout=bridge_log,stderr=subprocess.STDOUT)
    paths = [root/(node+'.serial.bin') for node in ('input','relay','last')]
    try:
        print('Waiting for LAST Telnet negotiation...',flush=True)
        server.wait_negotiation()
        result['telnet_negotiation'] = list(server.events)
        print('PASS Telnet: BINARY both ways, VT100 terminal type, 80x24 NAWS',flush=True)
        time.sleep(1)
        cases = [('all-bytes','rtt',bytes(range(256))),
                 ('vt100-cp1251','rtt',b'\x1b[2J\x1b[H'+'Привет, склад!'.encode('cp1251')+b'\r\n')]
        if args.duplex_only:
            cases=[('duplex-4096','duplex',bytes((i*73+29)%256 for i in range(4096)))]
        elif args.stress_only:
            cases=[('stress-'+direction,direction,bytes((i*73+29)%256 for i in range(4096))) for direction in ('up','down','rtt')]
        elif args.faults_only:
            cases=[]
        elif not args.quick:
            for direction in ('up','down','rtt'):
                for n in (16,48,128,512,1024):
                    repeats=3 if n<=128 else 1
                    for trial in range(repeats):
                        b=bytes((i*73+trial*17+n)%256 for i in range(n))
                        cases.append(('%s-%s-%s'%(direction,n,trial+1),direction,b))
        for name,direction,payload in cases:
            server.echo=direction=='rtt'
            before=counts(paths)
            print('RUN %s bytes=%d'%(name,len(payload)),flush=True)
            start=time.monotonic()
            if direction=='duplex':
                downstream=bytes(x^0xff for x in payload)
                server.send(downstream)
                inp.send(payload)
                assert server.take(len(payload),60)==payload,'duplex upstream mismatch'
                assert inp.take(len(payload),60)==downstream,'duplex downstream mismatch'
            elif direction in ('up','rtt'):
                inp.send(payload)
                received=server.take(len(payload),max(60,len(payload)/3))
                assert received==payload,'upstream mismatch'
                if direction=='rtt':
                    returned=inp.take(len(payload),max(60,len(payload)/3))
                    assert returned==payload,'roundtrip mismatch'
            else:
                server.send(payload)
                received=inp.take(len(payload),max(60,len(payload)/3))
                assert received==payload,'downstream mismatch'
            elapsed=time.monotonic()-start
            time.sleep(.5)
            assert not inp.data,'extra bytes at INPUT (duplication/negotiation leak)'
            assert not server.data,'extra bytes at server (duplication/negotiation leak)'
            after=counts(paths)
            row={'name':name,'direction':direction,'bytes':len(payload),'seconds':elapsed,
                 'application_bytes_per_second':len(payload)/elapsed,
                 'payload_sha256':hashlib.sha256(payload).hexdigest(),'integrity':'PASS',
                 **{k:after[k]-before[k] for k in before}}
            if direction=='duplex':row['aggregate_bytes_per_second']=2*len(payload)/elapsed
            result['trials'].append(row)
            save()
            print('PASS %s %.3fs %.1f B/s sends=%d retries=%d'%(name,elapsed,len(payload)/elapsed,
                        row['radio_send_attempts'],row['radio_retries']),flush=True)
        if args.faults_only:
            payload=b'OUTAGE-CHECK-1234'
            server.echo=True
            time.sleep(1)
            before=counts(paths)
            print('RUN relay held in reset for 3 seconds, queued request at INPUT',flush=True)
            start=time.monotonic()
            relay.rts=True
            try:
                time.sleep(.2)
                inp.send(payload)
                time.sleep(3)
                assert not server.data and not inp.data,'Relay reset did not isolate the route'
            finally:
                relay.rts=False
            resumed=time.monotonic()
            assert server.take(len(payload),60)==payload
            assert inp.take(len(payload),60)==payload
            time.sleep(.5)
            after=counts(paths)
            result['relay_outage']={'status':'PASS','held_seconds':resumed-start,
                 'recovery_seconds':time.monotonic()-resumed,'payload_bytes':len(payload),
                 'scope':'relay held in reset BEFORE first delivery, empty relay queue; INPUT remained powered',
                 **{k:after[k]-before[k] for k in before}}
            save()
            print('PASS relay outage: bytes returned exactly after release',flush=True)
            print('RUN local Telnet server disconnect',flush=True)
            server.running=False
            server.conn.shutdown(socket.SHUT_RDWR)
            server.conn.close()
            code=bridge.wait(timeout=10)
            bridge_log.flush()
            text=(root/'bridge.log').read_text(errors='replace')
            assert code==1 and 'WMS closed the connection' in text,'Bridge did not fail closed'
            result['server_disconnect']={'status':'PASS','bridge_exit_code':code,'automatic_reconnect':False}
            save()
            print('PASS server disconnect: bridge stopped, no automatic reconnect',flush=True)
        result['status']='PASS'
        result['counters']=counts(paths)
        save()
    except Exception as exc:
        result['status']='FAIL'
        result['error']=repr(exc)
        result['telnet_negotiation']=list(server.events)
        result['counters']=counts(paths)
        save()
        traceback.print_exc()
        return 1
    finally:
        bridge.terminate()
        try:
            bridge.wait(3)
        except subprocess.TimeoutExpired:
            bridge.kill()
            bridge.wait()
        bridge_log.close()
        stop.set()
        monitor.join(2)
        relay.close()
        inp.close()
        server.close()
    return 0


if __name__=='__main__':
    raise SystemExit(main())

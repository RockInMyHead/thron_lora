#include <assert.h>
#include <stdio.h>
#include "usb_tcp.h"
FakeSerial Serial;
uint32_t clockMs=0;
using Bytes=std::vector<uint8_t>;
Bytes frame(uint8_t type,const Bytes &data={}){
  Bytes b{type};b.insert(b.end(),data.begin(),data.end());uint16_t crc=wire::crc(b.data(),b.size());
  b.push_back(crc&255);b.push_back(crc>>8);Bytes out{0x7e};
  for(auto v:b){if(v==0x7e || v==0x7d){out.push_back(0x7d);out.push_back(v^0x20);}else out.push_back(v);}
  out.push_back(0x7e);return out;
}
void inject(const Bytes &data){Serial.input.insert(Serial.input.end(),data.begin(),data.end());}
int main(){
  UsbTcp tcp;assert(!tcp.connected());assert(!tcp.connect(0,2323));assert(Serial.output==frame(3));Serial.output.clear();
  inject(frame(4));tcp.poll();assert(tcp.connected());
  Bytes payload;for(unsigned i=0;i<128;i++)payload.push_back(i);
  inject(frame(2,payload));tcp.poll();assert(tcp.available()==128);assert(Serial.output==frame(6));Serial.output.clear();
  for(auto b:payload)assert(tcp.read()==b);assert(tcp.read()==-1);
  assert(tcp.write(payload.data(),payload.size())==128);tcp.poll();assert(Serial.output==frame(1,payload));Serial.output.clear();
  assert(tcp.write(payload.data(),payload.size())==128);tcp.poll();assert(Serial.output.empty());
  inject(frame(7));tcp.poll();assert(Serial.output==frame(1,payload));Serial.output.clear();
  inject(frame(7));tcp.poll();
  for(int i=0;i<32;i++){inject(frame(2,payload));tcp.poll();assert(Serial.output==frame(6));Serial.output.clear();}
  inject(frame(2,payload));tcp.poll();assert(Serial.output.empty()); // buffer full: no ACK yet
  for(int i=0;i<128;i++)assert(tcp.read()==i);
  tcp.poll();assert(Serial.output==frame(6));Serial.output.clear();
  assert(tcp.available()==4096);
  assert(tcp.write(payload.data(),128)==128);tcp.poll();clockMs=10001;tcp.poll();assert(!tcp.connected());
  tcp.stop();assert(!tcp.available());
  puts("PASS: ESP32 USB carrier framing, stop-and-wait, full-buffer backpressure and timeout");
}

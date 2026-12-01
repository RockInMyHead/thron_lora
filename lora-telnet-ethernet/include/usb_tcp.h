#pragma once
#include <Arduino.h>
#include "wire.h"

// Framed raw TCP tunnel. Telnet negotiation remains on the ESP32, not the PC.
// 7e [type payload crc16] 7e, escaping 7e/7d as 7d (byte xor 20).
// 1 ESP->TCP, 2 TCP->ESP, 3 OPEN, 4 UP, 5 DOWN, 6 ACK TCP->ESP, 7 ACK ESP->TCP.
class UsbTcp {
  wire::Ring<4096> rx,tx;
  uint8_t frame[131], pending[128];size_t len=0,pendingLen=0;
  bool escaped=false,framing=false,overflow=false,up=false,waiting=false;
  uint32_t sentAt=0;
  void send(uint8_t type,const uint8_t *data=nullptr,size_t n=0){
    uint8_t raw[131],out[264];raw[0]=type;if(n)memcpy(raw+1,data,n);
    uint16_t crc=wire::crc(raw,n+1);raw[n+1]=crc&255;raw[n+2]=crc>>8;
    size_t j=0;out[j++]=0x7e;
    for(size_t i=0;i<n+3;i++){
      if(raw[i]==0x7e || raw[i]==0x7d){out[j++]=0x7d;out[j++]=raw[i]^0x20;}
      else out[j++]=raw[i];
    }
    out[j++]=0x7e;Serial.write(out,j);
  }
  void handle(){
    if(overflow || len<3)return;
    if(wire::crc(frame,len-2)!=(uint16_t(frame[len-2])|uint16_t(frame[len-1])<<8))return;
    uint8_t type=frame[0];size_t n=len-3;
    if(type==4){up=true;}
    else if(type==5){up=false;}
    else if(type==7){waiting=false;}
    else if(type==2 && n && n<=128){
      if(pendingLen){up=false;return;}
      memcpy(pending,frame+1,n);pendingLen=n;
    }
  }
public:
  void setConnectionTimeout(uint16_t){}
  template<class T> int connect(T,uint16_t){send(3);return up?1:0;}
  bool connected() const{return up;}
  int available() const{return int(rx.size());}
  int availableForWrite() const{return up?int(tx.free()):0;}
  int read(){return rx.size()?rx.pop():-1;}
  size_t write(const uint8_t *b,size_t n){
    if(!up || tx.free()<n)return 0;for(size_t i=0;i<n;i++)tx.push(b[i]);return n;
  }
  void stop(){send(5);up=false;tx.clear();rx.clear();pendingLen=0;waiting=false;}
  void poll(){
    size_t budget=512;
    while(budget-- && Serial.available()){
      uint8_t c=Serial.read();
      if(c==0x7e){
        if(framing && !escaped)handle();
        framing=true;len=0;escaped=false;overflow=false;
      }else if(framing){
        if(escaped){c^=0x20;escaped=false;}
        else if(c==0x7d){escaped=true;continue;}
        if(len<sizeof(frame))frame[len++]=c;else overflow=true;
      }
    }
    if(pendingLen && rx.free()>=pendingLen){
      for(size_t i=0;i<pendingLen;i++)rx.push(pending[i]);pendingLen=0;send(6);
    }
    if(up && !waiting && tx.size()){
      uint8_t out[128];size_t n=0;while(n<sizeof(out) && tx.size())out[n++]=tx.pop();
      send(1,out,n);waiting=true;sentAt=millis();
    }
    if(waiting && uint32_t(millis()-sentAt)>10000)up=false;
  }
};

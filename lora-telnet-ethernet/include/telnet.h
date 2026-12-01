#pragma once
#include <stdint.h>
#include <stddef.h>

// Incremental RFC 854 parser. No text decoding: CP1251 bytes stay unchanged.
// Callbacks must have room for 64 bytes of negotiation output per input byte.
class Telnet {
  enum State { TEXT, COMMAND, OPTION, SUB, SUB_IAC } state=TEXT;
  uint8_t command=0, sub[32]={}; size_t subLen=0;
  bool subOverflow=false, pendingCR=false;
  bool us[256]={}, them[256]={};
  uint16_t columns, rows;
  template<class Send> void reply(uint8_t cmd,uint8_t opt,Send send){send(255);send(cmd);send(opt);}
  template<class Send> void escaped(uint8_t c,Send send){send(c);if(c==255)send(255);}
  template<class Send> void window(Send send){
    send(255);send(250);send(31);
    escaped(uint8_t(columns>>8),send);escaped(uint8_t(columns),send);
    escaped(uint8_t(rows>>8),send);escaped(uint8_t(rows),send);send(255);send(240);
  }
public:
  Telnet(uint16_t c=80,uint16_t r=24):columns(c),rows(r){}
  template<class Send,class Deliver> void feed(uint8_t c,Send send,Deliver deliver){
    switch(state){
    case TEXT:
      if(c==255){state=COMMAND;break;}
      if(!them[0] && pendingCR){pendingCR=false;if(c==0)break;}
      deliver(c); if(!them[0] && c==13)pendingCR=true;break;
    case COMMAND:
      if(c==255){deliver(255);state=TEXT;}
      else if(c==251 || c==252 || c==253 || c==254){command=c;state=OPTION;}
      else if(c==250){subLen=0;subOverflow=false;state=SUB;}
      else state=TEXT;
      break;
    case OPTION:
      if(command==253){ // DO: binary, suppress-go-ahead, terminal type, window size
        if(c==0 || c==3 || c==24 || c==31){
          if(!us[c]){us[c]=true;reply(251,c,send);if(c==31)window(send);}
        }else reply(252,c,send);
      }else if(command==254){if(us[c]){us[c]=false;reply(252,c,send);}}
      else if(command==251){ // WILL: server binary, echo, suppress-go-ahead
        if(c==0 || c==1 || c==3){if(!them[c]){them[c]=true;reply(253,c,send);}}
        else reply(254,c,send);
      }else if(command==252){if(them[c]){them[c]=false;reply(254,c,send);}}
      state=TEXT;break;
    case SUB:
      if(c==255)state=SUB_IAC;
      else if(subLen<sizeof(sub))sub[subLen++]=c;else subOverflow=true;
      break;
    case SUB_IAC:
      if(c==240){
        if(!subOverflow && subLen==2 && sub[0]==24 && sub[1]==1 && us[24]){
          const uint8_t answer[]={255,250,24,0,'V','T','1','0','0',255,240};
          for(uint8_t b:answer)send(b);
        }
        state=TEXT;
      }else if(c==255){if(subLen<sizeof(sub))sub[subLen++]=255;else subOverflow=true;state=SUB;}
      else {subOverflow=true;state=SUB;}
      break;
    }
  }
  template<class Send> void write(uint8_t c,Send send){
    escaped(c,send);
    // RFC 854 NVT carriage return is CR NUL unless BINARY was negotiated.
    if(!us[0] && c==13)send(0);
  }
};

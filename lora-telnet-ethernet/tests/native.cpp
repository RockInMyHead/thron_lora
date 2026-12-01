#include <assert.h>
#include <stdio.h>
#include <vector>
#include "wire.h"
#include "telnet.h"

using Bytes=std::vector<uint8_t>;
int main(){
  for(uint8_t dir=0;dir<2;dir++){
    uint8_t origin=dir==0?0:3, endpoint=dir==0?3:0;
    wire::Packet p;p.dir=dir;p.origin=origin;p.from=origin;p.to=1;
    assert(wire::validPeer(1,p));
    wire::Packet a=p;a.type=wire::ACK;a.from=1;a.to=origin;
    assert(wire::validPeer(origin,a));
    p.from=1;p.to=endpoint;assert(wire::validPeer(endpoint,p));
    a=p;a.type=wire::ACK;a.from=endpoint;a.to=1;assert(wire::validPeer(1,a));
    p.to=origin;assert(!wire::validPeer(origin,p));
  }
  for(uint8_t endpoint: {uint8_t(0),uint8_t(3)}){
    wire::Packet p;p.type=wire::POLL;p.from=1;p.to=endpoint;p.origin=endpoint;p.dir=endpoint==0?0:1;p.epoch=1;p.seq=1;p.len=0;
    assert(wire::validPeer(endpoint,p));uint8_t b[wire::MAX_FRAME];wire::Packet d;
    auto n=wire::encode(p,b);assert(wire::decode(b,n,d));assert(d.type==wire::POLL);
    p.type=wire::EMPTY;p.from=endpoint;p.to=1;
    assert(wire::validPeer(1,p));n=wire::encode(p,b);assert(wire::decode(b,n,d));
    p.len=1;n=wire::encode(p,b);assert(!wire::decode(b,n,d));
  }
  // Queue hint survives the wire format and is rejected on control grants.
  {
    wire::Packet p;p.epoch=1;p.seq=1;p.len=1;p.data[0]=255;p.more=true;
    uint8_t bytes[wire::MAX_FRAME];wire::Packet decoded;
    size_t n=wire::encode(p,bytes);assert(wire::decode(bytes,n,decoded));
    assert(decoded.type==wire::DATA && decoded.more && decoded.data[0]==255);
    p.type=wire::ACK;p.len=0;n=wire::encode(p,bytes);
    assert(wire::decode(bytes,n,decoded) && decoded.more && decoded.type==wire::ACK);
    p.type=wire::POLL;n=wire::encode(p,bytes);assert(!wire::decode(bytes,n,decoded));
    p.type=wire::EMPTY;n=wire::encode(p,bytes);assert(!wire::decode(bytes,n,decoded));
    p.more=false;p.type=wire::DATA;p.len=1;n=wire::encode(p,bytes);
    bytes[2]=5;uint16_t crc=wire::crc(bytes,n-2);bytes[n-2]=crc&255;bytes[n-1]=crc>>8;
    assert(!wire::decode(bytes,n,decoded));
  }
  // A forward receipt must match the source, path and full packet identity.
  for(uint8_t node: {uint8_t(0),uint8_t(3)}){
    wire::Packet pending;pending.from=node;pending.to=1;pending.origin=node;
    pending.dir=node==0?0:1;pending.epoch=7;pending.seq=9;pending.len=1;
    wire::Packet f=pending;f.from=1;f.to=node==0?3:0;
    assert(wire::forwardReceipt(node,f,pending));
    uint8_t bytes[wire::MAX_FRAME];wire::Packet decoded;
    size_t n=wire::encode(f,bytes);assert(wire::decode(bytes,n,decoded));
    assert(wire::forwardReceipt(node,decoded,pending));
    auto bad=f;bad.epoch++;assert(!wire::forwardReceipt(node,bad,pending));
    bad=f;bad.seq++;assert(!wire::forwardReceipt(node,bad,pending));
    bad=f;bad.from=node;assert(!wire::forwardReceipt(node,bad,pending));
    bad=f;bad.to=node;assert(!wire::forwardReceipt(node,bad,pending));
    bad=f;bad.origin=node==0?3:0;assert(!wire::forwardReceipt(node,bad,pending));
    bad=f;bad.dir^=1;assert(!wire::forwardReceipt(node,bad,pending));
    bad=f;bad.type=wire::ACK;assert(!wire::forwardReceipt(node,bad,pending));
    bad=f;bad.len=0;assert(!wire::forwardReceipt(node,bad,pending));
    assert(!wire::forwardReceipt(1,f,pending));
  }
  // All 256 byte values, including NUL, CP1251, ESC, CR/LF and IAC.
  for(unsigned start=0;start<256;start+=wire::PAYLOAD){
    wire::Packet p;p.epoch=0x12345678;p.seq=start+1;
    p.len=(256-start<wire::PAYLOAD)?256-start:wire::PAYLOAD;
    for(unsigned i=0;i<p.len;i++)p.data[i]=uint8_t(start+i);
    uint8_t frame[wire::MAX_FRAME];size_t n=wire::encode(p,frame);wire::Packet result;
    assert(wire::decode(frame,n,result));assert(wire::identity(p,result));
    assert(result.len==p.len && memcmp(result.data,p.data,p.len)==0);
    for(size_t i=0;i<n;i++){
      frame[i]^=1;assert(!wire::decode(frame,n,result));frame[i]^=1;
    }
    assert(!wire::decode(frame,n-1,result));
    wire::Packet a=p;a.type=wire::ACK;a.len=0;a.from=1;a.to=0;
    n=wire::encode(a,frame);assert(wire::decode(frame,n,result));assert(wire::identity(p,result));
  }
  Bytes replies,output;
  auto send=[&](uint8_t b){replies.push_back(b);};
  auto deliver=[&](uint8_t b){output.push_back(b);};
  Telnet t;
  // Negotiation arrives byte by byte / arbitrarily split across reads.
  const uint8_t negotiation[]={255,253,0,255,251,0,255,253,24,255,250,24,1,255,240};
  for(uint8_t b:negotiation)t.feed(b,send,deliver);
  assert((replies==Bytes{255,251,0,255,253,0,255,251,24,255,250,24,0,'V','T','1','0','0',255,240}));
  assert(output.empty());
  replies.clear();
  for(unsigned i=0;i<256;i++)t.write(uint8_t(i),send);
  for(uint8_t b:replies)t.feed(b,[](uint8_t){},deliver);
  assert(output.size()==256);for(unsigned i=0;i<256;i++)assert(output[i]==i);
  // Explicit VT100 and CP1251 survive Telnet decode intact.
  output.clear();const uint8_t screen[]={27,'[','2','J',27,'[','H',0xcf,0xf0,0xe8,0xe2,0xe5,0xf2};
  for(uint8_t b:screen)t.feed(b,send,deliver);
  assert(output==Bytes(screen,screen+sizeof(screen)));
  Telnet nvt;output.clear();replies.clear();
  for(uint8_t b:Bytes{13,0,'A',13,10})nvt.feed(b,send,deliver);
  assert((output==Bytes{13,'A',13,10}));
  nvt.write(13,send);assert((replies==Bytes{13,0}));
  replies.clear();for(uint8_t b:Bytes{255,253,99,255,251,99})nvt.feed(b,send,deliver);
  assert((replies==Bytes{255,252,99,255,254,99}));
  // Duplicate requests do not create negotiation loops.
  replies.clear();for(uint8_t b:Bytes{255,253,3,255,253,3})nvt.feed(b,send,deliver);
  assert((replies==Bytes{255,251,3}));
  // NAWS data must escape 255 too.
  Telnet naws(255,24);replies.clear();for(uint8_t b:Bytes{255,253,31})naws.feed(b,send,deliver);
  assert((replies==Bytes{255,251,31,255,250,31,0,255,255,0,24,255,240}));
  // Oversized/unknown subnegotiations are discarded, not displayed.
  output.clear();nvt.feed(255,send,deliver);nvt.feed(250,send,deliver);
  for(int i=0;i<1000;i++)nvt.feed('X',send,deliver);
  nvt.feed(255,send,deliver);nvt.feed(240,send,deliver);nvt.feed('Z',send,deliver);
  assert((output==Bytes{'Z'}));
  wire::Ring<3> ring;assert(ring.push(1)&&ring.push(2)&&ring.push(3)&&!ring.push(4));
  assert(ring.pop()==1);assert(ring.push(4));assert(ring.pop()==2&&ring.pop()==3&&ring.pop()==4);
  puts("PASS: wire corruption, all byte values, VT100/CP1251, Telnet negotiation, IAC, NVT, NAWS, ring bounds");
}

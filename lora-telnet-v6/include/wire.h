#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>

namespace wire {
constexpr size_t PAYLOAD = 236;
constexpr size_t HEADER = 17;
constexpr size_t MAX_FRAME = HEADER + PAYLOAD + 2;
static_assert(MAX_FRAME<=255,"SX1262 packet exceeds 255-byte hardware limit");
constexpr uint8_t DATA = 1, ACK = 2, POLL = 3, EMPTY = 4;
struct Packet {
  uint8_t type = DATA, from = 0, to = 1, origin = 0, dir = 0;
  uint32_t epoch = 0, seq = 0;
  uint8_t len = 0;
  bool more = false;
  uint8_t data[PAYLOAD] = {};
};
inline uint16_t crc(const uint8_t *p, size_t n) {
  uint16_t c = 0xffff;
  while (n--) { c ^= *p++; for (int b=0;b<8;b++) c=(c&1)?(c>>1)^0xa001:c>>1; }
  return c;
}
inline void put32(uint8_t *p, uint32_t v) { for(int i=0;i<4;i++) p[i]=uint8_t(v>>(8*i)); }
inline uint32_t get32(const uint8_t *p) {
  return uint32_t(p[0]) | uint32_t(p[1])<<8 | uint32_t(p[2])<<16 | uint32_t(p[3])<<24;
}
inline bool identity(const Packet &a, const Packet &b) {
  return a.origin==b.origin && a.dir==b.dir && a.epoch==b.epoch && a.seq==b.seq;
}
inline bool validPeer(uint8_t node,const Packet &p){
  if(p.to!=node)return false;
  if(node==1){
    if(p.type==ACK || p.type==EMPTY)return p.from==0 || p.from==3;
    return (p.dir==0 && p.from==0)||(p.dir==1 && p.from==3);
  }
  if(node!=0 && node!=3)return false;
  if(p.from!=1)return false;
  if(p.type==POLL)return p.origin==node && p.dir==(node==0?0:1);
  return p.type==ACK || (p.type==DATA && p.dir==(node==0?1:0));
}
// An overheard relay forward acknowledges acceptance of the original packet.
inline bool forwardReceipt(uint8_t node,const Packet &p,const Packet &pending){
  return (node==0 || node==3) && p.type==DATA && p.from==1 &&
    p.to==(node==0?3:0) && p.origin==node && p.dir==(node==0?0:1) &&
    p.len>0 && pending.type==DATA && pending.from==node && pending.to==1 &&
    identity(p,pending);
}
inline size_t encode(const Packet &p, uint8_t *out) {
  if(p.len>PAYLOAD) return 0;
  out[0]=0x4c; out[1]=0x54; out[2]=6; out[3]=p.type | (p.more?0x80:0);
  out[4]=p.from; out[5]=p.to; out[6]=p.origin; out[7]=p.dir;
  put32(out+8,p.epoch); put32(out+12,p.seq); out[16]=p.len;
  memcpy(out+HEADER,p.data,p.len);
  size_t n=HEADER+p.len; uint16_t c=crc(out,n);
  out[n]=uint8_t(c); out[n+1]=uint8_t(c>>8); return n+2;
}
inline bool decode(const uint8_t *in,size_t n,Packet &p) {
  if(n<HEADER+2 || in[0]!=0x4c || in[1]!=0x54 || in[2]!=6) return false;
  uint8_t len=in[16];
  if(len>PAYLOAD || n!=HEADER+len+2) return false;
  if(crc(in,n-2)!=(uint16_t(in[n-2])|uint16_t(in[n-1])<<8)) return false;
  uint8_t type=in[3]&0x7f;bool more=in[3]&0x80;
  if(more && type!=DATA && type!=ACK)return false;
  if((type!=DATA && type!=ACK && type!=POLL && type!=EMPTY) || in[7]>1 || !get32(in+8) || !get32(in+12)) return false;
  if((in[6]!=0 && in[6]!=3) || (in[7]==0)!=(in[6]==0)) return false;
  if((type==DATA && !len) || (type!=DATA && len)) return false;
  p.type=type;p.more=more; p.from=in[4]; p.to=in[5]; p.origin=in[6]; p.dir=in[7];
  p.epoch=get32(in+8); p.seq=get32(in+12); p.len=len; memcpy(p.data,in+HEADER,len); return true;
}
template<size_t N> class Ring {
  uint8_t b[N]; size_t head=0,tail=0,count=0;
public:
  size_t size() const { return count; }
  size_t free() const { return N-count; }
  bool push(uint8_t v) { if(count==N)return false; b[tail]=v;tail=(tail+1)%N;count++;return true; }
  uint8_t peek() const { return b[head]; }
  uint8_t pop() { uint8_t v=b[head];head=(head+1)%N;count--;return v; }
  void clear(){head=tail=count=0;}
};
}

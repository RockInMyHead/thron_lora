#include <Arduino.h>
#include <RadioLib.h>
#include <SPI.h>
#include <U8g2lib.h>
#include "config.h"
#include "wire.h"
#include "telnet.h"
#if defined(INPUT_USB_BENCH)
#include "usb_tcp.h"
UsbTcp benchTerminal;
uint32_t nextBenchConnect=0;
#endif
#if NODE_ID == 3
#if defined(USB_TCP)
#include "usb_tcp.h"
#else
#include <Ethernet.h>
#include <Preferences.h>
#endif
#endif

// W5500 uses global SPI (FSPI); SX1262 has its own hardware bus (HSPI).
SPIClass radioSpi(HSPI);
Module radioModule(8,14,12,13,radioSpi);
SX1262 radio(&radioModule);
U8G2_SSD1306_128X64_NONAME_F_HW_I2C oled(U8G2_R0,RST_OLED,SCL_OLED,SDA_OLED);
HardwareSerial terminalUart(1);
constexpr size_t CAPACITY=64;
wire::Packet queue[CAPACITY], seen[128];
size_t count=0,seenCount=0,seenNext=0;
uint32_t epoch=0,sequence=0,nextTx=0,lastCapture=0,rxCount=0,txCount=0;
uint32_t slotDeadline=0,pollSeq=0,activeUntil=0;
uint8_t slotKind=0,slotPeer=0,nextPollPeer=0;
uint8_t lastSource=255,burstUsed=0;
uint32_t expectedPollEpoch=0,expectedPollSeq=0;
uint32_t lastDisplay=0;bool displayDirty=true;
char displayMessage[32]="START";
void flushCapture();
uint16_t attempts=0;
uint8_t capture[wire::PAYLOAD]; size_t captureLen=0;
volatile bool received=false;
volatile bool uartError=false;
bool halted=false;
const char *role= NODE_ID==0?"INPUT":NODE_ID==1?"RETRANS":"LAST TELNET";
#if NODE_ID == 3
#if defined(USB_TCP)
UsbTcp wms;
#else
EthernetClient wms;
#endif
Telnet telnet(TERM_COLUMNS,TERM_ROWS);
wire::Ring<4096> networkOut;
wire::Ring<4096> terminalOut;
bool connectedOnce=false;
uint32_t nextConnect=0;
#endif

void status(const char *message){
  strncpy(displayMessage,message,sizeof(displayMessage)-1);displayMessage[sizeof(displayMessage)-1]=0;displayDirty=true;
}
void drawDisplay(){
  static uint8_t rowsRemaining=0;
  if(received && !halted)return;
  if(NODE_ID==1 && slotKind && !halted)return;
  if(!rowsRemaining){
    if(!displayDirty || uint32_t(millis()-lastDisplay)<500)return;
    displayDirty=false;lastDisplay=millis();
    oled.clearBuffer();oled.setFont(u8g2_font_5x8_tf);
    char line[32];snprintf(line,sizeof(line),"N%d Q%u %s",NODE_ID,unsigned(count),role);
    oled.drawStr(0,8,line);oled.drawHLine(0,11,128);oled.drawStr(0,25,displayMessage);
    snprintf(line,sizeof(line),"RX %lu TX %lu",(unsigned long)rxCount,(unsigned long)txCount);
    oled.drawStr(0,39,line);rowsRemaining=8;
  }
  oled.updateDisplayArea(0,8-rowsRemaining,16,1);rowsRemaining--;
}

void fault(const char *why){
  if(halted)return;halted=true;
  Serial.printf("FAULT %s; stop test and restart all three nodes\n",why);
  status(why);
#if NODE_ID == 3
  wms.stop();networkOut.clear();terminalOut.clear();
#endif
}
void IRAM_ATTR onReceive(){received=true;}
void receiveAgain(){
  received=false;
  int16_t r=radio.startReceive();if(r!=RADIOLIB_ERR_NONE)fault("RADIO RX ERROR");
}
bool seenBefore(const wire::Packet &p){
  for(size_t i=0;i<seenCount;i++)if(wire::identity(p,seen[i]))return true;return false;
}
void remember(const wire::Packet &p){seen[seenNext]=p;seenNext=(seenNext+1)%128;if(seenCount<128)seenCount++;}
bool enqueue(const wire::Packet &p){if(count==CAPACITY)return false;queue[count++]=p;return true;}
uint8_t nextHop(uint8_t dir){return NODE_ID==1?(dir==0?3:0):1;}
bool localEndpoint(uint8_t dir){return (NODE_ID==0 && dir==1)||(NODE_ID==3 && dir==0);}
void transmitPacket(const wire::Packet &p){
  uint8_t bytes[wire::MAX_FRAME];size_t n=wire::encode(p,bytes);
  int16_t result=radio.transmit(bytes,n);receiveAgain();
  if(result!=RADIOLIB_ERR_NONE)Serial.printf("RADIO TX error=%d\n",result);
}
void ack(const wire::Packet &p){
  wire::Packet a=p;a.type=wire::ACK;a.from=NODE_ID;a.to=p.from;a.len=0;
  a.more=NODE_ID!=1 && (count || captureLen);
  delay(3);transmitPacket(a);
}
bool deliver(const wire::Packet &p){
#if NODE_ID == 0
#if defined(INPUT_USB_BENCH)
  if(benchTerminal.availableForWrite()<p.len)return false;
  return benchTerminal.write(p.data,p.len)==p.len;
#else
  if(terminalUart.availableForWrite()<p.len)return false;
  if(terminalUart.write(p.data,p.len)!=p.len){fault("UART WRITE ERROR");return false;}
  return true;
#endif
#elif NODE_ID == 3
  if(!wms.connected() || networkOut.free()<size_t(p.len)*3)return false;
  for(size_t i=0;i<p.len;i++)telnet.write(p.data[i],[](uint8_t b){networkOut.push(b);});
  return true;
#else
  return false;
#endif
}
void removeHead(){
  for(size_t i=1;i<count;i++)queue[i-1]=queue[i];count--;attempts=0;
}
void receiveRadio(){
  if(!received)return;
  size_t n=radio.getPacketLength();uint8_t bytes[wire::MAX_FRAME];
  if(n>sizeof(bytes)){receiveAgain();return;}
  int16_t result=radio.readData(bytes,n);receiveAgain();
  wire::Packet p;
  if(result!=RADIOLIB_ERR_NONE || !wire::decode(bytes,n,p))return;
  if(NODE_ID!=1 && count && wire::forwardReceipt(NODE_ID,p,queue[0])){
#if defined(BENCH_DROP_FORWARD_RECEIPT_ONCE)
    static bool dropped=false;
    if(!dropped){dropped=true;Serial.printf("BENCH DROP implicit ACK seq=%lu\n",(unsigned long)p.seq);return;}
#endif
    removeHead();nextTx=millis()+3;status("FORWARD CONFIRMED");
    Serial.printf("ACK implicit q=%u\n",unsigned(count));return;
  }
  if(!wire::validPeer(NODE_ID,p))return;
  if(p.type==wire::POLL){
    if(NODE_ID==1)return;
    // Flush even a partial terminal fragment immediately when granted the medium.
    flushCapture();delay(3);
    if(count){
      wire::Packet outgoing=queue[0];outgoing.more=count>1 || captureLen;
      transmitPacket(outgoing);txCount+=queue[0].len;if(attempts<65535)attempts++;
      Serial.printf("SEND seq=%lu to=%u try=%u bytes=%u\n",(unsigned long)queue[0].seq,queue[0].to,attempts,queue[0].len);
      status("GRANTED WAIT ACK");
    }else{
      wire::Packet e=p;e.type=wire::EMPTY;e.from=NODE_ID;e.to=1;e.len=0;transmitPacket(e);
    }
    return;
  }
  if(p.type==wire::EMPTY){
    if(NODE_ID==1 && slotKind==1 && p.from==slotPeer && p.epoch==expectedPollEpoch && p.seq==expectedPollSeq){
      if(p.from!=lastSource)burstUsed=0;
      slotKind=0;nextTx=millis()+(int32_t(activeUntil-millis())>0?3:10);
    }
    return;
  }
  if(p.type==wire::ACK){
    if(count && p.from==queue[0].to && wire::identity(p,queue[0])){
      removeHead();
      if(NODE_ID==1){slotKind=0;activeUntil=millis()+1500;if(p.more)nextPollPeer=p.from;}
      nextTx=millis()+3;status("ACK RECEIVED");
      Serial.printf("ACK q=%u\n",unsigned(count));
    }return;
  }
  if(NODE_ID==1){
    // Endpoints may transmit only after their own poll; reject stale unsolicited DATA.
    if(slotKind!=1 || p.from!=slotPeer)return;
    slotKind=0;nextTx=millis()+3;activeUntil=millis()+1500;
    if(lastSource==p.from){if(burstUsed<4)burstUsed++;}else{lastSource=p.from;burstUsed=1;}
    nextPollPeer=p.more && burstUsed<4?p.from:(p.from==0?3:0);
  }
  if(seenBefore(p)){ack(p);return;}
  if(localEndpoint(p.dir)){if(!deliver(p))return;}
  else {
    wire::Packet forward=p;forward.from=NODE_ID;forward.to=nextHop(p.dir);
    if(!enqueue(forward))return;
  }
  remember(p);rxCount+=p.len;
  Serial.printf("RX origin=%u seq=%lu dir=%u bytes=%u q=%u\n",p.origin,(unsigned long)p.seq,p.dir,p.len,unsigned(count));
  status(localEndpoint(p.dir)?"DELIVERED":"FORWARD QUEUED");
  if(NODE_ID!=1)ack(p); // Relay's next forward is the first-hop acceptance receipt.
}
void sendQueued(){
  if(NODE_ID!=1)return; // Endpoints send only in response to POLL.
  if(slotKind){
    if(int32_t(millis()-slotDeadline)<0)return;
    Serial.printf("SLOT TIMEOUT peer=%u kind=%u\n",slotPeer,slotKind);
    slotKind=0;nextTx=millis()+5;
  }
  if(int32_t(millis()-nextTx)<0 || received)return;
  if(count){
    slotKind=2;slotPeer=queue[0].to;
    transmitPacket(queue[0]);txCount+=queue[0].len;if(attempts<65535)attempts++;
    // A complete short ACK plus processing margin; no seconds-long retry idle.
    slotDeadline=millis()+uint32_t(radio.getTimeOnAir(wire::HEADER+2)/1000)+100;
    Serial.printf("SEND seq=%lu to=%u try=%u bytes=%u\n",(unsigned long)queue[0].seq,queue[0].to,attempts,queue[0].len);
    status("FORWARD WAIT ACK");
  }else{
    wire::Packet p;p.type=wire::POLL;p.from=1;p.to=nextPollPeer;
    p.origin=p.to;p.dir=p.origin==0?0:1;p.epoch=epoch;p.seq=++pollSeq;p.len=0;
    nextPollPeer=nextPollPeer==0?3:0;slotKind=1;slotPeer=p.to;
    expectedPollEpoch=p.epoch;expectedPollSeq=p.seq;
    transmitPacket(p);
    slotDeadline=millis()+uint32_t(radio.getTimeOnAir(wire::MAX_FRAME)/1000)+150;
    Serial.printf("POLL peer=%u\n",p.to);
  }
}
void flushCapture(){
  if(!captureLen || count==CAPACITY)return;
  wire::Packet p;p.from=NODE_ID;p.origin=NODE_ID;p.dir=NODE_ID==0?0:1;p.to=1;
  p.epoch=epoch;p.seq=++sequence;
  if(!sequence){fault("SEQUENCE EXHAUST");return;}
  p.len=captureLen;memcpy(p.data,capture,captureLen);
  if(enqueue(p)){Serial.printf("LOCAL bytes=%u seq=%lu\n",p.len,(unsigned long)p.seq);captureLen=0;status("LOCAL QUEUED");}
}
void captureStream(){
#if NODE_ID == 0
#if defined(INPUT_USB_BENCH)
  while(benchTerminal.available() && count<CAPACITY){
    capture[captureLen++]=uint8_t(benchTerminal.read());lastCapture=millis();
    if(captureLen==sizeof(capture))flushCapture();
  }
#else
  while(terminalUart.available() && count<CAPACITY){
    capture[captureLen++]=uint8_t(terminalUart.read());lastCapture=millis();
    if(captureLen==sizeof(capture))flushCapture();
  }
#endif
#elif NODE_ID == 3
  while(terminalOut.size() && count<CAPACITY){
    capture[captureLen++]=terminalOut.pop();lastCapture=millis();
    if(captureLen==sizeof(capture))flushCapture();
  }
#endif
  if(captureLen && uint32_t(millis()-lastCapture)>=20)flushCapture();
}
#if NODE_ID == 3
#if !defined(USB_TCP)
IPAddress ip(const uint8_t *b){return IPAddress(b[0],b[1],b[2],b[3]);}
IPAddress serverIP(WMS_IP[0],WMS_IP[1],WMS_IP[2],WMS_IP[3]);
struct NetworkConfig {
  uint32_t local, mask, gateway, server;
  uint16_t port;
};
NetworkConfig settings{uint32_t(ip(LOCAL_IP)), uint32_t(ip(NETMASK)),
                       uint32_t(ip(GATEWAY_IP)), uint32_t(ip(WMS_IP)), WMS_PORT};
constexpr char configSpace[] = "last-net";
void loadNetworkConfig() {
  Preferences store;
  if (store.begin(configSpace, true)) {
    if (store.getBytesLength("ipv4-v1") == sizeof(settings))
      store.getBytes("ipv4-v1", &settings, sizeof(settings));
    store.end();
  }
  serverIP = IPAddress(settings.server);
}
void printNetworkConfig() {
  Serial.printf("NET %s %s %s %s %u\n",
    IPAddress(settings.local).toString().c_str(), IPAddress(settings.mask).toString().c_str(),
    IPAddress(settings.gateway).toString().c_str(), IPAddress(settings.server).toString().c_str(),
    unsigned(settings.port));
}
void saveNetworkConfig(const char *args) {
  char local[16], mask[16], gateway[16], server[16], portText[6], extra;
  IPAddress localIP, netmask, gatewayIP, wmsIP;
  if (sscanf(args, "%15s %15s %15s %15s %5[0-9] %c",
             local, mask, gateway, server, portText, &extra) != 5 ||
      !localIP.fromString(local) || !netmask.fromString(mask) ||
      !gatewayIP.fromString(gateway) || !wmsIP.fromString(server)) {
    Serial.println("NET ERROR FORMAT");
    return;
  }
  uint32_t bits = 0;
  for (int i = 0; i < 4; ++i) bits = (bits << 8) | netmask[i];
  const uint32_t host = ~bits;
  const unsigned long port = strtoul(portText, nullptr, 10);
  if (!bits || (host & (host + 1)) || !port || port > 65535 ||
      !uint32_t(localIP) || !uint32_t(wmsIP)) {
    Serial.println("NET ERROR VALUES");
    return;
  }
  NetworkConfig candidate{uint32_t(localIP), uint32_t(netmask), uint32_t(gatewayIP),
                          uint32_t(wmsIP), uint16_t(port)};
  Preferences store;
  if (!store.begin(configSpace, false) ||
      store.putBytes("ipv4-v1", &candidate, sizeof(candidate)) != sizeof(candidate)) {
    Serial.println("NET ERROR STORAGE");
    return;
  }
  store.end();
  settings = candidate;
  Serial.println("NET SAVED");
}
void serviceEthernetConfig(){
 static char line[96];static size_t len=0;static bool overflow=false;
 size_t budget=64;
 while(budget-- && Serial.available()){
  char c=Serial.read();
  if(c=='\n'){
   line[len]=0;
   if (!overflow && strcmp(line, "NET GET") == 0) printNetworkConfig();
   else if (!overflow && strncmp(line, "NET SET ", 8) == 0) saveNetworkConfig(line + 8);
   else if (!overflow && strcmp(line, "NET REBOOT") == 0) {
     Serial.println("NET REBOOTING");
     Serial.flush();
     ESP.restart();
   }
   else if(!overflow && strncmp(line,"WMS ",4)==0){
    IPAddress candidate;
    if(wms.connected() || connectedOnce)Serial.println("CONFIG REJECT: active or ended session; restart first");
    else if(candidate.fromString(line+4) && candidate!=IPAddress(0,0,0,0)){
     serverIP=candidate;nextConnect=0;Serial.print("CONFIG WMS ");Serial.println(serverIP);
    }else Serial.println("CONFIG REJECT: invalid IP");
   }
   len=0;overflow=false;
  }else if(c!='\r'){
   if(len<sizeof(line)-1)line[len++]=c;else overflow=true;
  }
 }
}
#endif
void setupEthernet(){
#if defined(USB_TCP)
  status("START PC TUNNEL");
#else
  loadNetworkConfig();
  if(!WMS_CONFIGURED){fault("SET WMS CONFIG");return;}
  pinMode(ETH_CS,OUTPUT);digitalWrite(ETH_CS,HIGH);
  pinMode(ETH_RST,OUTPUT);digitalWrite(ETH_RST,LOW);delay(10);digitalWrite(ETH_RST,HIGH);delay(200);
  SPI.begin(ETH_SCK,ETH_MISO,ETH_MOSI,ETH_CS);Ethernet.init(ETH_CS);
  uint8_t mac[6];memcpy(mac,LOCAL_MAC,6);
  Ethernet.begin(mac,IPAddress(settings.local),ip(DNS_IP),IPAddress(settings.gateway),IPAddress(settings.mask));
  if(Ethernet.hardwareStatus()!=EthernetW5500){fault("W5500 NOT FOUND");return;}
  Ethernet.setRetransmissionTimeout(200);Ethernet.setRetransmissionCount(2);
  wms.setConnectionTimeout(500);
  Serial.print("ETH IP ");Serial.println(Ethernet.localIP());status("WAIT ETHERNET");
#endif
}
void serviceWms(){
#if defined(USB_TCP)
  wms.poll();
  if(wms.connected() && !connectedOnce){connectedOnce=true;Serial.println("WMS CONNECTED VIA USB");status("WMS CONNECTED");}
#endif
  if(!wms.connected() && !wms.available()){
    // Never replay old queued operator actions into a fresh login session.
    if(connectedOnce){fault("WMS LOST RESTART");return;}
    if(int32_t(millis()-nextConnect)<0)return;
#if !defined(USB_TCP)
    if(Ethernet.linkStatus()==LinkOFF)return;
#endif
    nextConnect=millis()+5000;
#if defined(USB_TCP)
    if(!wms.connect(0,WMS_PORT)){status("WAIT PC TUNNEL");return;}
#else
    if(!wms.connect(serverIP,settings.port)){status("WMS CONNECT FAIL");return;}
#endif
    connectedOnce=true;Serial.println("WMS CONNECTED");status("WMS CONNECTED");
#if !defined(USB_TCP)
    Serial.print("WMS ETHERNET endpoint ");Serial.print(serverIP);Serial.print(":");Serial.println(settings.port);
#endif
  }
  // Bounded queues apply backpressure to TCP. Reserve space for negotiations.
  size_t budget=128;
  while(budget-- && wms.available() && networkOut.free()>=64 && terminalOut.free()>=1){
    int c=wms.read();if(c<0)break;
    telnet.feed(uint8_t(c),[](uint8_t b){networkOut.push(b);},[](uint8_t b){terminalOut.push(b);});
  }
  if(networkOut.size() && wms.availableForWrite()>0){
    uint8_t bytes[128];size_t n=0;
    size_t limit=min<size_t>(sizeof(bytes),wms.availableForWrite());
    while(n<limit && networkOut.size())bytes[n++]=networkOut.pop();
    if(wms.write(bytes,n)!=n){fault("WMS WRITE ERROR");return;}
  }
}
#endif
void setup(){
  Serial.begin(115200);delay(300);pinMode(Vext,OUTPUT);digitalWrite(Vext,LOW);delay(100);oled.setBusClock(400000);oled.begin();
  epoch=esp_random();if(!epoch)epoch=1;
  radioSpi.begin(9,11,10,8);
  int16_t r=radio.begin(RADIO_MHZ,RADIO_BW_KHZ,RADIO_SF,5,0x12,RADIO_DBM,RADIO_PREAMBLE,1.6,false);
  if(r!=RADIOLIB_ERR_NONE){Serial.printf("SX1262 error=%d\n",r);fault("RADIO INIT ERROR");return;}
  // TCXO power must be configured by begin() before requesting XOSC standby.
  radio.standbyXOSC=true;
  uint8_t fallback=RADIOLIB_SX126X_RX_TX_FALLBACK_MODE_STDBY_XOSC;
  r=radioModule.SPIwriteStream(RADIOLIB_SX126X_CMD_SET_RX_TX_FALLBACK_MODE,&fallback,1);
  if(r==RADIOLIB_ERR_NONE)r=radio.standby();
  if(r!=RADIOLIB_ERR_NONE){Serial.printf("XOSC error=%d\n",r);fault("XOSC INIT ERROR");return;}
  Serial.printf("RADIO BW=%.0f SF=%u PAYLOAD=%u AIR_MAX_US=%lu XOSC=1 GUARD_MS=3 IMPLICIT_ACK=1\n",RADIO_BW_KHZ,RADIO_SF,unsigned(wire::PAYLOAD),(unsigned long)radio.getTimeOnAir(wire::MAX_FRAME));
  radio.setDio1Action(onReceive);receiveAgain();
#if NODE_ID == 0
#if !defined(INPUT_USB_BENCH)
  terminalUart.setRxBufferSize(2048);terminalUart.setTxBufferSize(1024);terminalUart.begin(UART_BAUD,SERIAL_8N1,UART_RX,UART_TX);
  terminalUart.onReceiveError([](hardwareSerial_error_t error){if(error!=UART_NO_ERROR)uartError=true;});
#endif
#elif NODE_ID == 3
  setupEthernet();
#endif
  if(!halted)status("STREAM V6 FAST");
  Serial.printf("READY protocol=6 node=%d role=%s UART=%lu epoch=%lu\n",NODE_ID,role,(unsigned long)UART_BAUD,(unsigned long)epoch);
#if defined(INPUT_USB_BENCH)
  Serial.println("BENCH INPUT USB active; UART disabled");
#endif
}
void loop(){
#if NODE_ID == 3 && !defined(USB_TCP)
  serviceEthernetConfig();
#endif
  if(halted){drawDisplay();delay(10);return;}
  if(uartError){fault("UART ERROR RESTART");return;}
#if defined(INPUT_USB_BENCH)
  benchTerminal.poll();
  if(!benchTerminal.connected() && int32_t(millis()-nextBenchConnect)>=0){benchTerminal.connect(0,0);nextBenchConnect=millis()+1000;}
#endif
#if NODE_ID == 3
  serviceWms();if(halted)return;
#endif
  captureStream();receiveRadio();sendQueued();drawDisplay();delay(1);
}

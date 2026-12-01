#include <Arduino.h>
#include <SPI.h>
#include <Ethernet.h>
#include <U8g2lib.h>
U8G2_SSD1306_128X64_NONAME_F_HW_I2C oled(U8G2_R0,RST_OLED,SCL_OLED,SDA_OLED);
uint8_t mac[6];
class EchoServer : public EthernetServer {
 public: EchoServer():EthernetServer(2323){}
 void begin(uint16_t port=0) override { (void)port; EthernetServer::begin(); }
};
EchoServer echoServer;
EthernetClient echoClient;
bool detected=false,hasIp=false;
uint32_t nextDhcp=0,lastPrint=0;
void screen(const char* state){
 oled.clearBuffer();oled.setFont(u8g2_font_6x10_tf);
 oled.drawStr(0,10,"LAST ETHERNET TEST");oled.drawStr(0,24,state);
 String a=Ethernet.localIP().toString();oled.drawStr(0,38,a.c_str());
 oled.drawStr(0,52,"SPI 4/5/6 CS7 RST1");oled.sendBuffer();
}
void setup(){
 Serial.begin(115200);delay(500);
 pinMode(Vext,OUTPUT);digitalWrite(Vext,LOW);delay(100);oled.begin();
 // Keep the onboard radio deselected; this diagnostic does not transmit.
 pinMode(8,OUTPUT);digitalWrite(8,HIGH);
 pinMode(7,OUTPUT);digitalWrite(7,HIGH);
 pinMode(1,OUTPUT);digitalWrite(1,LOW);delay(10);digitalWrite(1,HIGH);delay(200);
 SPI.begin(4,5,6,7);Ethernet.init(7);
 uint64_t id=ESP.getEfuseMac();mac[0]=0x02;
 for(int i=1;i<6;i++)mac[i]=(id>>(8*(i-1)))&0xff;
 IPAddress local(169,254,5,118), zero(0,0,0,0), mask(255,255,0,0);
 Ethernet.begin(mac,local,zero,zero,mask);
 detected=Ethernet.hardwareStatus()==EthernetW5500;
 hasIp=detected; if(detected)echoServer.begin();
 Serial.println("LAST W5500 DIRECT ECHO TEST v2; SCK4 MISO5 MOSI6 CS7 RST1 INT2 unused");
 screen(detected?"W5500 OK":"W5500 NOT FOUND");
}
void loop(){
 uint32_t now=millis();
 if(detected && Ethernet.linkStatus()==LinkON && !hasIp && int32_t(now-nextDhcp)>=0){
  screen("LINK OK DHCP...");Serial.println("LINK OK; requesting DHCP (max 3s)");
  hasIp=Ethernet.begin(mac,3000,1000)==1;nextDhcp=millis()+10000;
 }
 if(detected){
  if(!echoClient || !echoClient.connected()){
   if(echoClient)echoClient.stop();
   echoClient=echoServer.accept();
   if(echoClient)Serial.println("TCP ECHO connected");
  }
  if(echoClient && echoClient.available()){
   uint8_t b[128];int n=echoClient.read(b,sizeof(b));
   if(n>0){echoClient.write(b,n);Serial.printf("TCP ECHO bytes=%d\n",n);}
  }
 }
 if(now-lastPrint>=2000){
  lastPrint=now;const char* state=!detected?"W5500 NOT FOUND":Ethernet.linkStatus()!=LinkON?"W5500 OK NO CABLE":hasIp?"ETHERNET READY":"LINK OK NO DHCP";
  Serial.printf("%s IP=%s hardware=%d link=%d\n",state,Ethernet.localIP().toString().c_str(),Ethernet.hardwareStatus(),Ethernet.linkStatus());screen(state);
 }
 delay(10);
}

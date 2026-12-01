#include <Arduino.h>
#include <U8g2lib.h>
#include <driver/pcnt.h>

// Temporary receive-only test. GPIO33 and GPIO34 are never driven as TX.
HardwareSerial rx33(1),rx34(2);
U8G2_SSD1306_128X64_NONAME_F_HW_I2C oled(U8G2_R0,RST_OLED,SCL_OLED,SDA_OLED);
struct Stats {uint32_t bytes=0,matches=0;uint8_t match=0;volatile uint32_t errors=0;};
Stats stats[2];
uint32_t baud=115200,lastStatus=0,lastDisplay=0,lastRate=0;
uint32_t rateBytes[2]={0,0},rate[2]={0,0};
char textLines[4][26]={};
uint8_t textRow=0,textCol=0;int activeRx=-1;
void appendText(uint8_t b,int index){
  activeRx=index;
  if(b=='\r')return;
  if(b=='\n' || textCol==25){
    if(textRow<3)textRow++;
    else {for(int i=0;i<3;i++)memcpy(textLines[i],textLines[i+1],26);}
    memset(textLines[textRow],0,26);textCol=0;
    if(b=='\n')return;
  }
  textLines[textRow][textCol++]=(b>=32 && b<=126)?char(b):'?';
  textLines[textRow][textCol]=0;
}
void display(){
  oled.clearBuffer();oled.setFont(u8g2_font_5x8_tf);
  char line[40];
  snprintf(line,sizeof(line),"UART %lu RX ONLY",(unsigned long)baud);oled.drawStr(0,8,line);
  snprintf(line,sizeof(line),"33:%lu 34:%lu B/s",(unsigned long)rate[0],(unsigned long)rate[1]);oled.drawStr(0,18,line);
  snprintf(line,sizeof(line),"RX:%s TOTAL:%lu",activeRx<0?"--":activeRx==0?"33":"34",(unsigned long)(stats[0].bytes+stats[1].bytes));oled.drawStr(0,28,line);
  for(int i=0;i<4;i++)oled.drawStr(0,37+i*9,textLines[i]);
  oled.sendBuffer();
}
bool counterOk[2]={false,false};
char command[32];size_t commandLen=0;
void initCounter(int gpio,pcnt_unit_t unit,int index){
  pcnt_config_t c={};c.pulse_gpio_num=gpio;c.ctrl_gpio_num=PCNT_PIN_NOT_USED;
  c.lctrl_mode=PCNT_MODE_KEEP;c.hctrl_mode=PCNT_MODE_KEEP;
  c.pos_mode=PCNT_COUNT_INC;c.neg_mode=PCNT_COUNT_INC;
  c.counter_h_lim=32767;c.counter_l_lim=-32768;c.unit=unit;c.channel=PCNT_CHANNEL_0;
  esp_err_t e=pcnt_unit_config(&c);
  if(e==ESP_OK){pcnt_counter_pause(unit);pcnt_counter_clear(unit);pcnt_counter_resume(unit);counterOk[index]=true;}
  else Serial.printf("PCNT ERROR GPIO%d code=%d\n",gpio,int(e));
}
int edges(pcnt_unit_t unit,int index){int16_t n=0;if(!counterOk[index])return -1;return pcnt_get_counter_value(unit,&n)==ESP_OK?n:-1;}
void status(){
  int a=edges(PCNT_UNIT_0,0),b=edges(PCNT_UNIT_1,1);
  Serial.printf("DIAG baud=%lu GPIO33 level=%d edges=%d bytes=%lu TEST123=%lu errors=%lu GPIO34 level=%d edges=%d bytes=%lu TEST123=%lu errors=%lu\n",
    (unsigned long)baud,digitalRead(33),a,(unsigned long)stats[0].bytes,(unsigned long)stats[0].matches,(unsigned long)stats[0].errors,
    digitalRead(34),b,(unsigned long)stats[1].bytes,(unsigned long)stats[1].matches,(unsigned long)stats[1].errors);
  display();
}
void pollRx(HardwareSerial &port,int index,int gpio){
  static const char test[]="TEST123";
  uint32_t before=stats[index].bytes;
  while(port.available()){
    int c=port.read();if(c<0)break;uint8_t b=uint8_t(c);Stats &s=stats[index];s.bytes++;appendText(b,index);
    if(b==uint8_t(test[s.match]))s.match++;else s.match=b=='T'?1:0;
    if(s.match==7){s.matches++;s.match=0;Serial.printf("UART TEST123 RECEIVED GPIO%d baud=%lu total=%lu\n",gpio,(unsigned long)baud,(unsigned long)s.bytes);}
  }
  if(stats[index].bytes!=before)Serial.printf("RX GPIO%d +%lu bytes total=%lu\n",gpio,(unsigned long)(stats[index].bytes-before),(unsigned long)stats[index].bytes);
}
void clearCounters(){
  memset(textLines,0,sizeof(textLines));textRow=0;textCol=0;activeRx=-1;
  for(int i=0;i<2;i++){rate[i]=0;rateBytes[i]=0;}lastRate=millis();
  for(int i=0;i<2;i++){stats[i].bytes=0;stats[i].matches=0;stats[i].match=0;stats[i].errors=0;}
  if(counterOk[0])pcnt_counter_clear(PCNT_UNIT_0);if(counterOk[1])pcnt_counter_clear(PCNT_UNIT_1);
}
void console(){
  while(Serial.available()){
    char c=char(Serial.read());if(c=='\r')continue;
    if(c!='\n'){if(commandLen<sizeof(command)-1)command[commandLen++]=c;continue;}
    command[commandLen]=0;commandLen=0;
    if(!strcmp(command,"BAUD9600") || !strcmp(command,"BAUD115200")){
      baud=!strcmp(command,"BAUD9600")?9600:115200;
      rx33.updateBaudRate(baud);rx34.updateBaudRate(baud);clearCounters();Serial.printf("BAUD CHANGED %lu\n",(unsigned long)baud);
    }else if(!strcmp(command,"CLEAR"))clearCounters();
    else if(strcmp(command,"STATUS"))Serial.println("COMMANDS STATUS CLEAR BAUD9600 BAUD115200");
    status();lastStatus=millis();
  }
}
void setup(){
  Serial.begin(115200);delay(300);pinMode(Vext,OUTPUT);digitalWrite(Vext,LOW);delay(100);
  oled.setBusClock(400000);oled.begin();
  rx33.setRxBufferSize(2048);rx34.setRxBufferSize(2048);
  rx33.begin(baud,SERIAL_8N1,33,-1);rx34.begin(baud,SERIAL_8N1,34,-1);
  rx33.onReceiveError([](hardwareSerial_error_t e){if(e!=UART_NO_ERROR)stats[0].errors++;});
  rx34.onReceiveError([](hardwareSerial_error_t e){if(e!=UART_NO_ERROR)stats[1].errors++;});
  initCounter(33,PCNT_UNIT_0,0);initCounter(34,PCNT_UNIT_1,1);
  Serial.printf("READY UART_DIAG RX33=%d RX34=%d BAUD=%lu TX33=OFF TX34=OFF LORA=OFF\n",int(bool(rx33)),int(bool(rx34)),(unsigned long)baud);
  status();lastStatus=millis();
}
void loop(){
  pollRx(rx33,0,33);pollRx(rx34,1,34);console();
  if(uint32_t(millis()-lastStatus)>=2000){status();lastStatus=millis();}
  uint32_t now=millis(),elapsed=now-lastRate;
  if(elapsed>=1000){
    for(int i=0;i<2;i++){rate[i]=uint32_t(uint64_t(stats[i].bytes-rateBytes[i])*1000/elapsed);rateBytes[i]=stats[i].bytes;}
    lastRate=now;
  }
  if(uint32_t(now-lastDisplay)>=200){display();lastDisplay=now;}
  delay(1);
}

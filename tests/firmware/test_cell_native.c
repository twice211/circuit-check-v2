/* Synthetic modem, synthetic ADC. No port or network opened. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../../firmware/phase1/User/cell_tuya.h"
static char out[360];static unsigned count;static int tx_good=1;static uint32_t clk;
static int cell_tx(const char *s,size_t n){assert(n<sizeof out);memcpy(out,s,n);out[n]=0;++count;return tx_good;}
static const char cfgline[]="CC1 0 1800000000 DEMODEVICE01 0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef";
static void reset(void){memset(&cell,0,sizeof cell);clk=1000;count=0;out[0]=0;tx_good=1;}
static void poll(void){cell_poll(++clk);}
static void rx(const char *s){cell_rx(s,++clk);}
static void arm(void){assert(cell_arm(cfgline,clk));assert(!cell_arm(cfgline,clk));poll();assert(!strcmp(out,"ATE0\r"));}
static void boot(int active){
 arm();rx("OK");poll();assert(!strcmp(out,"AT+QIACT?\r"));
 if(active)rx("+QIACT: 1,1,1,\"10.32.1.1\"");
 rx("OK");poll();if(!active){assert(!strcmp(out,"AT+QIACT=1\r"));rx("OK");poll();}
 for(size_t i=0;i<sizeof setup/sizeof setup[0];i++){assert(cell.stage==C_TLS);assert(strstr(out,setup[i])==out);rx("OK");poll();}
 assert(!strcmp(out,"AT+QMTOPEN=0,\"m1.tuyacn.com\",8883\r"));
}
static void online(void){
 boot(1);rx("+QMTOPEN: 0,0");assert(cell.stage==C_OPEN);rx("OK");poll();
 assert(strstr(out,"AT+QMTCONN=0,\"tuyalink_DEMODEVICE01\",\"DEMODEVICE01|signMethod=hmacSha256,timestamp=1800000000,secureMode=1,accessType=1\",") == out);
 for(size_t i=0;i<sizeof cell.auth;i++)assert(cell.auth[i]==0);
 rx("OK");assert(cell.stage==C_LOGIN);rx("+QMTCONN: 0,0,0");assert(cell.stage==C_RUN);
}
int main(void){
 reset();for(size_t i=0;i<sizeof cfgline-1;i++){char trunc[sizeof cfgline];memcpy(trunc,cfgline,i);trunc[i]=0;assert(!cell_arm(trunc,clk));}
 char bad[sizeof cfgline];strcpy(bad,cfgline);bad[4]='7';assert(!cell_arm(bad,clk));bad[4]='1';bad[18]='"';assert(!cell_arm(bad,clk));strcpy(bad,cfgline);bad[sizeof(bad)-2]='G';assert(!cell_arm(bad,clk));puts("PASS truncated/injected/invalid region or signature rejected, no UART transmission");
 reset();online();unsigned before=count;cell_sample(41,clk,1320,0);poll();assert(count==before);cell_sample(42,clk,3301,1);poll();assert(count==before);cell_sample(43,clk,0,1);clk+=760;poll();assert(count==before);puts("PASS invalid/stale/out-of-range samples never published");
 cell_sample(44,clk,1320,1);poll();assert(cell.stage==C_PROMPT);assert(strstr(out,"AT+QMTPUBEX=0,1,1,0,\"tylink/DEMODEVICE01/thing/property/report\",")==out);int len=atoi(strrchr(out,',')+1);rx(">");poll();assert(cell.stage==C_PUB && (int)strlen(out)==len);assert(strstr(out,"\"x_voltage_mv\":{\"value\":1320,")!=NULL);assert(strstr(out,"\"msgId\":\"1800000000-44\"")!=NULL);assert(!strstr(out,"delta_mv")&&!strstr(out,"DEMODEVICE"));rx("OK");assert(!cell.ackseq);rx("+QMTPUBEX: 0,1,0");assert(cell.stage==C_RUN && cell.ackseq==44 && cell.ackmv==1320);puts("PASS native TLS MQTT open/login + length-delimited PA5 1320 + matching QoS1 ack");
 before=count;cell_sample(45,clk,324,1);poll();assert(count==before);clk+=5010;poll();assert(count==before);cell_sample(46,clk,0,1);poll();rx(">");poll();assert(strstr(out,"\"value\":0"));rx("+QMTPUBEX: 0,2,0");assert(cell.ackseq==44);rx("OK");assert(cell.ackseq==46 && cell.ackmv==0);puts("PASS live second sample including 0 mV, old samples not replayed");
 rx("+QMTSTAT: 0,3");assert(cell.stage==C_FAIL);puts("PASS asynchronous link loss cannot masquerade as fresh confirmation");
 reset();boot(0);rx("OK");rx("+QMTOPEN: 0,5");assert(cell.stage==C_FAIL&&cell.ackseq==0);puts("PASS inactive PDP activation, failed TLS open stops before authentication");
 reset();boot(1);rx("OK");cell_poll(clk+121000);assert(cell.stage==C_FAIL);puts("PASS plain OK is not an open/result; explicit deadline");
 reset();online();cell_sample(5,clk,3300,1);poll();rx(">");poll();rx("OK");rx("+QMTPUBEX: 0,2,0");assert(cell.stage==C_FAIL&&!cell.ackseq);puts("PASS wrong MQTT packet id rejected");
 reset();arm();rx("OK");poll();rx("OK");poll();rx("OK");poll();assert(cell.stage==C_TLS);rx("ERROR");assert(cell.stage==C_FAIL&&!cell.auth[0]);puts("PASS unimplemented TLS checks cannot cause downgrade or expose key");
 reset();arm();tx_good=0;rx("OK");poll();assert(cell.stage==C_FAIL);puts("PASS UART send failure closes without success");
 reset();clk=UINT32_MAX-30;online();cell_sample(4,clk,650,1);poll();rx(">");poll();assert(strstr(out,"\"value\":650"));puts("PASS tick rollover");
 return 0;
}

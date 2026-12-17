/* EC200U/TuyaLink one-property state machine. No default credentials, offline
 * queues, synthetic data or software fallback to a network other than UART2. */
#ifndef CC_CELL_H
#define CC_CELL_H
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
enum { C_IDLE,C_ECHO,C_CTX,C_ACT,C_TLS,C_OPEN,C_LOGIN,C_RUN,C_PROMPT,C_PUB,C_FAIL };
static const char *const regions[]={"m1.tuyacn.com","m1.tuyaeu.com","m1.tuyaus.com","m1-ueaz.tuyaus.com","m1-weaz.tuyaeu.com","m1.tuyain.com","m1-sg.iotbing.com"};
static const char *const setup[]={
 "AT+QSSLCFG=\"sslversion\",2,3","AT+QSSLCFG=\"seclevel\",2,1",
 "AT+QSSLCFG=\"cacert\",2,\"UFS:cc-tuya-g2.pem\"","AT+QSSLCFG=\"sni\",2,1",
 "AT+QSSLCFG=\"ignorelocaltime\",2,0","AT+QSSLCFG=\"ignoreinvalidcertsign\",2,0",
 "AT+QSSLCFG=\"ignorecertitem\",2,0","AT+QSSLCFG=\"ignoremulticertchainverify\",2,0",
 "AT+QMTCFG=\"version\",0,4","AT+QMTCFG=\"keepalive\",0,60",
 "AT+QMTCFG=\"pdpcid\",0,1","AT+QMTCFG=\"send/mode\",0,0","AT+QMTCFG=\"SSL\",0,1,2"
};
typedef struct {
 uint8_t stage,failed_at,cfg,ok,urc,issued,active,region,valid;
 uint32_t epoch,boot,start,sample_tick,seq,reportseq,reportepoch,next,ackseq,ackepoch;
 uint16_t mv,reportmv,ackmv,msg;
 char id[33],auth[65],body[196];
} Cell;
static Cell cell;
static void cell_wipe(void *p,size_t n){ volatile unsigned char *v=p; while(n--) *v++=0; }
static int cc_id_char(unsigned char x){return (x>='a'&&x<='z')||(x>='A'&&x<='Z')||(x>='0'&&x<='9');}
static int cc_lhex(unsigned char x){return (x>='0'&&x<='9')||(x>='a'&&x<='f');}
static void cell_step(unsigned state){cell.stage=state;cell.ok=cell.urc=cell.issued=0;}
static void cell_fail(void){cell.failed_at=cell.stage;cell_step(C_FAIL);cell_wipe(cell.auth,sizeof(cell.auth));}
static void cell_sample(uint32_t seq,uint32_t t,unsigned mv,int valid){
 cell.seq=seq;cell.sample_tick=t;cell.mv=(uint16_t)mv;cell.valid=valid && mv<=3300;
}
static int cell_arm(const char *line,uint32_t now){
 if(cell.stage!=C_IDLE || strncmp(line,"CC1 ",4) || strlen(line)<4+2+11+9+64) return 0;
 const char *r=line+4,*t=r+2,*id=t+11,*sp=strchr(id,' ');uint32_t epoch=0;
 if(r[0]<'0'||r[0]>'6'||r[1]!=' '||t[10]!=' '||!sp||sp-id<8||sp-id>32||strlen(sp+1)!=64) return 0;
 /* 2024-01-01 through 2099-12-31; do not accept wrapping decimal input. */
 if(t[0]!='1'&&t[0]!='2'&&t[0]!='3'&&t[0]!='4')return 0;
 for(unsigned i=0;i<10;i++){if(t[i]<'0'||t[i]>'9' || epoch>(UINT32_MAX-(unsigned)(t[i]-'0'))/10)return 0;epoch=epoch*10+(t[i]-'0');}
 if(epoch<1704067200u||epoch>4102444799u)return 0;
 for(const char *p=id;p<sp;p++)if(!cc_id_char(*p))return 0;
 for(unsigned i=0;i<64;i++)if(!cc_lhex(sp[1+i]))return 0;
 cell.epoch=epoch;cell.boot=now;cell.region=(uint8_t)(*r-'0');memcpy(cell.id,id,sp-id);cell.id[sp-id]=0;
 memcpy(cell.auth,sp+1,64);cell.auth[64]=0;cell_step(C_ECHO);return 1;
}
/* Driver must take a full independent copy or synchronously transmit; no logging. */
static int cell_tx(const char *,size_t);
static void cell_poll(uint32_t now){
 char cmd[280];int n=0; unsigned timeout;
 if(cell.stage==C_IDLE||cell.stage==C_FAIL)return;
 if((uint32_t)(now-cell.boot)>=86400000u){cell_fail();return;} /* re-arm each day/reboot */
 if(cell.stage==C_RUN){
  if((int32_t)(now-cell.next)<0||!cell.valid||now-cell.sample_tick>750u)return;
  cell.reportseq=cell.seq;cell.reportmv=cell.mv;cell.reportepoch=cell.epoch+(uint32_t)(cell.sample_tick-cell.boot)/1000;
  /* If sample predates arming, wait for the next acquisition. */
  if((int32_t)(cell.sample_tick-cell.boot)<0)return;
  uint32_t sendtime=cell.epoch+(now-cell.boot)/1000;
  n=snprintf(cell.body,sizeof cell.body,"{\"msgId\":\"%lu-%lu\",\"time\":%lu,\"data\":{\"x_voltage_mv\":{\"value\":%u,\"time\":%lu}}}",(unsigned long)cell.reportepoch,(unsigned long)cell.reportseq,(unsigned long)sendtime,cell.reportmv,(unsigned long)cell.reportepoch);
  if(n<=0||(size_t)n>=sizeof cell.body){cell_fail();return;}cell.msg=cell.msg==65535?1:cell.msg+1;cell_step(C_PROMPT);
 }
 timeout=cell.stage==C_ACT?155000u:cell.stage==C_OPEN?120000u:cell.stage==C_LOGIN||cell.stage==C_PUB?60000u:8000u;
 if(cell.issued){if(now-cell.start>timeout)cell_fail();return;}
 switch(cell.stage){
 case C_ECHO:n=snprintf(cmd,sizeof cmd,"ATE0\r");break;
 case C_CTX:n=snprintf(cmd,sizeof cmd,"AT+QIACT?\r");break;
 case C_ACT:n=snprintf(cmd,sizeof cmd,"AT+QIACT=1\r");break;
 case C_TLS:n=snprintf(cmd,sizeof cmd,"%s\r",setup[cell.cfg]);break;
 case C_OPEN:n=snprintf(cmd,sizeof cmd,"AT+QMTOPEN=0,\"%s\",8883\r",regions[cell.region]);break;
 case C_LOGIN:n=snprintf(cmd,sizeof cmd,"AT+QMTCONN=0,\"tuyalink_%s\",\"%s|signMethod=hmacSha256,timestamp=%lu,secureMode=1,accessType=1\",\"%s\"\r",cell.id,cell.id,(unsigned long)cell.epoch,cell.auth);break;
 case C_PROMPT:n=snprintf(cmd,sizeof cmd,"AT+QMTPUBEX=0,%u,1,0,\"tylink/%s/thing/property/report\",%u\r",cell.msg,cell.id,(unsigned)strlen(cell.body));break;
 case C_PUB:n=snprintf(cmd,sizeof cmd,"%s",cell.body);break;
 default:cell_fail();return;
 }
 cell.issued=1;cell.start=now;
 if(n<=0||(size_t)n>=sizeof cmd||!cell_tx(cmd,n))cell_fail();
 cell_wipe(cmd,sizeof cmd);if(cell.stage==C_LOGIN)cell_wipe(cell.auth,sizeof cell.auth);
}
static void cell_rx(const char *s,uint32_t now){
 if(cell.stage==C_IDLE||cell.stage==C_FAIL)return;
 if(!strcmp(s,"ERROR")||!strncmp(s,"+CME ERROR",10)||!strncmp(s,"+CMS ERROR",10)||!strncmp(s,"+QMTSTAT: 0,",12)||!strncmp(s,"+QIURC: \"pdpdeact\"",18)){cell_fail();return;}
 if(!cell.issued)return;
 if(cell.stage==C_CTX && !strncmp(s,"+QIACT: 1,1,",12)){cell.active=1;return;}
 if(!strcmp(s,"OK"))cell.ok=1;
 else if(cell.stage==C_OPEN&&!strncmp(s,"+QMTOPEN:",9)){if(strcmp(s,"+QMTOPEN: 0,0")){cell_fail();return;}cell.urc=1;}
 else if(cell.stage==C_LOGIN&&!strncmp(s,"+QMTCONN:",9)){if(strcmp(s,"+QMTCONN: 0,0,0")){cell_fail();return;}cell.urc=1;}
 else if(cell.stage==C_PROMPT&&!strcmp(s,">")){cell_step(C_PUB);return;}
 else if(cell.stage==C_PUB&&!strncmp(s,"+QMTPUBEX:",10)){
  char expect[44];snprintf(expect,sizeof expect,"+QMTPUBEX: 0,%u,0",cell.msg);
  if(strcmp(s,expect)){cell_fail();return;}cell.urc=1;
 } else return;
 if(!cell.ok)return;
 switch(cell.stage){
 case C_ECHO:cell_step(C_CTX);break;
 case C_CTX:cell_step(cell.active?C_TLS:C_ACT);break;
 case C_ACT:cell_step(C_TLS);break;
 case C_TLS:if(++cell.cfg<sizeof(setup)/sizeof(*setup))cell_step(C_TLS);else cell_step(C_OPEN);break;
 case C_OPEN:if(cell.urc)cell_step(C_LOGIN);break;
 case C_LOGIN:if(cell.urc){cell_step(C_RUN);cell.next=now;}break;
 case C_PUB:if(cell.urc){cell.ackseq=cell.reportseq;cell.ackepoch=cell.reportepoch;cell.ackmv=cell.reportmv;cell.next=now+5000;cell_step(C_RUN);}break;
 }
}
#endif


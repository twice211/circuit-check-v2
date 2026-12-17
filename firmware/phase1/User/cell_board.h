#ifndef CC_CELL_BOARD_H
#define CC_CELL_BOARD_H
#include "cell_tuya.h"
static UART_HandleTypeDef cc_modem;
static volatile uint16_t cc_head,cc_tail;
static volatile uint8_t cc_bad;
static uint8_t cc_fifo[1024];
static unsigned cc_line_n;
static char cc_line[320];
static int cc_enabled;
/* IRQ only ingests; no credentials or raw modem RX are written to the USB console. */
void USART2_IRQHandler(void) {
 uint32_t sr=USART2->SR;
 if(sr&(USART_SR_RXNE|USART_SR_ORE|USART_SR_NE|USART_SR_FE|USART_SR_PE)){
   uint8_t c=(uint8_t)USART2->DR;
   if(sr&(USART_SR_ORE|USART_SR_NE|USART_SR_FE|USART_SR_PE))cc_bad=1;
   if(sr&USART_SR_RXNE){unsigned next=(cc_head+1u)&1023u;if(next==cc_tail)cc_bad=1;else {cc_fifo[cc_head]=c;cc_head=next;}}
 }
}
static int cell_tx(const char *s,size_t n){
 return HAL_UART_Transmit(&cc_modem,(uint8_t*)s,(uint16_t)n,40)==HAL_OK;
}
static void cell_board_init(void){
 GPIO_InitTypeDef gpio={0};__HAL_RCC_GPIOA_CLK_ENABLE();__HAL_RCC_USART2_CLK_ENABLE();
 gpio.Pin=GPIO_PIN_2|GPIO_PIN_3;gpio.Mode=GPIO_MODE_AF_PP;gpio.Pull=GPIO_PULLUP;gpio.Speed=GPIO_SPEED_FREQ_HIGH;gpio.Alternate=GPIO_AF7_USART2;HAL_GPIO_Init(GPIOA,&gpio);
 cc_modem.Instance=USART2;cc_modem.Init.BaudRate=115200;cc_modem.Init.WordLength=UART_WORDLENGTH_8B;
 cc_modem.Init.StopBits=UART_STOPBITS_1;cc_modem.Init.Parity=UART_PARITY_NONE;cc_modem.Init.HwFlowCtl=UART_HWCONTROL_NONE;cc_modem.Init.Mode=UART_MODE_TX_RX;
 if(HAL_UART_Init(&cc_modem)!=HAL_OK){cell_fail();return;}
 (void)USART2->SR;(void)USART2->DR;
 HAL_NVIC_SetPriority(USART2_IRQn,4,0);HAL_NVIC_EnableIRQ(USART2_IRQn);
 SET_BIT(USART2->CR1,USART_CR1_RXNEIE);cc_enabled=1;
}
static void cell_board_poll(void){
 uint32_t now=HAL_GetTick();
 if(!cc_enabled)return;
 /* The original buffered USART1 ISR marks a complete CR/LF record. */
 uint32_t pm=__get_PRIMASK();__disable_irq();
 uint16_t flag=g_usart_rx_sta;
 if(flag&0x8000u){
  char v[USART_REC_LEN];unsigned n=flag&0x3fffu;if(n>=sizeof v)n=0;
  memcpy(v,g_usart_rx_buf,n);v[n]=0;cell_wipe(g_usart_rx_buf,sizeof g_usart_rx_buf);
  g_usart_rx_sta=0;__set_PRIMASK(pm);
  (void)cell_arm(v,now);cell_wipe(v,sizeof v);
 }else __set_PRIMASK(pm);
 if(cc_bad){cc_bad=0;if(cell.stage!=C_IDLE)cell_fail();cc_line_n=0;}
 for(unsigned budget=0;cc_tail!=cc_head && budget<1024;budget++){
  unsigned char c=cc_fifo[cc_tail];cc_tail=(cc_tail+1u)&1023u;
  if(c=='>' && !cc_line_n && cell.stage==C_PROMPT){cell_rx(">",now);continue;}
  if(c=='\r'||c=='\n'){if(cc_line_n){cc_line[cc_line_n]=0;cell_rx(cc_line,now);cc_line_n=0;}continue;}
  if(c==' '&&!cc_line_n)continue;
  if(cc_line_n+1<sizeof cc_line)cc_line[cc_line_n++]=(char)c;
  else {cc_line_n=0;if(cell.stage!=C_IDLE)cell_fail();}
 }
 cell_poll(now);
}
#endif


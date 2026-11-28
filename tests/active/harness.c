/* Functional tests of the owner's real runtime_rtos.c on official FreeRTOS
 * POSIX port. GPIO, I2C, UART, time and NVM are host adapters. No MCU timing,
 * ARM stack usage, peripheral behavior or physical power-cut is claimed. */
#define _POSIX_C_SOURCE 200809L
#include "FreeRTOS.h"
#include "task.h"
#include "board.h"
#include "instrument.h"
#include "rtos.h"
#include "vend.h"
#include "audit.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <time.h>
uint32_t SystemCoreClock=48000000;
volatile unsigned vg_os_running;
static uint64_t origin;
static char output[1000000];static unsigned used;
static char rx[2048];static unsigned rxin,rxout;
static uint32_t edge[128];static unsigned ein,eout;
static bool pir_level;
static uint16_t adc=3938;
static int32_t mg[3]={0,0,1000};
static uint8_t nvm[4096];
static bool fail_program;
static uint32_t switches,host_ore,host_drop;
static uint64_t now_ns(void) {struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return (uint64_t)t.tv_sec*1000000000ULL+t.tv_nsec;}
uint32_t vg_now(void) {return (uint32_t)((now_ns()-origin)/1000);}
uint32_t vg_millis(void) {return vg_now()/1000;}
uint32_t HAL_GetTick(void) {return vg_millis();}
void vg_clock_init(void) {}
void vg_stack_paint(void) {}
unsigned vg_stack_used(void) {return 0;}
vg_heap_t vg_heap_read(void) {return (vg_heap_t){0,0,0};}
void vg_probe(unsigned pin,bool high) {(void)pin;(void)high;}
static bool nread(void *c,uint32_t off,uint8_t *b,size_t n) {(void)c;if(off+n>4096)return false;memcpy(b,nvm+off,n);return true;}
static bool nerase(void *c,unsigned page) {(void)c;if(page>1)return false;memset(nvm+page*2048,255,2048);return true;}
static bool nprogram(void *c,uint32_t off,const uint8_t *b,size_t n)
{(void)c;if(fail_program||off+n>4096||n!=8)return false;for(size_t i=0;i<n;++i)if((nvm[off+i]&b[i])!=b[i])return false;memcpy(nvm+off,b,n);return true;}
vg_nvm_t vg_internal_flash(void) {return (vg_nvm_t){0,nread,nerase,nprogram};}
static bus_result_t read_reg(void *c,uint8_t addr,uint8_t reg,uint8_t *b,size_t n)
{
 (void)c;if(addr!=0x68)return BUS_NACK;
 memset(b,0,n);
 if(reg==0x75&&n==1){b[0]=0x68;return BUS_OK;}
 if(reg==0x3b&&n==6)for(unsigned i=0;i<3;++i){int16_t raw=(int16_t)(mg[i]*16384/1000);b[2*i]=(uint16_t)raw>>8;b[2*i+1]=(uint8_t)raw;}
 return BUS_OK;
}
static bus_result_t write_reg(void *c,uint8_t a,uint8_t reg,const uint8_t *b,size_t n) {(void)c;(void)reg;(void)b;(void)n;return a==0x68?BUS_OK:BUS_NACK;}
register_bus_t board_bus(void) {return (register_bus_t){0,read_reg,write_reg};}
bool board_light(uint16_t *counts) {*counts=adc;return true;}
bool board_customer(void) {return pir_level;}
void board_console_start(void) {}
int board_console_putchar(int ch) {assert(used+1<sizeof(output));output[used++]=(char)ch;output[used]=0;return ch;}
void board_tx_stats(uint32_t *a,uint32_t *b) {*a=*b=0;}
bool board_console_timed(char *c,uint32_t *us) {if(rxin==rxout)return false;*c=rx[rxout++%sizeof(rx)];*us=vg_now();return true;}
bool board_console_byte(char *c) {uint32_t unused;return board_console_timed(c,&unused);}
bool board_customer_event(uint32_t *us) {if(ein==eout)return false;*us=edge[eout++%128];return true;}
void board_rx_stats(uint32_t *a,uint32_t *b,uint32_t *c) {*a=host_drop;*b=host_ore;*c=0;}
void board_console_discard(void) {rxout=rxin;}
static unsigned beats;
void board_heartbeat(void) {++beats;}
void vg_trace_in(void *task) {(void)task;++switches;}
void vg_trace_out(void *task) {(void)task;}
void vg_trace_freeze(void) {}
void vg_handoff_begin(void) {}
void vg_handoff_receive(void) {}
void vg_os_isr_sample(unsigned elapsed_us) {(void)elapsed_us;}
uint32_t board_customer_irq_time(void) {return 0;}
static unsigned os_reports;
void vg_os_report(void) {++os_reports;}
void vg_os_window_begin(void) {}
void vg_os_window_end(void) {}
void vg_os_command(const char *c) {(void)c;}
void vg_rtos_assert(const char *file,unsigned line) {fprintf(stderr,"HOST ASSERT %s:%u\n",file,line);abort();}
void vApplicationMallocFailedHook(void) {fputs("HOST malloc_failed\n",stderr);abort();}
void vApplicationStackOverflowHook(TaskHandle_t t,char *n) {(void)t;fprintf(stderr,"HOST stack hook %s\n",n);abort();}
static unsigned count(const char *text) {unsigned n=0;const char *at=output;while((at=strstr(at,text))){++n;at+=strlen(text);}return n;}
static void wait_ms(unsigned ms) {vTaskDelay(pdMS_TO_TICKS(ms));}
static void command(const char *c)
{for(;*c;++c){assert(rxin-rxout<sizeof(rx));rx[rxin++%sizeof(rx)]=*c;}rx[rxin++%sizeof(rx)]='\n';wait_ms(30);}
static void pir(bool high)
{
 if(high && !pir_level){Message *m=message(PIR);deliver(RULES,m);}
 pir_level=high;
}
static uint8_t bus_bytes[6];
static bool force_timeout;
static mpu_result_t bus_status;
void bus_begin(uint8_t a,uint8_t reg,unsigned n,bool read,uint8_t value)
{
 bus_result_t result=read?read_reg(NULL,a,reg,bus_bytes,n):write_reg(NULL,a,reg,&value,1);
 bus_status=result==BUS_OK?MPU_OK:MPU_NACK;
}
bool bus_finished(void){return !force_timeout;}
mpu_result_t bus_result(uint8_t *bytes){memcpy(bytes,bus_bytes,sizeof(bus_bytes));return force_timeout?MPU_TIMEOUT:bus_status;}
void bus_cancel(void){}
void light_start(void){}
bool light_finish(uint16_t *p){*p=adc;return true;}
bool flash_launch(unsigned off,const uint8_t *b,bool erase){return erase?nerase(NULL,off/2048):nprogram(NULL,off,b,8);}
int flash_check(void){return 1;}
unsigned tx_space(void){return 1023;}
unsigned tx_lost(void){return 0;}
int vend_putchar(int ch){return board_console_putchar(ch);}
static void require(bool condition,const char *name)
{if(!condition){fprintf(stderr,"FAIL HOST RTOS: %s ticks=%lu time=%u rx=%u/%u UART=%u switches=%u beats=%u\n",name,xTaskGetTickCount(),vg_millis(),rxout,rxin,used,switches,beats);for(unsigned i=0;i<4;++i)fprintf(stderr,"%s queue=%lu peak=%u\n",vend_names[i],uxQueueMessagesWaiting(vend_actors[i]->super.eQueue),vend_high(i));fwrite(output,1,used,stderr);abort();}fprintf(stderr,"PASS HOST RTOS: %s\n",name);}
static void exercise(void *arg)
{
 (void)arg;wait_ms(1300);command("status");
 require(strstr(output,"calibrated=1 light_ready=1")!=0,"real RTOS tasks complete independent IMU and ADC calibration");
 command("measure on");unsigned report0=os_reports;command("memory");bool no_walk=os_reports==report0;
 unsigned buyers=count("VG EVENT ");unsigned alarms=count("category=ALARM");
 pir(true);for(unsigned i=0;i<5;++i){wait_ms(10);pir(true);}pir(false);wait_ms(20);
 require(count("event=CUSTOMER_DETECTED")==1&&count("category=ALARM")==alarms,"held-high customer creates one INFO and no alarm");
 command("service");adc=500;wait_ms(550);
 require(count("event=SERVICE_ACCESS")==1&&count("category=ALARM")==alarms,"service light opening is INFO");
 mg[2]=1800;wait_ms(40);mg[2]=1000;wait_ms(350);
 require(count("event=IMPACT_ALARM")==1,"impact remains ALARM in service mode");
 adc=3938;wait_ms(550);command("guard");
 unsigned before_pir=count("event=CUSTOMER_DETECTED"),before_impact=count("event=IMPACT_ALARM");
 adc=500;mg[2]=1800;pir(true);wait_ms(40);mg[2]=1000;pir(false);wait_ms(550);
 require(count("event=CUSTOMER_DETECTED")==before_pir+1&&count("event=IMPACT_ALARM")==before_impact+1&&count("event=SERVICE_OPEN_SUSPECTED")==1,"PIR, impact and light conditions preserve all three independent events in guard");
 vg_audit_t scan;bool valid=vg_audit_open(&scan,vg_internal_flash());
 require(valid&&scan.valid>0&&scan.damaged==0,"real audit module persists CRC-valid records through host NVM adapter");
 command("mpu 69");wait_ms(1100);
 unsigned faults=count("event=MPU_FAILED"),impacts=count("event=IMPACT_ALARM");
 fail_program=true;
 before_pir=count("event=CUSTOMER_DETECTED");
 for(unsigned i=0;i<32;++i){pir(true);wait_ms(12);pir(false);wait_ms(12);}
 adc=3938;wait_ms(550);adc=500;wait_ms(550);
 require(count("event=MPU_FAILED")==faults&&faults==1&&count("event=IMPACT_ALARM")==impacts,"MPU NACK is one FAULT without a fabricated impact");
 require(count("event=CUSTOMER_DETECTED")==before_pir+32&&count("event=SERVICE_OPEN_SUSPECTED")>=2,"PIR and ADC keep working during simultaneous MPU and writer faults");
 command("mpu 68");wait_ms(1250);command("status");
 require(count("event=MPU_RECOVERED")==1&&count("event=BACKGROUND_READY")==2,"MPU recovers and recalibrates on the real RTOS scheduler");
 /* Same three physical conditions, with access authorized. */
 adc=3938;wait_ms(650);command("service");wait_ms(100);
 unsigned initial_customer=count("event=CUSTOMER_DETECTED"),initial_access=count("event=SERVICE_ACCESS");
 unsigned initial_impacts=count("event=IMPACT_ALARM");adc=450;mg[2]=1800;pir(true);
 wait_ms(50);pir(false);mg[2]=1000;wait_ms(650);
 require(count("event=CUSTOMER_DETECTED")==initial_customer+1 && count("event=SERVICE_ACCESS")==initial_access+1 && count("event=IMPACT_ALARM")==initial_impacts+1,"service combination retains all three events");
 command("guard");unsigned mode_changes=count("event=MODE_CHANGED");++host_ore;++host_drop;
 wait_ms(15);command("service");
 require(count("event=MODE_CHANGED")==mode_changes && strstr(output,"result=DISCARDED"),"RX gap discards damaged command through delimiter");
 command("service");require(count("event=MODE_CHANGED")==mode_changes+1,"first clean line after gap accepted");
 command("stats");
 command("memory");
 require(no_walk && beats>0,"heartbeat and memory command");
 command("journal");wait_ms(200);command("durable");wait_ms(200);
 require(strstr(output,"VG DONE op=journal")&&strstr(output,"VG DONE op=durable")&&strstr(output,"VG PERSISTED"),"paced exports from both owners complete");
 command("QSTAT");command("STACK");command("probe");
 require(strstr(output,"pool_min=")&&strstr(output,"addr=0x68 id=0x68 result=OK"),"pool diagnostics and bus reply");
 force_timeout=true;wait_ms(200);force_timeout=false;wait_ms(2300);
 require(count("event=MPU_FAILED")>=2 && count("event=MPU_RECOVERED")>=2,"bus timeout and automatic recovery");
 require(strstr(output,"audit_failed=1")!=0,"writer failure is counted");
 const char *dropped=strstr(output,"audit_dropped=");
 require(dropped&&strtoul(dropped+14,0,10)>0,"finite audit queue exposes dropped records during a sustained storage fault");
 require(switches>1000&&buyers>=2,"host kernel executed thousands of real context switches");
 fwrite(output,1,used,stdout);fprintf(stderr,"HOST ONLY: official POSIX port; all peripheral/NVM adapters were fake. No ARM timing or hardware claims.\n");fflush(stdout);exit(0);
}
#include "diagnostics.inc"
int main(void)
{diagnostic=getenv("VG_DIAGNOSTIC");
 if(diagnostic && !strncmp(diagnostic,"pool-",5))pool_experiment();
 origin=now_ns();memset(nvm,255,sizeof(nvm));if(diagnostic && !strncmp(diagnostic,"mutex",5))experimental_lock=xSemaphoreCreateMutexStatic(&lock_memory);
 static StaticTask_t medium;static StackType_t medium_stack[512];
 if(diagnostic && strstr(diagnostic,"inversion"))xTaskCreateStatic(medium_task,"Medium",512,0,3,medium_stack,&medium);
 static StaticTask_t t;static StackType_t stack[1024];configASSERT(xTaskCreateStatic(diagnostic?diagnostic_task:exercise,"test",1024,0,5,stack,&t));vendguard_start();return 2;}

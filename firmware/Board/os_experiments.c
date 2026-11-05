/* Deliberate fault/OS experiments, separate from the product ELF. */
#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"
#include "semphr.h"
#include "board.h"
#include "rtos.h"
#include "instrument.h"
#include "cadence.h"
#include <stdio.h>
#ifndef VG_EXPERIMENT
#define VG_EXPERIMENT 1
#endif
static TaskHandle_t high_handle,mid_handle,low_handle;
static SemaphoreHandle_t locks[2];
static volatile unsigned mode;
static volatile uint32_t low_steps,mid_steps;
static uint32_t notify_started;
static vg_span_t handoff;
static TaskStatus_t starvation_states[4];
static uint32_t idle_runtime(void)
{
  unsigned n=uxTaskGetSystemState(starvation_states,4,0);
  for(unsigned i=0;i<n;++i)
    if(starvation_states[i].uxCurrentPriority==0)return starvation_states[i].ulRunTimeCounter;
  configASSERT(0);return 0;
}
static void spin(uint32_t us)
{uint32_t start=vg_now();while((uint32_t)(vg_now()-start)<us) {__asm volatile("nop");}}
static void mid(void *p)
{(void)p;for(;;){ulTaskNotifyTake(pdTRUE,portMAX_DELAY);spin(20000);++mid_steps;}}
__attribute__((noinline)) static void overflow(unsigned depth)
{
  volatile unsigned frame[32];for(unsigned i=0;i<32;++i)frame[i]=depth+i;
  if(depth)overflow(depth-1);else vTaskDelay(1);
  if(frame[1]==0xffffffffU)low_steps++;
}
static void low(void *p)
{
  (void)p;
  if(VG_EXPERIMENT==2) {vTaskDelay(10);overflow(4);printf("STACK test_returned\r\n");}
  for(;;){
    ulTaskNotifyTake(pdTRUE,portMAX_DELAY);
    if(VG_EXPERIMENT==1) {
      xSemaphoreTake(locks[mode],portMAX_DELAY);
      notify_started=vg_now();xTaskNotifyGive(high_handle);
      spin(5000);xSemaphoreGive(locks[mode]);
    }
    ++low_steps;
  }
}
static void report_span(const char *name,const vg_span_t *s)
{printf("EXPERIMENT name=%s n=%lu min_us=%lu avg_us=%lu max_us=%lu\r\n",name,(unsigned long)s->n,(unsigned long)s->min,(unsigned long)(s->n?s->sum/s->n:0),(unsigned long)s->max);}
static void high(void *p)
{
  (void)p;vTaskDelay(pdMS_TO_TICKS(30));
  if(VG_EXPERIMENT==1) {
    for(mode=0;mode<2;++mode) {
      vg_span_t wait={0};
      for(unsigned trial=0;trial<30;++trial) {
        xTaskNotifyGive(low_handle);ulTaskNotifyTake(pdTRUE,portMAX_DELAY);
        vg_span_add(&handoff,vg_now()-notify_started);
        xTaskNotifyGive(mid_handle);
        uint32_t start=vg_now();xSemaphoreTake(locks[mode],portMAX_DELAY);
        vg_span_add(&wait,vg_now()-start);xSemaphoreGive(locks[mode]);
        vTaskDelay(pdMS_TO_TICKS(30));
      }
      report_span(mode?"binary_wait":"mutex_wait",&wait);
    }
    report_span("notification_handoff",&handoff);
  } else if(VG_EXPERIMENT==3) {
    for(unsigned trial=0;trial<30;++trial) {
      xTaskNotifyGive(low_handle);xTaskNotifyGive(mid_handle);
      uint32_t idle0=idle_runtime();
      uint32_t low0=low_steps,mid0=mid_steps,start=vg_now();
      spin(100000);
      uint32_t elapsed=vg_now()-start,idle_delta=idle_runtime()-idle0;
      printf("STARVE trial=%u elapsed_us=%lu low_delta=%lu mid_delta=%lu idle_runtime_delta_us=%lu\r\n",trial,(unsigned long)elapsed,(unsigned long)(low_steps-low0),(unsigned long)(mid_steps-mid0),(unsigned long)idle_delta);
      vTaskDelay(pdMS_TO_TICKS(30));
    }
  } else if(VG_EXPERIMENT==4) {
    QueueHandle_t q=xQueueCreate(4,sizeof(uint32_t));configASSERT(q);
    uint32_t lost=0,received=0;
    vg_span_t timeout={0};
    for(unsigned trial=0;trial<30;++trial) {
      uint32_t v=trial;
      for(unsigned i=0;i<100;++i)if(xQueueSend(q,&v,0)!=pdTRUE)++lost;
      uint32_t start=vg_now();BaseType_t sent=xQueueSend(q,&v,pdMS_TO_TICKS(5));
      vg_span_add(&timeout,vg_now()-start);configASSERT(sent==pdFALSE);
      while(xQueueReceive(q,&v,0)==pdTRUE)++received;
    }
    printf("QUEUE trials=30 sent=3000 received=%lu dropped=%lu extra_timeouts=30 capacity=4\r\n",(unsigned long)received,(unsigned long)lost);report_span("queue_timeout",&timeout);
  }
  vg_os_report();printf("EXPERIMENT DONE id=%u\r\n",VG_EXPERIMENT);
  for(;;)vTaskDelay(portMAX_DELAY);
}
void vg_customer_wake(void) {}
void vg_os_start(void) {}
void vendguard_poll(void) {}
void vendguard_start(void)
{
  board_console_start();printf("OS_EXPERIMENT id=%u tick=%u stack_check=%u heap=%u\r\n",VG_EXPERIMENT,configTICK_RATE_HZ,configCHECK_FOR_STACK_OVERFLOW,configTOTAL_HEAP_SIZE);
  locks[0]=xSemaphoreCreateMutex();locks[1]=xSemaphoreCreateBinary();configASSERT(locks[0]&&locks[1]);xSemaphoreGive(locks[1]);
  configASSERT(xTaskCreate(low,"low",VG_EXPERIMENT==2?64:192,0,1,&low_handle)==pdPASS);
  configASSERT(xTaskCreate(mid,"medium",128,0,3,&mid_handle)==pdPASS);
  configASSERT(xTaskCreate(high,"high",256,0,4,&high_handle)==pdPASS);
  vg_os_running=1;vTaskStartScheduler();vg_rtos_assert("scheduler",0);
}

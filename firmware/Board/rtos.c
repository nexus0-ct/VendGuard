#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"
#include "rtos.h"
#ifdef VG_QP
#define xPortGetFreeHeapSize() 0U
#define xPortGetMinimumEverFreeHeapSize() 0U
#undef configTOTAL_HEAP_SIZE
#define configTOTAL_HEAP_SIZE 0U
#endif
#include "instrument.h"
#include "cadence.h"
#include "main.h"
#include "board.h"
#include <stdio.h>
#include <string.h>
volatile unsigned vg_os_running;
static vg_span_t tick_cost, handoff_cost, isr_cost, window_isr;
static uint32_t handoff_started;
static uint32_t switches, tick_wrapped;
typedef struct { uint32_t us; void *task; } trace_t;
static trace_t trace[48];
static unsigned trace_head,trace_count;
static bool trace_enabled=true;
static TaskStatus_t states[5];
static TaskHandle_t start_handles[5];
static uint32_t start_runtime[5], start_total, window_total;
static unsigned state_count;
static bool window_valid;
static vg_span_t window_tick;
static uint32_t window_switches, window_tick_wrapped;
void vg_os_window_begin(void)
{
  window_valid=false;
  /* measure_start suspends scheduling while resetting the product counters.
   * uxTaskGetSystemState supports nested suspension; only pre-start is invalid. */
  if(xTaskGetSchedulerState()==taskSCHEDULER_NOT_STARTED)return;
  unsigned n=uxTaskGetSystemState(states,5,&start_total);
  for(unsigned i=0;i<n;++i){start_handles[i]=states[i].xHandle;start_runtime[i]=states[i].ulRunTimeCounter;}
  taskENTER_CRITICAL();
  memset(&tick_cost,0,sizeof(tick_cost));memset(&isr_cost,0,sizeof(isr_cost));switches=0;tick_wrapped=0;
  trace_head=trace_count=0;trace_enabled=true;
  taskEXIT_CRITICAL();
}
void vg_os_window_end(void)
{
  uint32_t total;
  state_count=uxTaskGetSystemState(states,5,&total);
  window_total=total-start_total;
  for(unsigned i=0;i<state_count;++i)
    for(unsigned j=0;j<5;++j)
      if(states[i].xHandle==start_handles[j]){states[i].ulRunTimeCounter-=start_runtime[j];break;}
  taskENTER_CRITICAL();window_tick=tick_cost;window_isr=isr_cost;window_switches=switches;window_tick_wrapped=tick_wrapped;taskEXIT_CRITICAL();
  window_valid=true;
}
void vg_trace_in(void *task)
{
  ++switches;
  if(trace_enabled) {
    trace[trace_head]=(trace_t){HAL_GetTick()*1000U,task};
    trace_head=(trace_head+1)%48;
    if(trace_count<48)++trace_count;
  }
}
void vg_trace_freeze(void) {trace_enabled=false;}
void vg_trace_out(void *task) {(void)task;}
void vg_handoff_begin(void) {handoff_started=vg_now();}
void vg_handoff_receive(void)
{
  if(handoff_started) {vg_span_add(&handoff_cost,vg_now()-handoff_started);handoff_started=0;}
}
void vg_os_isr_sample(unsigned elapsed_us) {vg_span_add(&isr_cost,elapsed_us);}
void vg_os_report(void)
{
  uint32_t total;
  unsigned n;
  if(window_valid){n=state_count;total=window_total;}
  else n=uxTaskGetSystemState(states,5,&total);
  const vg_span_t *tick=window_valid?&window_tick:&tick_cost;
  const vg_span_t *isr=window_valid?&window_isr:&isr_cost;
  uint32_t count_switches=window_valid?window_switches:switches;
  printf("OS_SCOPE tasks=%s timer=HAL_ms_scaled_1000 runtime_resolution_us=1000 trace_resolution_us=1000 runtime_includes_ISR_attribution=1\r\n",window_valid?"measurement_window":"since_boot");
  printf("OS kernel=11.2.0 port=ARM_CM0 tick_hz=%u heap_total=%u free=%u min_free=%u switches=%lu event_queue_policy=drop_new\r\n",configTICK_RATE_HZ,configTOTAL_HEAP_SIZE,(unsigned)xPortGetFreeHeapSize(),(unsigned)xPortGetMinimumEverFreeHeapSize(),(unsigned long)count_switches);
  for(unsigned i=0;i<n;++i)
    printf("TASK name=%s handle=%p priority=%u runtime_us=%lu total_us=%lu free_min_bytes=%u state=%u\r\n",states[i].pcTaskName,(void *)states[i].xHandle,(unsigned)states[i].uxCurrentPriority,(unsigned long)states[i].ulRunTimeCounter,(unsigned long)total,(unsigned)states[i].usStackHighWaterMark*4,(unsigned)states[i].eCurrentState);
  printf("OS_COST tick_n=%lu tick_min_us=%lu tick_avg_us=%lu tick_max_us=%lu tick_sum_us=%lu handoff_n=%lu handoff_min_us=%lu handoff_avg_us=%lu handoff_max_us=%lu\r\n",(unsigned long)tick->n,(unsigned long)tick->min,(unsigned long)(tick->n?tick->sum/tick->n:0),(unsigned long)tick->max,(unsigned long)tick->sum,(unsigned long)handoff_cost.n,(unsigned long)handoff_cost.min,(unsigned long)(handoff_cost.n?handoff_cost.sum/handoff_cost.n:0),(unsigned long)handoff_cost.max);
  printf("OS_TICK_CLOCK timer=SysTick_VAL tick_wrapped=%lu\r\n",(unsigned long)(window_valid?window_tick_wrapped:tick_wrapped));
  printf("OS_ISR n=%lu min_us=%lu avg_us=%lu max_us=%lu start=EXTI_entry_before_HAL end=FIFO_dequeue_before_rule\r\n",(unsigned long)isr->n,(unsigned long)isr->min,(unsigned long)(isr->n?isr->sum/isr->n:0),(unsigned long)isr->max);
}
void vg_os_command(const char *command)
{
  if(!strcmp(command,"trace")) {
    trace_enabled=false;
    for(unsigned i=0;i<trace_count;++i) {trace_t t=trace[(trace_head+48-trace_count+i)%48];printf("TRACE us=%lu task=%p\r\n",(unsigned long)t.us,t.task);}
  } else if(!strcmp(command,"trace on")) {trace_count=trace_head=0;trace_enabled=true;}
  else if(!strcmp(command,"heap"))
    printf("OS_HEAP total=%u free=%u min_free=%u\r\n",configTOTAL_HEAP_SIZE,(unsigned)xPortGetFreeHeapSize(),(unsigned)xPortGetMinimumEverFreeHeapSize());
  else printf("OS unknown\r\n");
}
static void fatal(const char *message)
{
  __disable_irq();
  while(*message) {
    unsigned budget=100000;
    while(!(USART2->ISR&USART_ISR_TXE_TXFNF)&&--budget) {}
    if(budget)USART2->TDR=(uint8_t)*message;
    /* Fatal hooks run with IRQs masked. Pace the known UART frame using the
     * still-running SysTick counter, without HAL timeout or kernel services. */
    uint32_t remaining=SystemCoreClock/1000000U*88U, previous=SysTick->VAL;
    while(remaining) {
      uint32_t current=SysTick->VAL;
      uint32_t elapsed=previous>=current?previous-current:previous+SysTick->LOAD+1U-current;
      if(elapsed>=remaining)break;
      remaining-=elapsed;previous=current;
    }
    ++message;
  }
  for(;;) {}
}
const char *volatile vg_assert_file;
volatile unsigned vg_assert_line;
void vg_rtos_assert(const char *file,unsigned line)
{vg_assert_file=file;vg_assert_line=line;fatal("FATAL assert\r\n");}
void vApplicationStackOverflowHook(TaskHandle_t task,char *name)
{(void)task;(void)name;fatal("FATAL stack_overflow\r\n");}
void vApplicationMallocFailedHook(void) {fatal("FATAL malloc_failed\r\n");}
/* HAL tick is advanced by a dedicated TIM14 update IRQ; SysTick belongs to the OS. */
#undef SysTick_Handler
void vg_kernel_systick(void);
void SysTick_Handler(void)
{
  if(!vg_os_running) {
#if !defined(VG_HAL_TIM3_COMPARE) && !defined(VG_HAL_TIM14)
    HAL_IncTick();
#else
#ifdef VG_HAL_TIM14
    if(!(TIM14->CR1&TIM_CR1_CEN))HAL_IncTick();
#else
    if(!(TIM3->CR1&TIM_CR1_CEN))HAL_IncTick();
#endif
#endif
    return;
  }
  (void)SysTick->CTRL; /* clear COUNTFLAG; reject a wrapped cost sample */
  uint32_t start=SysTick->VAL;
#if !defined(VG_HAL_TIM3_COMPARE) && !defined(VG_HAL_TIM14)
  uwTick+=1000U/configTICK_RATE_HZ;
#endif
  vg_kernel_systick();
  uint32_t finish=SysTick->VAL;
  if(SysTick->CTRL&SysTick_CTRL_COUNTFLAG_Msk)++tick_wrapped;
  else if(start>=finish)vg_span_add(&tick_cost,(start-finish)/(SystemCoreClock/1000000U));
}

#ifndef FREERTOS_CONFIG_H
#define FREERTOS_CONFIG_H
#include <stdint.h>
extern uint32_t SystemCoreClock;
void vg_rtos_assert(const char *, unsigned);
uint32_t vg_now(void);
uint32_t HAL_GetTick(void);
void vg_trace_in(void *);
void vg_trace_out(void *);
#define configENABLE_MPU 0
#define configUSE_PREEMPTION 1
#define configUSE_TIME_SLICING 1
#define configCPU_CLOCK_HZ SystemCoreClock
#ifndef VG_TICK_HZ
#define VG_TICK_HZ 1000
#endif
#define configTICK_RATE_HZ VG_TICK_HZ
#define configMAX_PRIORITIES 6
#define configMINIMAL_STACK_SIZE 96
#define configMAX_TASK_NAME_LEN 12
#define configTICK_TYPE_WIDTH_IN_BITS TICK_TYPE_WIDTH_32_BITS
#define configIDLE_SHOULD_YIELD 1
#define configUSE_MUTEXES 1
#define configUSE_RECURSIVE_MUTEXES 0
#define configUSE_COUNTING_SEMAPHORES 0
#define configUSE_TASK_NOTIFICATIONS 1
#ifdef VG_QP
void vend_queue_receive(void const *,unsigned);
#define traceQUEUE_RECEIVE(q) vend_queue_receive((q),(unsigned)(q)->uxMessagesWaiting)
#define configSUPPORT_STATIC_ALLOCATION 1
#define configSUPPORT_DYNAMIC_ALLOCATION 0
#define configUSE_TICK_HOOK 1
#else
#define configUSE_TICK_HOOK 0
#define configSUPPORT_STATIC_ALLOCATION 0
#define configSUPPORT_DYNAMIC_ALLOCATION 1
#endif
#ifndef VG_HEAP_BYTES
#define VG_HEAP_BYTES 5120
#endif
#define configTOTAL_HEAP_SIZE VG_HEAP_BYTES
#define configUSE_MALLOC_FAILED_HOOK 1
#ifndef VG_STACK_CHECK
#define VG_STACK_CHECK 2
#endif
#define configCHECK_FOR_STACK_OVERFLOW VG_STACK_CHECK
#ifdef VG_QP
#define configUSE_IDLE_HOOK 1
#else
#define configUSE_IDLE_HOOK 0
#endif
#define configUSE_TIMERS 0
#define configUSE_TRACE_FACILITY 1
#define configGENERATE_RUN_TIME_STATS 1
#define configUSE_STATS_FORMATTING_FUNCTIONS 0
#define portCONFIGURE_TIMER_FOR_RUN_TIME_STATS() ((void)0)
#define portGET_RUN_TIME_COUNTER_VALUE() (HAL_GetTick()*1000U)
#define configRUN_TIME_COUNTER_TYPE uint32_t
#define traceTASK_SWITCHED_IN() vg_trace_in((void *)pxCurrentTCB)
#define traceTASK_SWITCHED_OUT() vg_trace_out((void *)pxCurrentTCB)
#define configCHECK_HANDLER_INSTALLATION 1
#define INCLUDE_vTaskDelay 1
#define INCLUDE_xTaskDelayUntil 1
#define INCLUDE_vTaskSuspend 1
#define INCLUDE_uxTaskGetStackHighWaterMark 1
#define INCLUDE_xTaskGetSchedulerState 1
#define INCLUDE_vTaskPrioritySet 1
#define INCLUDE_uxTaskPriorityGet 1
#define configASSERT(x) do { if (!(x)) vg_rtos_assert(__FILE__,__LINE__); } while (0)
#endif

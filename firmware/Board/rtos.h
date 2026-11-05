#ifndef VG_RTOS_H
#define VG_RTOS_H
extern volatile unsigned vg_os_running;
void vg_customer_wake(void);
void vg_handoff_receive(void);
void vg_handoff_begin(void);
void vg_os_isr_sample(unsigned elapsed_us);
void vg_trace_freeze(void);
void vg_os_start(void);
void vg_os_report(void);
void vg_os_window_begin(void);
void vg_os_window_end(void);
void vg_os_command(const char *command);
void vg_rtos_assert(const char *file,unsigned line);
#endif

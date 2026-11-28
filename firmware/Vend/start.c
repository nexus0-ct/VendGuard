#include "vend.h"
#include "board.h"
#include "instrument.h"
#include "rtos.h"
#include <string.h>
VendAO *const vend_actors[]={&console,&store,&rules,&sensor};
const char *const vend_names[]={"Console","Audit","Guard","Sensors"};
static QEvtPtr queues[4][16];
static StackType_t console_stack[240],store_stack[176],rules_stack[144],sensor_stack[152];
#ifndef VG_POOL_COUNT
#define VG_POOL_COUNT 24
#endif
static QF_MPOOL_EL(Message) pool[VG_POOL_COUNT];
static unsigned peaks[AO_COUNT];
static volatile unsigned missed_pir;
unsigned vend_pir_drops(void) {return missed_pir;}
void vend_queue_receive(void const *queue,unsigned waiting)
{
    for(unsigned i=0;i<AO_COUNT;++i) {
        if(vend_actors[i]->super.eQueue==queue && waiting>peaks[i])peaks[i]=waiting;
    }
}
unsigned vend_high(unsigned target) { return peaks[target]; }
Message *message(unsigned sig)
{
    Message *m=Q_NEW(Message,sig);
    m->stamp=vg_now();
    memset(&m->data,0,sizeof(m->data));
    return m;
}
void deliver(unsigned target,Message *m) { QACTIVE_POST(&vend_actors[target]->super,&m->super,0); }
void send_cmd(unsigned target,unsigned cmd,unsigned arg)
{
    Message *m=message(COMMAND);
    m->data.fields.a=cmd; m->data.fields.b=arg; deliver(target,m);
}
void post_signal(unsigned target,unsigned sig)
{
    static const QEvt boot=QEVT_INITIALIZER(BOOT_SIG), pull=QEVT_INITIALIZER(PULL),
        reset=QEVT_INITIALIZER(RESET_METRIC), metric=QEVT_INITIALIZER(METRIC);
    QEvt const *e=(sig==BOOT_SIG)?&boot:(sig==PULL)?&pull:(sig==RESET_METRIC)?&reset:&metric;
    QACTIVE_POST(&vend_actors[target]->super,e,0);
}
void vend_pir_irq(void)
{
    if (!vg_os_running) return;
    BaseType_t wake=pdFALSE;
    Message *m;
    Q_NEW_X_FROM_ISR(m,Message,2,PIR);
    if (m) {
        m->stamp=vg_now();
        if (!QACTIVE_POST_X_FROM_ISR(&rules.super,&m->super,1,&wake,0)) ++missed_pir;
    } else ++missed_pir;
    portYIELD_FROM_ISR(wake);
}
void vApplicationTickHook(void)
{
    BaseType_t wake=pdFALSE;
    QTIMEEVT_TICK_FROM_ISR(0,&wake,0);
    portYIELD_FROM_ISR(wake);
}
void vApplicationGetIdleTaskMemory(StaticTask_t **t,StackType_t **s,uint32_t *n)
{
    static StaticTask_t idle;
    static StackType_t stack[configMINIMAL_STACK_SIZE];
    *t=&idle;*s=stack;*n=configMINIMAL_STACK_SIZE;
}
Q_NORETURN Q_onError(char const * const module,int_t const id)
{
    vg_rtos_assert(module,(unsigned)id);
    for (;;) {}
}
void QF_onStartup(void) { board_console_start(); vg_os_running=1; }
void QF_onCleanup(void) {}
void vendguard_start(void)
{
    QF_init(); QF_poolInit(pool,sizeof(pool),sizeof(Message));
    console_ctor();store_ctor();rules_ctor();sensor_ctor();
    StackType_t *const stacks[]={console_stack,store_stack,rules_stack,sensor_stack};
    const unsigned bytes[]={sizeof(console_stack),sizeof(store_stack),sizeof(rules_stack),sizeof(sensor_stack)};
    for (unsigned i=0;i<AO_COUNT;++i) {
        QActive_setAttr(&vend_actors[i]->super,TASK_NAME_ATTR,vend_names[i]);
        QActive_start(&vend_actors[i]->super,i+1U,queues[i],16,stacks[i],bytes[i],NULL);
    }
    post_signal(CONSOLE,BOOT_SIG);post_signal(STORE,BOOT_SIG);post_signal(SENSOR,BOOT_SIG);
    QF_run();
}
void vendguard_poll(void) {}

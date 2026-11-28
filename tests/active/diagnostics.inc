/* Included only by the Linux adapter. These inputs exercise the unmodified QP/C
 * FreeRTOS port, isolated from the product's ARM build. */
static char const *diagnostic;
#include "timing.inc"
static unsigned accepted, rejected, fired;
static QEvt const burst_event=QEVT_INITIALIZER(SLOW);
void __real_vApplicationTickHook(void);
void __wrap_vApplicationTickHook(void)
{
    __real_vApplicationTickHook();
    if (!diagnostic || fired || xTaskGetTickCountFromISR()<60) return;
    fired=1;
    if (!strcmp(diagnostic,"queue-margin") || !strcmp(diagnostic,"queue-contract")) {
        BaseType_t wake=pdFALSE;
        for(unsigned i=0;i<50;++i) {
            if (!strcmp(diagnostic,"queue-contract")) QACTIVE_POST_FROM_ISR(&rules.super,&burst_event,&wake,NULL);
            else if(QACTIVE_POST_X_FROM_ISR(&rules.super,&burst_event,1,&wake,NULL))++accepted;
            else ++rejected;
        }
        portYIELD_FROM_ISR(wake);
    }
}
static void pool_experiment(void)
{
    static QF_MPOOL_EL(Message) one[1];
    QF_init();QF_poolInit(one,sizeof(one),sizeof(Message));
    Message *first=Q_NEW(Message,SAMPLE);
    if(!strcmp(diagnostic,"pool-contract")){(void)Q_NEW(Message,SAMPLE);abort();}
    Message *second;
    Q_NEW_X_FROM_ISR(second,Message,0,SAMPLE);
    assert(first && !second && QF_getPoolMin(1)==0);
    QF_gc(&first->super);assert(QF_getPoolFree(1)==1);
    fprintf(stderr,"PASS pool capacity=1 outstanding=1 next_from_isr=NULL min_free=0 free_after_gc=1\n");exit(0);
}
static void diagnostic_task(void *unused)
{
    (void)unused;wait_ms(300);
    if(!strcmp(diagnostic,"starvation")){
        unsigned before=beats;unsigned long first=xTaskGetTickCount();
        uint32_t begin=vg_now();while(vg_now()-begin<1500000U){}
        unsigned frozen=beats;unsigned long ticks=xTaskGetTickCount()-first;
        wait_ms(1300);
        fprintf(stderr,"starvation high_busy_us=1500000 tick_delta=%lu heartbeat_before=%u after_busy=%u after_release=%u\n",ticks,before,frozen,beats);
        assert(frozen==before && beats>frozen);
    } else if(timing_case()) { run_timing(); }
    else if (!strcmp(diagnostic,"queue-margin")) {
        fprintf(stderr,"queue burst=50 accepted=%u declined=%u\n",accepted,rejected);
        assert(accepted+rejected==50 && accepted==15 && rejected==35);
    } else if (!strcmp(diagnostic,"late-row")) {
        Message *late=message(ENTRY_ROW);
        late->data.record=(event_t){91357,225,CUSTOMER_DETECTED,VG_INFO,VG_PIR,1};
        deliver(CONSOLE,late);wait_ms(50);
        assert(!strstr(output,"seq=91357"));command("version");
        assert(strstr(output,"VG DONE op=version"));
    } else abort();
    fprintf(stderr,"PASS diagnostic %s\n",diagnostic);exit(0);
}

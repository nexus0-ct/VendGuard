#include "vend.h"
#include "board.h"
#include "instrument.h"
#include "rtos.h"
#include <stdio.h>
#include <string.h>
VendAO console;
static char line[48],pending[48];
static unsigned length;
static bool discard,telemetry,measuring;
static uint32_t last_lost,last_ore,start,next_status,next_heart,cmd_stamp;
static vg_span_t latency;
static unsigned export_owner;
static bool pull_due;
static QState listening(VendAO *me,QEvt const *e);
static QState exporting(VendAO *me,QEvt const *e);
static QState running(VendAO *me,QEvt const *e);
extern unsigned vend_pir_drops(void);
static const char *const commands[]={"guard","service","status","calibrate","journal","probe","mpu 68","mpu 69","store pause","store retry","verify","durable"};
static QState initial(VendAO *me,QEvt const *e)
{ (void)e;QTimeEvt_armX(&me->tick,1,0);return Q_TRAN(&listening); }
void console_ctor(void)
{
    QActive_ctor(&console.super,Q_STATE_CAST(initial));
    QTimeEvt_ctorX(&console.tick,&console.super,TICK,0);
}
static void done(const char *op) {printf("VG DONE op=%s t_us=%lu\r\n",op,(unsigned long)vg_now());}
static void print_record(const char *tag,const event_t *r)
{
    printf("VG %s seq=%lu ms=%lu category=%s source=%s event=%s value=%ld\r\n",tag,
        (unsigned long)r->sequence,(unsigned long)r->ms,category_name(r->category),source_name(r->source),event_name(r->kind),(long)r->value);
}
static void queues(void)
{
    for(unsigned i=0;i<AO_COUNT;++i)
        printf("QSTAT name=%s peak=%u capacity=16 pending=%u\r\n",vend_names[i],vend_high(i),
            (unsigned)uxQueueMessagesWaiting(vend_actors[i]->super.eQueue));
    printf("QSTAT pool_min=%u pool_free=%u\r\n",QF_getPoolMin(1),QF_getPoolFree(1));
}
static void memory(void)
{
    vg_heap_t h=vg_heap_read();
    printf("MEM stack_used=%u stack_reserve=1024 heap_arena=%u heap_used=%u heap_free=%u\r\n",vg_stack_used(),h.arena,h.used,h.free);
}
static void task_list(void)
{
    static TaskStatus_t tasks[AO_COUNT+1];uint32_t total;
    unsigned n=uxTaskGetSystemState(tasks,AO_COUNT+1,&total);
    for(unsigned i=0;i<n;++i)
        printf("TASK name=%s priority=%u runtime_us=%lu total_us=%lu free_min_bytes=%u\r\n",
            tasks[i].pcTaskName,(unsigned)tasks[i].uxCurrentPriority,(unsigned long)tasks[i].ulRunTimeCounter,
            (unsigned long)total,(unsigned)tasks[i].usStackHighWaterMark*(unsigned)sizeof(StackType_t));
}
static void measure(void)
{
    start=vg_now();latency=(vg_span_t){0};measuring=true;
    post_signal(SENSOR,RESET_METRIC);post_signal(RULES,RESET_METRIC);
    printf("VG MEASURE start\r\n");
}
static void stats(void)
{
    measuring=false;
    printf("VG METRICS build=%s elapsed_us=%lu clock=TIM3_1MHz\r\n",VG_BUILD_ID,(unsigned long)(vg_now()-start));
    printf("STAT name=command_latency n=%lu min_us=%lu avg_us=%lu max_us=%lu\r\n",(unsigned long)latency.n,(unsigned long)latency.min,
        (unsigned long)(latency.n?latency.sum/latency.n:0),(unsigned long)latency.max);
    post_signal(RULES,METRIC);post_signal(SENSOR,METRIC);post_signal(STORE,METRIC);
}
static bool execute(void)
{
    unsigned cmd=0;
    while(cmd<sizeof(commands)/sizeof(commands[0]) && strcmp(line,commands[cmd]))++cmd;
    if(cmd<sizeof(commands)/sizeof(commands[0])) {
        unsigned target=cmd<=CMD_JOURNAL?RULES:cmd<=CMD_69?SENSOR:STORE;
        if(cmd==CMD_JOURNAL || cmd==CMD_DURABLE) {
            export_owner=target;send_cmd(target,cmd,0);return true;
        }
        send_cmd(target,cmd,0);
        if(cmd==CMD_STATUS || cmd==CMD_PROBE || cmd==CMD_RETRY || cmd==CMD_VERIFY) {
            strcpy(pending,line);return false;
        }
    } else if(!strcmp(line,"measure on")){measure();return false;}
    else if(!strcmp(line,"measure off") || !strcmp(line,"stats")){stats();return false;}
    else if(!strcmp(line,"telemetry 1"))telemetry=true;
    else if(!strcmp(line,"telemetry 0"))telemetry=false;
    else if(!strcmp(line,"version"))printf("VG VERSION build=%s\r\n",VG_BUILD_ID);
    else if(!strcmp(line,"tasks") || !strcmp(line,"TASKS") || !strcmp(line,"STACK"))task_list();
    else if(!strcmp(line,"QSTAT") || !strcmp(line,"qstat"))queues();
    else if(!strcmp(line,"memory"))memory();
    else if(!strcmp(line,"clock"))printf("OS_CLOCK hal_ms=%lu mcu_ms=%lu os_ticks=%lu\r\n",(unsigned long)HAL_GetTick(),(unsigned long)vg_millis(),(unsigned long)xTaskGetTickCount());
    else if(!strcmp(line,"os heap"))printf("OS_HEAP total=0 free=0 min_free=0\r\n");
    else if(!strncmp(line,"os ",3))vg_os_command(line+3);
    else {printf("VG COMMAND result=UNKNOWN\r\n");return false;}
    done(line);return false;
}
static bool read_command(void)
{
    uint32_t lost,ore,edges;
    board_rx_stats(&lost,&ore,&edges);
    if(lost!=last_lost || ore!=last_ore) {
        board_console_discard();discard=true;length=0;last_lost=lost;last_ore=ore;
    }
    char ch;unsigned budget=8;
    while(budget-- && board_console_timed(&ch,&cmd_stamp)) {
        if(ch=='\r' || ch=='\n') {
            if(discard) printf("VG COMMAND result=DISCARDED reason=overflow_or_rx_gap\r\n");
            else if(length) {
                line[length]=0;length=0;
                if(measuring)vg_span_add(&latency,vg_now()-cmd_stamp);
                return execute();
            }
            discard=false;length=0;
        } else if(ch=='\b' && length) --length;
        else if(ch>=' ' && ch<='~') {
            if(length+1<sizeof(line))line[length++]=ch;else discard=true;
        }
    }
    return false;
}
static void periodic(void)
{
    uint32_t now=vg_millis();
    if((int32_t)(now-next_heart)>=0){next_heart=now+1000;board_heartbeat();}
    if(telemetry && !pending[0] && tx_space()>320 && (int32_t)(now-next_status)>=0) {
        next_status=now+500;send_cmd(RULES,CMD_STATUS,0);
    }
}
static void finish_pending(const char *cmd)
{if(!strcmp(pending,cmd)){done(cmd);pending[0]=0;}}
static QState running(VendAO *me,QEvt const *e)
{
    Message const *m=(Message const *)e;
    switch(e->sig) {
    case BOOT_SIG:
        printf("VG BOOT version=5 build=%s mode=guard timer=TIM3_1MHz\r\n",VG_BUILD_ID);
        printf("VG CHECK device=PIR result=READABLE level=%u t_us=%lu\r\n",board_customer(),(unsigned long)vg_now());
        printf("VG READY imu_hz=100 light_hz=50 log=64\r\n");measure();break;
    case LIVE_EVENT:print_record("EVENT",&m->data.record);break;
    case SNAPSHOT:
        printf("VG STATUS ms=%lu mode=%s pir=%u adc=%u adc_ok=%u imu=%s ax=%ld ay=%ld az=%ld calibrated=%u light_ready=%u alarms=%lu records=%u overwritten=%lu\r\n",
            (unsigned long)vg_millis(),m->data.status.mode?"service":"guard",board_customer(),m->data.status.adc,m->data.status.adc_ok,
            mpu_result_name(m->data.status.imu),(long)m->data.status.mg[0],(long)m->data.status.mg[1],(long)m->data.status.mg[2],
            m->data.status.calibrated,m->data.status.light_ready,(unsigned long)m->data.status.alarms,
            (unsigned)m->data.status.records,(unsigned long)m->data.status.overwritten);finish_pending("status");break;
    case BUS_REPLY:
        printf("VG PROBE addr=0x%02x id=0x%02x result=%s raw=",m->data.sample.address,m->data.sample.identity,mpu_result_name(m->data.sample.result));
        for(unsigned i=0;i<6;++i)printf("%02x",m->data.sample.raw[i]);
        printf(" ax=%ld ay=%ld az=%ld\r\n",(long)m->data.sample.mg[0],(long)m->data.sample.mg[1],(long)m->data.sample.mg[2]);finish_pending("probe");break;
    case STORE_REPLY:
        if(m->stamp==METRIC) {
            uint32_t lost,ore,edges;board_rx_stats(&lost,&ore,&edges);
            printf("COUNTERS rx_dropped=%lu rx_overrun=%lu pir_dropped=%u audit_dropped=%lu audit_failed=%lu audit_queued=%lu tx_errors=%u\r\n",
                (unsigned long)lost,(unsigned long)ore,vend_pir_drops(),(unsigned long)(unsigned)m->data.fields.a,(unsigned long)m->data.fields.b,(unsigned long)m->data.fields.c,tx_lost());
        } else if(m->stamp==CMD_VERIFY) {
            printf("VG VERIFY readable=%u valid=%lu damaged=%lu latest=%lu\r\n",(unsigned)m->data.fields.a,(unsigned long)m->data.fields.b,(unsigned long)m->data.fields.c,(unsigned long)m->data.fields.d);finish_pending("verify");
        } else {
            printf("VG STORE available=%u valid=%lu damaged=%lu serial=%lu boot=%lu\r\n",(unsigned)m->data.fields.a,(unsigned long)m->data.fields.b,(unsigned long)m->data.fields.c,(unsigned long)m->data.fields.d,(unsigned long)m->data.fields.e);finish_pending("store retry");
        }break;
    case METRIC:
        if(!m->stamp)printf("STAT name=pir_latency n=%lu min_us=%lu max_us=%lu\r\n",(unsigned long)(unsigned)m->data.fields.a,(unsigned long)m->data.fields.b,(unsigned long)m->data.fields.c);
        else {
            printf("STAT name=mechanical n=%lu max_us=%lu\r\n",(unsigned long)m->data.cadence.n,(unsigned long)m->data.cadence.max_us);
            printf("SCHED name=mechanical skipped=%lu deadline_miss=%lu jitter_min_us=%ld jitter_max_us=%ld\r\n",(unsigned long)m->data.cadence.skipped,
                (unsigned long)m->data.cadence.late,(long)m->data.cadence.jmin,(long)m->data.cadence.jmax);
        }break;
    default:return Q_SUPER(&QHsm_top);
    }
    return Q_HANDLED();
}
static QState listening(VendAO *me,QEvt const *e)
{
    if(e->sig!=TICK)return Q_SUPER(&running);
    QTimeEvt_rearm(&me->tick,1);periodic();if(!pending[0] && tx_space()>420 && read_command())return Q_TRAN(&exporting);
    return Q_HANDLED();
}
static QState exporting(VendAO *me,QEvt const *e)
{
    Message const *m=(Message const *)e;
    if(e->sig==TICK) {
        QTimeEvt_rearm(&me->tick,1);periodic();if(pull_due && tx_space()>300){pull_due=false;post_signal(export_owner,PULL);}return Q_HANDLED();
    }
    if(e->sig==ENTRY_ROW || e->sig==SLOW) {
        if(!m->data.record.sequence){done(export_owner==RULES?"journal":"durable");return Q_TRAN(&listening);}
        if(e->sig==SLOW)printf("VG DURABLE serial=%lu boot=%lu ",(unsigned long)m->data.record.sequence,(unsigned long)m->stamp);
        print_record(e->sig==SLOW?"PERSISTED":"RECORD",&m->data.record);
        pull_due=true;return Q_HANDLED();
    }
    return Q_SUPER(&running);
}

#include "vend.h"
#include "instrument.h"
VendAO rules;
static controller_t product;
static uint32_t cursor,end_seq;
static int32_t last_mg[3];
static uint16_t adc;
static bool adc_ok;
static mpu_result_t imu=MPU_IO_ERROR;
static vg_span_t pir_time;
static QState service(VendAO *me,QEvt const *e);
static QState guard(VendAO *me,QEvt const *e);
static QState armed(VendAO *me,QEvt const *e);
static void event_sink(void *unused,event_t const *record)
{
    (void)unused;
    Message *log=message(SAVE_EVENT);log->data.record=*record;deliver(STORE,log);
    Message *uart=message(LIVE_EVENT);uart->data.record=*record;deliver(CONSOLE,uart);
}
static QState initial(VendAO *me,QEvt const *e)
{
    (void)e;controller_init(&product,event_sink,NULL);return Q_TRAN(&guard);
}
void rules_ctor(void) {QActive_ctor(&rules.super,Q_STATE_CAST(initial));}
static void snapshot(void)
{
    Message *m=message(SNAPSHOT);
    m->data.status.mode=product.mode;m->data.status.calibrated=product.impact.ready;
    m->data.status.light_ready=product.light_ready;m->data.status.alarms=product.journal.alarm_count;
    m->data.status.records=product.journal.count;m->data.status.overwritten=product.journal.overwritten;
    m->data.status.adc=adc;m->data.status.adc_ok=adc_ok;m->data.status.imu=imu;
    for(unsigned i=0;i<3;++i)m->data.status.mg[i]=last_mg[i];
    deliver(CONSOLE,m);
}
static void next_row(void)
{
    Message *m=message(ENTRY_ROW);
    for(size_t i=0;i<product.journal.count;++i) {
        event_t const *r=log_at(&product.journal,i);
        if ((int32_t)(r->sequence-cursor)>=0 && (int32_t)(end_seq-r->sequence)>=0) {
            m->data.record=*r;cursor=r->sequence+1;break;
        }
    }
    deliver(CONSOLE,m);
}
static QState armed(VendAO *me,QEvt const *e)
{
    Message const *m=(Message const *)e;
    uint32_t now=vg_millis();
    switch(e->sig) {
    case PIR:
        vg_probe(8,true);vg_span_add(&pir_time,vg_now()-m->stamp);
        controller_pir(&product,now,false);controller_pir(&product,now,true);vg_probe(8,false);return Q_HANDLED();
    case SAMPLE:
        imu=m->data.sample.result;for(unsigned i=0;i<3;++i)last_mg[i]=m->data.sample.mg[i];
        controller_acceleration(&product,now,m->data.sample.result==MPU_OK,m->data.sample.mg,m->data.sample.result);
        return Q_HANDLED();
    case LIGHT: adc_ok=m->data.fields.a;adc=m->data.fields.b;controller_light(&product,now,m->data.fields.a,m->data.fields.b);return Q_HANDLED();
    case PULL: next_row();return Q_HANDLED();
    case RESET_METRIC: pir_time=(vg_span_t){0};return Q_HANDLED();
    case METRIC: {
        Message *out=message(METRIC);out->stamp=0;
        out->data.fields.a=pir_time.n;out->data.fields.b=pir_time.min;out->data.fields.c=pir_time.max;
        deliver(CONSOLE,out);return Q_HANDLED();
    }
    case COMMAND:
        switch(m->data.fields.a) {
        case CMD_STATUS:snapshot();break;
        case CMD_JOURNAL:
            cursor=product.journal.count?log_at(&product.journal,0)->sequence:0;
            end_seq=product.journal.next_sequence;next_row();break;
        case CMD_CALIBRATE:
            impact_reset(&product.impact);product.light_open=product.light_ready=false;
            product.light_candidate=product.dark_candidate=false;product.light_samples=product.light_sum=0;break;
        }
        return Q_HANDLED();
    default:return Q_SUPER(&QHsm_top);
    }
}
static QState guard(VendAO *me,QEvt const *e)
{
    if(e->sig==Q_ENTRY_SIG) {controller_mode(&product,vg_millis(),GUARD_MODE);return Q_HANDLED();}
    if(e->sig==COMMAND && ((Message const *)e)->data.fields.a==CMD_SERVICE)return Q_TRAN(&service);
    return Q_SUPER(&armed);
}
static QState service(VendAO *me,QEvt const *e)
{
    if(e->sig==Q_ENTRY_SIG) {controller_mode(&product,vg_millis(),SERVICE_MODE);return Q_HANDLED();}
    if(e->sig==COMMAND && ((Message const *)e)->data.fields.a==CMD_GUARD)return Q_TRAN(&guard);
    return Q_SUPER(&armed);
}

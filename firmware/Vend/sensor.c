#include "vend.h"
#include "instrument.h"
#include <string.h>
VendAO sensor;
static uint8_t address=0x68, identity, step;
static uint32_t deadline, next_sample, next_light, retry;
static bool reading_light,probe;
static uint16_t counts;
static vg_cadence_t cadence;
static QState detecting(VendAO *me,QEvt const *e);
static QState sampling(VendAO *me,QEvt const *e);
static QState faulty(VendAO *me,QEvt const *e);
static QState online(VendAO *me,QEvt const *e);
static QState waiting(VendAO *me,QEvt const *e)
{
    if(e->sig==BOOT_SIG)return Q_TRAN(&detecting);
    return Q_SUPER(&QHsm_top);
}
static QState initial(VendAO *me,QEvt const *e)
{
    (void)e;
    QTimeEvt_armX(&me->tick,1,0);
    vg_cadence_init(&cadence,vg_now(),10000,10000);
    return Q_TRAN(&waiting);
}
void sensor_ctor(void)
{
    QActive_ctor(&sensor.super,Q_STATE_CAST(initial));
    QTimeEvt_ctorX(&sensor.tick,&sensor.super,TICK,0);
}
static void begin(uint8_t reg,unsigned count,bool read,uint8_t value)
{
    bus_begin(address,reg,count,read,value);
    /* A six-byte asynchronous read can span selector, STOP and six RX releases. */
    deadline=vg_millis()+(count==6?20U:9U);
}
static bool complete(void) { return bus_finished() || (int32_t)(vg_millis()-deadline)>=0; }
static void sample_reply(mpu_result_t status,const uint8_t *bytes)
{
    Message *m=message(SAMPLE);
    m->data.sample.result=status;
    if (bytes) for (unsigned i=0;i<3;++i) {
        int16_t raw=(int16_t)((uint16_t)bytes[2*i]<<8 | bytes[2*i+1]);
        m->data.sample.mg[i]=(int32_t)raw*1000/16384;
    }
    if (probe || status!=MPU_OK) {
        Message *p=message(BUS_REPLY);p->data.sample=m->data.sample;
        p->data.sample.address=address;p->data.sample.identity=identity;
        if (bytes) memcpy(p->data.sample.raw,bytes,6);
        deliver(CONSOLE,p);probe=false;
    }
    deliver(RULES,m);
}
static void light_step(void)
{
    uint32_t now=vg_millis();
    if (reading_light) {
        bool ok=light_finish(&counts); Message *m=message(LIGHT);
        m->data.fields.a=ok; m->data.fields.b=counts;deliver(RULES,m);reading_light=false;
    }
    if ((int32_t)(now-next_light)>=0) {
        next_light+=20*((now-next_light)/20+1);light_start();reading_light=true;
    }
}
static QState online(VendAO *me,QEvt const *e)
{
    Message const *m=(Message const *)e;
    switch(e->sig) {
    case COMMAND:
        if (m->data.fields.a==CMD_PROBE) {probe=true;return Q_HANDLED();}
        address=m->data.fields.a==CMD_69?0x69:0x68;bus_cancel();return Q_TRAN(&detecting);
    case RESET_METRIC: vg_cadence_init(&cadence,vg_now(),10000,10000);return Q_HANDLED();
    case METRIC: {
        Message *a=message(METRIC);
        a->data.cadence.n=cadence.execution.n;a->data.cadence.max_us=cadence.execution.max;
        a->data.cadence.skipped=cadence.skipped;a->data.cadence.late=cadence.late;
        a->data.cadence.jmin=cadence.jitter_min;a->data.cadence.jmax=cadence.jitter_max;
        deliver(CONSOLE,a);return Q_HANDLED();
    }
    default: return Q_SUPER(&QHsm_top);
    }
}
static QState detecting(VendAO *me,QEvt const *e)
{
    static const uint8_t settings[][2]={{0x6b,1},{0x1a,3},{0x19,9},{0x1c,0},{0x6c,7}};
    if (e->sig==Q_ENTRY_SIG) {step=0;identity=0;begin(0x75,1,true,0);return Q_HANDLED();}
    if (e->sig!=TICK) return Q_SUPER(&online);
    QTimeEvt_rearm(&me->tick,1);light_step();
    if (!complete()) return Q_HANDLED();
    uint8_t result[6]={0};mpu_result_t status=bus_result(result);
    if (step==0 && status==MPU_OK) {identity=result[0];if(identity!=0x68)status=MPU_BAD_ID;}
    if (status!=MPU_OK) {sample_reply(status,NULL);return Q_TRAN(&faulty);}
    if (step==5) return Q_TRAN(&sampling);
    begin(settings[step][0],1,false,settings[step][1]);++step;
    return Q_HANDLED();
}
static bool active;
static uint32_t started;
static QState sampling(VendAO *me,QEvt const *e)
{
    if (e->sig==Q_ENTRY_SIG) {active=false;next_sample=vg_millis();return Q_HANDLED();}
    if (e->sig==Q_EXIT_SIG) {vg_probe(6,false);return Q_HANDLED();}
    if (e->sig!=TICK) return Q_SUPER(&online);
    QTimeEvt_rearm(&me->tick,1);light_step();
    if (active && complete()) {
        uint8_t bytes[6];mpu_result_t status=bus_result(bytes);
        active=false;vg_probe(6,false);
        vg_cadence_finish(&cadence,started,vg_now());
        sample_reply(status,status==MPU_OK?bytes:NULL);
        if(status!=MPU_OK)return Q_TRAN(&faulty);
    }
    uint32_t now=vg_millis();
    if (!active && (int32_t)(now-next_sample)>=0) {
        next_sample+=10*((now-next_sample)/10+1);started=vg_now();
        (void)vg_cadence_due(&cadence,started);
        vg_probe(6,true);begin(0x3b,6,true,0);active=true;
    }
    return Q_HANDLED();
}
static QState faulty(VendAO *me,QEvt const *e)
{
    if(e->sig==Q_ENTRY_SIG) {bus_cancel();retry=vg_millis()+1000;return Q_HANDLED();}
    if(e->sig==COMMAND && ((Message const *)e)->data.fields.a==CMD_PROBE) {
        probe=true;sample_reply(MPU_IO_ERROR,NULL);return Q_HANDLED();
    }
    if(e->sig!=TICK)return Q_SUPER(&online);
    QTimeEvt_rearm(&me->tick,1);light_step();
    if ((int32_t)(vg_millis()-retry)>=0)return Q_TRAN(&detecting);
    return Q_HANDLED();
}

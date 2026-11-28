#include "vend.h"
#include "instrument.h"
#include "flash_step.h"
#include <string.h>
VendAO store;
static vg_audit_t audit;
static event_t backlog[8];
static unsigned head,count,dropped,failed,offset,word,scan;
static uint8_t image[VG_AUDIT_RECORD];
static uint32_t deadline;
static bool inflight,erasing,paused,scheduled;
static QState available(VendAO *me,QEvt const *e);
static QState offline(VendAO *me,QEvt const *e);
static QState common(VendAO *me,QEvt const *e);
static void report(unsigned kind,vg_audit_t const *a)
{
    Message *m=message(STORE_REPLY);m->stamp=kind;
    m->data.fields.a=a->available && !paused;m->data.fields.b=a->valid;
    m->data.fields.c=a->damaged;m->data.fields.d=a->serial;m->data.fields.e=a->boot;
    deliver(CONSOLE,m);
}
static void reopen(void)
{
    uint32_t boot=audit.boot;vg_audit_open(&audit,vg_internal_flash());
    if(boot)audit.boot=boot;
}
static void schedule_write(void)
{
    if(!scheduled && audit.available && count && (!paused || inflight)) {
        scheduled=true;QTimeEvt_rearm(&store.tick,1);
    }
}
static QState initial(VendAO *me,QEvt const *e)
{
    (void)e;return Q_TRAN(&offline);
}
void store_ctor(void)
{
    QActive_ctor(&store.super,Q_STATE_CAST(initial));
    QTimeEvt_ctorX(&store.tick,&store.super,TICK,0);
}
static void emit_durable(void)
{
    uint8_t bytes[32];Message *m=message(ENTRY_ROW);m->stamp=2;
    while(scan<4096) {
        unsigned off=scan;scan+=32;
        if (audit.io.read(audit.io.context,off,bytes,32) &&
            vg_audit_decode(bytes,&m->data.record,&m->data.record.sequence,&m->stamp)) {
            /* Store boot alongside the record; signal selects the output path. */
            m->super.sig=STORE_REPLY;break;
        }
    }
    if(m->super.sig==STORE_REPLY) m->super.sig=SLOW;
    else m->stamp=0;
    deliver(CONSOLE,m);
}
static QState common(VendAO *me,QEvt const *e)
{
    Message const *m=(Message const *)e;
    switch(e->sig) {
    case SAVE_EVENT:
        if(count<8){backlog[(head+count)%8]=m->data.record;++count;}else ++dropped;
        schedule_write();return Q_HANDLED();
    case BOOT_SIG:reopen();report(CMD_RETRY,&audit);if(audit.available)return Q_TRAN(&available);return Q_HANDLED();
    case PULL:emit_durable();return Q_HANDLED();
    case METRIC: {
        Message *reply=message(STORE_REPLY);reply->stamp=METRIC;
        reply->data.fields.a=dropped;reply->data.fields.b=failed;reply->data.fields.c=count;
        deliver(CONSOLE,reply);return Q_HANDLED();
    }
    case COMMAND:
        switch(m->data.fields.a) {
        case CMD_PAUSE:paused=true;break;
        case CMD_RETRY:paused=false;if(!inflight){reopen();report(CMD_RETRY,&audit);if(audit.available)return Q_TRAN(&available);}break;
        case CMD_VERIFY:{vg_audit_t check;vg_audit_open(&check,vg_internal_flash());report(CMD_VERIFY,&check);break;}
        case CMD_DURABLE:scan=0;emit_durable();break;
        }
        return Q_HANDLED();
    default:return Q_SUPER(&QHsm_top);
    }
}
static QState offline(VendAO *me,QEvt const *e)
{
    if(e->sig==TICK){scheduled=false;return Q_HANDLED();}
    return Q_SUPER(&common);
}
static bool finished_record(void)
{
    uint8_t verify[32];
    return audit.io.read(audit.io.context,offset,verify,sizeof(verify)) && !memcmp(verify,image,sizeof(image));
}
static QState available(VendAO *me,QEvt const *e)
{
    if(e->sig==Q_ENTRY_SIG){schedule_write();return Q_HANDLED();}
    if(e->sig!=TICK)return Q_SUPER(&common);
    scheduled=false;schedule_write();
    if(!count || (paused && !inflight))return Q_HANDLED();
    if(inflight) {
        int result=flash_check();
        if (!result && (int32_t)(vg_millis()-deadline)<0)return Q_HANDLED();
        inflight=false;vg_probe(7,false);
        if(result!=1)goto fault;
        if(erasing){audit.page^=1;audit.slot=0;erasing=false;}
        else if (++word==4) {
            if(!finished_record())goto fault;
            ++audit.serial;++audit.valid;++audit.slot;head=(head+1)%8;--count;word=0;
            return Q_HANDLED();
        }
    }
    erasing=audit.slot==VG_AUDIT_SLOTS;
    offset=erasing?(audit.page^1U)*2048:audit.page*2048+audit.slot*32;
    if(!word)vg_audit_encode(image,&audit,&backlog[head]);
    vg_probe(7,true);
    if(!flash_launch(offset+word*8,image+word*8,erasing))goto fault;
    inflight=true;deadline=vg_millis()+100;return Q_HANDLED();
fault:
    vg_probe(7,false);audit.available=false;++failed;inflight=false;word=0;erasing=false;
    report(CMD_RETRY,&audit);return Q_TRAN(&offline);
}

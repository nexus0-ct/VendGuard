#include "semphr.h"
static SemaphoreHandle_t experimental_lock;
static StaticSemaphore_t lock_memory;
static unsigned wait_max, wait_n, writes, medium_runs, busy_steps, rtc_start_us;
static volatile bool medium_enabled;
static uint32_t arrival, reaction;
static TickType_t flash_ready_tick;
static unsigned latencies[40],latency_n;
static void medium_task(void *unused)
{
    (void)unused;
    for(;;) {
        if(medium_enabled){uint32_t begin=vg_now();while(vg_now()-begin<2200U){}++medium_runs;}
        vTaskDelay(1);
    }
}
static bool timing_case(void)
{
    return diagnostic && (!strncmp(diagnostic,"owner",5) || !strncmp(diagnostic,"mutex",5) ||
         !strcmp(diagnostic,"blocking-flash") || !strcmp(diagnostic,"blocking-bus") || !strcmp(diagnostic,"long-rtc"));
}
void __real_bus_begin(uint8_t,uint8_t,unsigned,bool,uint8_t);
void __wrap_bus_begin(uint8_t a,uint8_t r,unsigned n,bool read,uint8_t v)
{
    uint32_t start=vg_now();
    if(experimental_lock)xSemaphoreTake(experimental_lock,portMAX_DELAY);
    if(diagnostic && !strcmp(diagnostic,"blocking-bus"))vTaskDelay(5);
    __real_bus_begin(a,r,n,read,v);
    if(experimental_lock)xSemaphoreGive(experimental_lock);
    uint32_t wait=vg_now()-start;
    if(r==0x3b){++wait_n;if(wait>wait_max)wait_max=wait;}
}
bool __real_flash_launch(unsigned,const uint8_t *,bool);
bool __wrap_flash_launch(unsigned off,const uint8_t *b,bool erase)
{
    if(experimental_lock)xSemaphoreTake(experimental_lock,portMAX_DELAY);
    if(timing_case())flash_ready_tick=xTaskGetTickCount()+3;
    if(experimental_lock || (diagnostic && !strcmp(diagnostic,"blocking-flash")))vTaskDelay(3);
    bool ok=__real_flash_launch(off,b,erase);++writes;
    if(experimental_lock)xSemaphoreGive(experimental_lock);
    return ok;
}
int __real_flash_check(void);
int __wrap_flash_check(void)
{
    if(timing_case() && (long)(xTaskGetTickCount()-flash_ready_tick)<0)return 0;
    return __real_flash_check();
}
void __real_controller_acceleration(controller_t *,uint32_t,bool,const int32_t *,int32_t);
void __wrap_controller_acceleration(controller_t *c,uint32_t now,bool valid,const int32_t *mg,int32_t fail)
{
    if(diagnostic && !strcmp(diagnostic,"long-rtc") && busy_steps>0) {
        --busy_steps;rtc_start_us=vg_now();
        while(vg_now()-rtc_start_us<30000U){}
    }
    __real_controller_acceleration(c,now,valid,mg,fail);
}
void __real_controller_pir(controller_t *,uint32_t,bool);
void __wrap_controller_pir(controller_t *c,uint32_t now,bool high)
{
    if(high && arrival && latency_n<40){reaction=vg_now()-arrival;latencies[latency_n++]=reaction;arrival=0;}
    __real_controller_pir(c,now,high);
}
static void run_timing(void)
{
    wait_ms(100);medium_enabled=strstr(diagnostic,"inversion")!=NULL;
    uint32_t missed=0;
    for(unsigned i=0;i<32;++i){
        if(!strcmp(diagnostic,"long-rtc")){busy_steps=1;wait_ms(4);}
        arrival=vg_now();pir(true);pir(false);wait_ms(40);
        if(arrival)++missed;
    }
    medium_enabled=false;unsigned maximum=0;
    for(unsigned i=0;i<latency_n;++i)if(latencies[i]>maximum)maximum=latencies[i];
    fprintf(stderr,"RESULT mode=%s attempts=32 handled=%u pending_checks=%u pir_max_us=%u bus_starts=%u bus_call_max_us=%u flash_starts=%u medium_runs=%u rule_peak=%u store_peak=%u pool_min=%u\n",
        diagnostic,latency_n,missed,maximum,wait_n,wait_max,writes,medium_runs,vend_high(RULES),vend_high(STORE),QF_getPoolMin(1));
    assert(latency_n>0 && wait_n>0 && writes>0);
}

/* VendGuard input fixture: original register model, physical GPIO and ADC
 * signals. No MCU memory access and no synthetic firmware outputs. */
#include "wokwi-api.h"
static pin_t pir,ao,lightmark,sda;
static uint32_t profile,delay_ready;
static uint8_t reg;static bool first,sda_held;
static uint32_t ms(void){return (uint32_t)(get_sim_nanos_d()/1000000.0);}
static bool connect(void *u,uint32_t address,bool read)
{(void)u;(void)address;if(attr_read(delay_ready)&&ms()<3000)return false;if(!read)first=true;return true;}
static bool write_byte(void *u,uint8_t byte)
{(void)u;if(first){reg=byte;first=false;}else ++reg;return true;}
static uint8_t read_byte(void *u)
{
  (void)u;uint32_t t=ms(),p=attr_read(profile);int16_t value[3]={0,0,16384};
  if((p==2||p==4)&&t>=10000) {
    uint32_t c=(t-10000)/3100,phase=(t-10000)%3100;
    if(phase<150) value[c%3]+=13107; /* +800 mg, within signed range */
  }
  uint8_t v=0;
  if(reg==0x75)v=0x68;
  if(reg>=0x3b&&reg<=0x40) {unsigned i=(reg-0x3b)/2;v=(reg&1)?(uint8_t)((uint16_t)value[i]>>8):(uint8_t)value[i];}
  ++reg;return v;
}
static void disconnect(void *u){(void)u;}
static void tick(void *u)
{
  (void)u;uint32_t p=attr_read(profile),t=ms();bool active=t>=10000,customer=false,light=false;
  if(active&&p==2) {uint32_t a=t-10000;customer=(a%2137)<180;light=(a%8000)>=4000;}
  if(active&&p==1) {uint32_t a=t-10000;customer=(a%60000)<180;light=(t%600000)>=25000&&(t%600000)<30000;}
  if(active&&p==3)light=((t-10000)%8000)>=4000;
  if(active&&p==5) {uint32_t a=t-10000;customer=(a%2137)<180;light=(a%8000)>=4000;}
  /* Separate fault profile: physically hold SDA low, then release it.
   * This is not an address NACK and does not fabricate MCU error outputs. */
  bool hold=p==5&&t>=10000&&t<20000;
  if(hold!=sda_held) {pin_mode(sda,hold?OUTPUT_LOW:INPUT_PULLUP);sda_held=hold;}
  pin_write(pir,customer);pin_write(lightmark,!light);
  pin_dac_write(ao,light?0.45f:3.17f);
}
void chip_init(void)
{
  profile=attr_init("profile",0);delay_ready=attr_init("delayReady",0);
  pir=pin_init("PIR",OUTPUT_LOW);ao=pin_init("AO",ANALOG);lightmark=pin_init("DO",OUTPUT_HIGH);
  sda=pin_init("SDA",INPUT_PULLUP);
  static i2c_config_t i2c; i2c=(i2c_config_t){.address=0x68,.scl=pin_init("SCL",INPUT_PULLUP),.sda=sda,.connect=connect,.read=read_byte,.write=write_byte,.disconnect=disconnect};i2c_init(&i2c);
  static timer_config_t timer; timer.callback=tick;timer_start(timer_init(&timer),10000,true);tick(0);
}

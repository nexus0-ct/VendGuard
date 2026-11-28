#ifndef VEND_H
#define VEND_H
#include "qpc.h"
#include "controller.h"
#include "cadence.h"
#include "mpu6050.h"
enum { CONSOLE, STORE, RULES, SENSOR, AO_COUNT };
enum { TICK=Q_USER_SIG, SLOW, PIR, SAMPLE, LIGHT, LIVE_EVENT, SAVE_EVENT, COMMAND,
       SNAPSHOT, ENTRY_ROW, STORE_REPLY, BUS_REPLY, METRIC, BOOT_SIG, PULL, RESET_METRIC };
enum { CMD_GUARD, CMD_SERVICE, CMD_STATUS, CMD_CALIBRATE, CMD_JOURNAL, CMD_PROBE,
       CMD_68, CMD_69, CMD_PAUSE, CMD_RETRY, CMD_VERIFY, CMD_DURABLE };
typedef struct {
    QEvt super;
    uint32_t stamp;
    union {
        event_t record;
        struct { int32_t mg[3]; int result; uint8_t raw[6], address, identity; } sample;
        struct { uint32_t alarms, records, overwritten; uint8_t mode, calibrated, light_ready, adc_ok, imu; uint16_t adc; int32_t mg[3]; } status;
        struct { uint32_t a,b,c,d,e; } fields;
        struct { uint32_t n, skipped, late, max_us; int32_t jmin,jmax; } cadence;
    } data;
} Message;
typedef struct {
    QActive super;
    QTimeEvt tick;
} VendAO;
extern VendAO * const vend_actors[AO_COUNT];
extern VendAO sensor, rules, store, console;
extern const char *const vend_names[AO_COUNT];
void sensor_ctor(void);
void rules_ctor(void);
void store_ctor(void);
void console_ctor(void);
void send_cmd(unsigned target, unsigned cmd, unsigned arg);
Message *message(unsigned sig);
void deliver(unsigned target, Message *event);
void post_signal(unsigned target, unsigned sig);
unsigned vend_high(unsigned target);
unsigned tx_space(void);
unsigned tx_lost(void);
void vend_tx_irq(void);
void bus_begin(uint8_t addr, uint8_t reg, unsigned count, bool read, uint8_t value);
mpu_result_t bus_result(uint8_t *bytes);
bool bus_finished(void);
void bus_cancel(void);
void light_start(void);
bool light_finish(uint16_t *counts);
void vend_pir_irq(void);
#endif

#include "vend.h"
#include "main.h"
#include "instrument.h"
#include <string.h>

/* Console produces bytes. USART2 IRQ alone removes them. Idle and TIM14 can
 * request the same interrupt, but neither consumes a byte. The free-running
 * counter enforces the wire interval even if TXE is asserted early. */
static uint8_t tx_bytes[1024];
static volatile unsigned tx_head,tx_tail;
static uint16_t last_byte;
static unsigned tx_drops;
unsigned tx_space(void) {return (tx_tail-tx_head-1U)&1023U;}
unsigned tx_lost(void) {return tx_drops;}
void vend_tx_request(void)
{
    if(tx_head!=tx_tail && (uint16_t)(TIM3->CNT-last_byte)>=90U)
        NVIC_SetPendingIRQ(USART2_IRQn);
}
int vend_putchar(int ch)
{
    if(!tx_space()){++tx_drops;return -1;}
    tx_bytes[tx_head]=(uint8_t)ch;
    __DMB();
    tx_head=(tx_head+1U)&1023U;
    vend_tx_request();return ch;
}
void vend_tx_irq(void)
{
    if(tx_head==tx_tail || (uint16_t)(TIM3->CNT-last_byte)<90U || !(USART2->ISR&USART_ISR_TXE_TXFNF))return;
    USART2->TDR=tx_bytes[tx_tail];last_byte=(uint16_t)TIM3->CNT;
    tx_tail=(tx_tail+1U)&1023U;
}
void vApplicationIdleHook(void){vend_tx_request();}

/* Poll once per time event. A STOP separates the register pointer write and
 * read, as on the measured bus. There is no I2C IRQ before task startup. */
static struct {
    uint8_t addr, reg, bytes[6], position, count, value;
    bool read, reading, done;
    mpu_result_t result;
} wire;
void bus_cancel(void)
{
    I2C1->CR1 &= ~I2C_CR1_PE;
    I2C1->CR1 |= I2C_CR1_PE;
    I2C1->ICR=I2C_ICR_NACKCF|I2C_ICR_STOPCF|I2C_ICR_BERRCF|I2C_ICR_ARLOCF;
    I2C1->CR2=0;
}
static void transfer(unsigned count,bool receive)
{
    wire.position=0;
    I2C1->CR2=((uint32_t)wire.addr<<1) | (count<<I2C_CR2_NBYTES_Pos)
         | I2C_CR2_AUTOEND | I2C_CR2_START | (receive?I2C_CR2_RD_WRN:0);
}
void bus_begin(uint8_t addr,uint8_t reg,unsigned count,bool read,uint8_t value)
{
    bus_cancel();
    wire.addr=addr;wire.reg=reg;wire.count=count;wire.read=read;wire.value=value;
    wire.reading=false;wire.done=false;wire.result=MPU_OK;
    transfer(read?1U:2U,false);
}
bool bus_finished(void)
{
    /* Advance only on asserted flags. Even an always-ready device can consume
     * at most the register selector, six data bytes and the two STOP phases. */
    for(unsigned budget=0;budget<10 && !wire.done;++budget) {
        uint32_t f=I2C1->ISR;
        if (f&(I2C_ISR_NACKF|I2C_ISR_BERR|I2C_ISR_ARLO)) {
            wire.result=(f&I2C_ISR_NACKF)?MPU_NACK:MPU_IO_ERROR;wire.done=true;
        } else if (wire.reading && wire.position<wire.count && (f&I2C_ISR_RXNE)) {
            wire.bytes[wire.position++]=I2C1->RXDR;
        } else if (!wire.reading && wire.position<(wire.read?1U:2U) && (f&I2C_ISR_TXIS)) {
            I2C1->TXDR=wire.position++?wire.value:wire.reg;
            break;
        } else if (f&I2C_ISR_STOPF) {
            I2C1->ICR=I2C_ICR_STOPCF;
            if (wire.read && !wire.reading) {wire.reading=true;transfer(wire.count,true);}
            else {
                if (wire.position!=(wire.read?wire.count:2U)) wire.result=MPU_IO_ERROR;
                wire.done=true;
            }
        } else break;
    }
    return wire.done;
}
mpu_result_t bus_result(uint8_t *bytes)
{
    if (!wire.done) {bus_cancel();return MPU_TIMEOUT;}
    if(wire.read && wire.result==MPU_OK)memcpy(bytes,wire.bytes,wire.count);
    return wire.result;
}
void light_start(void)
{
    if (!(ADC1->CR&ADC_CR_ADEN)) { ADC1->CR|=ADC_CR_ADEN; return; }
    ADC1->ISR=ADC_ISR_EOC|ADC_ISR_OVR;
    ADC_SAMPLE_GPIO_Port->BSRR=ADC_SAMPLE_Pin;
    ADC1->CR|=ADC_CR_ADSTART;
}
bool light_finish(uint16_t *counts)
{
    bool ok=(ADC1->ISR&ADC_ISR_EOC)!=0;
    if (ok) *counts=ADC1->DR;
    ADC_SAMPLE_GPIO_Port->BRR=ADC_SAMPLE_Pin;
    return ok;
}

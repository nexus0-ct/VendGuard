#include "flash_step.h"
#include "main.h"
#include <string.h>
bool flash_launch(unsigned off,const uint8_t *word,bool erase)
{
    if (off>4088 || (off&7) || (FLASH->SR & (FLASH_SR_BSY1|FLASH_SR_CFGBSY))) return false;
    if (HAL_FLASH_Lock()!=HAL_OK || HAL_FLASH_Unlock()!=HAL_OK) return false;
    FLASH->SR=FLASH_FLAG_SR_ERROR|FLASH_FLAG_EOP;
    if (erase) {
        MODIFY_REG(FLASH->CR,FLASH_CR_PNB|FLASH_CR_PG,FLASH_CR_PER|((14U+off/2048U)<<FLASH_CR_PNB_Pos));
        SET_BIT(FLASH->CR,FLASH_CR_STRT);
    } else {
        volatile uint32_t *dest=(volatile uint32_t *)(0x08007000U+off);
        if (dest[0]!=UINT32_MAX || dest[1]!=UINT32_MAX) { HAL_FLASH_Lock();return false; }
        uint32_t pair[2];memcpy(pair,word,8);
        SET_BIT(FLASH->CR,FLASH_CR_PG);
        uint32_t mask=__get_PRIMASK();__disable_irq();
        dest[0]=pair[0];__ISB();dest[1]=pair[1];__set_PRIMASK(mask);
    }
    return true;
}
int flash_check(void)
{
    if (FLASH->SR&(FLASH_SR_BSY1|FLASH_SR_CFGBSY)) return 0;
    bool ok=!(FLASH->SR&FLASH_FLAG_SR_ERROR);
    CLEAR_BIT(FLASH->CR,FLASH_CR_PER|FLASH_CR_PG|FLASH_CR_PNB);
    HAL_FLASH_Lock(); return ok?1:-1;
}

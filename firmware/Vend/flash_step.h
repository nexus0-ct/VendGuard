#ifndef VEND_FLASH_STEP_H
#define VEND_FLASH_STEP_H
#include <stdbool.h>
#include <stdint.h>
bool flash_launch(unsigned off,const uint8_t *word,bool erase);
int flash_check(void);
#endif

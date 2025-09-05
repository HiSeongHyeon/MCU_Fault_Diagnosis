#pragma once
#include <stdint.h>
void DWT_Init(void);
static inline uint32_t DWT_Cyccnt(void){ return *(volatile uint32_t*)0xE0001004; }

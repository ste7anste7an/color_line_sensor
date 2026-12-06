#pragma once
#include <stdint.h>
#define FLASH_COMPLETE 0
inline void FLASH_Unlock(){}
inline void FLASH_Lock(){}
inline int FLASH_ErasePage(uint32_t){return 0;}
inline int FLASH_ProgramHalfWord(uint32_t,uint16_t){return 0;}

#ifndef __MYFLASH_H
#define __MYFLASH_H

#include <stdint.h>

void MyFLASH_ErasePage(uint32_t PageAddress);
void MyFLASH_ProgramHalfWord(uint32_t Address, uint16_t Data);
uint16_t MyFLASH_ReadHalfWord(uint32_t Address);

#endif
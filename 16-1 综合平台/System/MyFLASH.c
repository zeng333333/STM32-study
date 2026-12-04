#include "stm32f10x.h"                  // Device header

/**
  * 函    数：擦除一页内部 Flash（STM32F103C8 每页 1KB）
  * 参    数：PageAddress 页起始地址，需 1KB 对齐
  * 返 回 值：无
  */
void MyFLASH_ErasePage(uint32_t PageAddress)
{
	FLASH_Unlock();
	FLASH_ErasePage(PageAddress);
	FLASH_Lock();
}

/**
  * 函    数：编程一个半字（必须指向已擦除区域）
  * 参    数：Address 地址；Data 数据
  * 返 回 值：无
  */
void MyFLASH_ProgramHalfWord(uint32_t Address, uint16_t Data)
{
	FLASH_Unlock();
	FLASH_ProgramHalfWord(Address, Data);
	FLASH_Lock();
}

uint16_t MyFLASH_ReadHalfWord(uint32_t Address)
{
	return *((__IO uint16_t *)Address);
}
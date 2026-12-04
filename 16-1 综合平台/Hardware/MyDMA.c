#include "stm32f10x.h"                  // Device header

static uint16_t MyDMA_Size;				//本通道要搬运的半字个数

/**
  * 函    数：存储器到存储器 DMA 初始化
  * 参    数：AddrA 源地址；AddrB 目的地址；Size 半字个数
  * 返 回 值：无
  * 说    明：使用 DMA1_CH4（CH1 已被 ADC 占用），普通模式，每次搬运需重新调用 MyDMA_Transfer
  */
void MyDMA_Init(uint32_t AddrA, uint32_t AddrB, uint16_t Size)
{
	MyDMA_Size = Size;

	RCC_AHBPeriphClockCmd(RCC_AHBPeriph_DMA1, ENABLE);

	DMA_InitTypeDef DMA_InitStructure;
	DMA_InitStructure.DMA_PeripheralBaseAddr = AddrA;
	DMA_InitStructure.DMA_PeripheralDataSize = DMA_PeripheralDataSize_HalfWord;
	DMA_InitStructure.DMA_PeripheralInc = DMA_PeripheralInc_Enable;
	DMA_InitStructure.DMA_MemoryBaseAddr = AddrB;
	DMA_InitStructure.DMA_MemoryDataSize = DMA_MemoryDataSize_HalfWord;
	DMA_InitStructure.DMA_MemoryInc = DMA_MemoryInc_Enable;
	DMA_InitStructure.DMA_DIR = DMA_DIR_PeripheralSRC;
	DMA_InitStructure.DMA_BufferSize = Size;
	DMA_InitStructure.DMA_Mode = DMA_Mode_Normal;
	DMA_InitStructure.DMA_M2M = DMA_M2M_Enable;
	DMA_InitStructure.DMA_Priority = DMA_Priority_Medium;
	DMA_Init(DMA1_Channel4, &DMA_InitStructure);

	DMA_Cmd(DMA1_Channel4, DISABLE);
}

/**
  * 函    数：启动一次搬运并等待完成
  * 参    数：无
  * 返 回 值：无
  * 说    明：普通模式，每次搬运前都要重装计数器
  */
void MyDMA_Transfer(void)
{
	DMA_Cmd(DMA1_Channel4, DISABLE);
	DMA_SetCurrDataCounter(DMA1_Channel4, MyDMA_Size);
	DMA_Cmd(DMA1_Channel4, ENABLE);

	while (DMA_GetFlagStatus(DMA1_FLAG_TC4) == RESET);
	DMA_ClearFlag(DMA1_FLAG_TC4);
}
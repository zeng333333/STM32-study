#include "stm32f10x.h"                  // Device header

/**
  * 函    数：状态灯初始化
  * 参    数：无
  * 返 回 值：无
  * 说    明：PC13 为板载 LED，低电平点亮；该脚驱动能力仅 3mA，故用 2MHz 输出
  */
void LED_Init(void)
{
	RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOC, ENABLE);	//开启GPIOC的时钟

	GPIO_InitTypeDef GPIO_InitStructure;
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_Out_PP;
	GPIO_InitStructure.GPIO_Pin = GPIO_Pin_13;
	GPIO_InitStructure.GPIO_Speed = GPIO_Speed_2MHz;
	GPIO_Init(GPIOC, &GPIO_InitStructure);

	GPIO_SetBits(GPIOC, GPIO_Pin_13);						//默认输出高电平，灯灭
}

void LED_ON(void)
{
	GPIO_ResetBits(GPIOC, GPIO_Pin_13);						//低电平点亮
}

void LED_OFF(void)
{
	GPIO_SetBits(GPIOC, GPIO_Pin_13);						//高电平熄灭
}

void LED_Turn(void)
{
	if (GPIO_ReadOutputDataBit(GPIOC, GPIO_Pin_13) == 0)
	{
		GPIO_SetBits(GPIOC, GPIO_Pin_13);
	}
	else
	{
		GPIO_ResetBits(GPIOC, GPIO_Pin_13);
	}
}
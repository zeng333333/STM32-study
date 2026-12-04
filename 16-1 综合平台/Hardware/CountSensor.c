#include "stm32f10x.h"                  // Device header

volatile uint16_t CountSensor_Count;		//对射式传感器的计数值，在中断中自增

/**
  * 函    数：对射式红外传感器初始化
  * 参    数：无
  * 返 回 值：无
  * 说    明：PB14 上拉输入，下降沿触发 EXTI14
  *           NVIC 分组在 main 中统一设置一次，此处不再重复配置
  */
void CountSensor_Init(void)
{
	RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOB, ENABLE);
	RCC_APB2PeriphClockCmd(RCC_APB2Periph_AFIO, ENABLE);	//外部中断必须开 AFIO 时钟

	GPIO_InitTypeDef GPIO_InitStructure;
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_IPU;
	GPIO_InitStructure.GPIO_Pin = GPIO_Pin_14;
	GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
	GPIO_Init(GPIOB, &GPIO_InitStructure);

	GPIO_EXTILineConfig(GPIO_PortSourceGPIOB, GPIO_PinSource14);	//PB14 映射到 EXTI14

	EXTI_InitTypeDef EXTI_InitStructure;
	EXTI_InitStructure.EXTI_Line = EXTI_Line14;
	EXTI_InitStructure.EXTI_LineCmd = ENABLE;
	EXTI_InitStructure.EXTI_Mode = EXTI_Mode_Interrupt;
	EXTI_InitStructure.EXTI_Trigger = EXTI_Trigger_Falling;		//下降沿触发
	EXTI_Init(&EXTI_InitStructure);

	NVIC_InitTypeDef NVIC_InitStructure;
	NVIC_InitStructure.NVIC_IRQChannel = EXTI15_10_IRQn;
	NVIC_InitStructure.NVIC_IRQChannelCmd = ENABLE;
	NVIC_InitStructure.NVIC_IRQChannelPreemptionPriority = 1;
	NVIC_InitStructure.NVIC_IRQChannelSubPriority = 1;
	NVIC_Init(&NVIC_InitStructure);
}

uint16_t CountSensor_Get(void)
{
	return CountSensor_Count;
}

void CountSensor_Clear(void)
{
	CountSensor_Count = 0;
}

/**
  * 函    数：EXTI15_10 中断服务函数
  * 参    数：无
  * 返 回 值：无
  * 说    明：中断中再次确认 PB14 为低，过滤掉边沿已过、电平已回升的抖动
  */
void EXTI15_10_IRQHandler(void)
{
	if (EXTI_GetITStatus(EXTI_Line14) == SET)
	{
		if (GPIO_ReadInputDataBit(GPIOB, GPIO_Pin_14) == 0)
		{
			if (CountSensor_Count < 0xFFFF)
			{
				CountSensor_Count ++;
			}
		}
		EXTI_ClearITPendingBit(EXTI_Line14);
	}
}
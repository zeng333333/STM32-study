#include "stm32f10x.h"                  // Device header

volatile uint8_t SampleFlag;			//1Hz 采样节拍标志

/**
  * 函    数：1Hz 采样节拍初始化（TIM1，不占引脚）
  * 参    数：无
  * 返 回 值：无
  * 说    明：PSC = 7200-1、ARR = 10000-1，72MHz / 7200 / 10000 = 1Hz
  *           P5 起 TIM4 改为舵机 PWM，节拍改用 TIM1 的更新中断
  */
void Timer_Init(void)
{
	RCC_APB2PeriphClockCmd(RCC_APB2Periph_TIM1, ENABLE);

	TIM_InternalClockConfig(TIM1);

	TIM_TimeBaseInitTypeDef TIM_TimeBaseInitStructure;
	TIM_TimeBaseInitStructure.TIM_ClockDivision = TIM_CKD_DIV1;
	TIM_TimeBaseInitStructure.TIM_CounterMode = TIM_CounterMode_Up;
	TIM_TimeBaseInitStructure.TIM_Period = 10000 - 1;
	TIM_TimeBaseInitStructure.TIM_Prescaler = 7200 - 1;
	TIM_TimeBaseInitStructure.TIM_RepetitionCounter = 0;
	TIM_TimeBaseInit(TIM1, &TIM_TimeBaseInitStructure);

	TIM_ClearFlag(TIM1, TIM_FLAG_Update);
	TIM_ITConfig(TIM1, TIM_IT_Update, ENABLE);

	NVIC_InitTypeDef NVIC_InitStructure;
	NVIC_InitStructure.NVIC_IRQChannel = TIM1_UP_IRQn;
	NVIC_InitStructure.NVIC_IRQChannelCmd = ENABLE;
	NVIC_InitStructure.NVIC_IRQChannelPreemptionPriority = 2;
	NVIC_InitStructure.NVIC_IRQChannelSubPriority = 1;
	NVIC_Init(&NVIC_InitStructure);

	TIM_Cmd(TIM1, ENABLE);
}

/**
  * 函    数：TIM1 中断服务函数
  * 参    数：无
  * 返 回 值：无
  * 说    明：只置标志，采样与打印都放在主循环，避免中断里做长耗时操作
  */
void TIM1_UP_IRQHandler(void)
{
	if (TIM_GetITStatus(TIM1, TIM_IT_Update) == SET)
	{
		SampleFlag = 1;
		TIM_ClearITPendingBit(TIM1, TIM_IT_Update);
	}
}
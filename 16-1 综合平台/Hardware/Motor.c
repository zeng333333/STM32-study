#include "stm32f10x.h"                  // Device header
#include "Motor.h"

static int16_t MotorSpeed;				//最近一次设定的速度，-100~100

/**
  * 函    数：直流电机 PWM + 方向初始化
  * 参    数：无
  * 返 回 值：无
  * 说    明：PA2 = TIM2_CH3 输出 PWM，PSC 36-1、ARR 100-1 -> 20kHz；
  *           PA3 = IN1、PB1 = IN2，控制 H 桥方向
  */
void Motor_Init(void)
{
	GPIO_InitTypeDef GPIO_InitStructure;
	TIM_TimeBaseInitTypeDef TIM_TimeBaseInitStructure;
	TIM_OCInitTypeDef TIM_OCInitStructure;

	RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA | RCC_APB2Periph_GPIOB, ENABLE);
	RCC_APB1PeriphClockCmd(RCC_APB1Periph_TIM2, ENABLE);

	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_AF_PP;
	GPIO_InitStructure.GPIO_Pin = GPIO_Pin_2;
	GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
	GPIO_Init(GPIOA, &GPIO_InitStructure);				//PA2 复用推挽

	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_Out_PP;
	GPIO_InitStructure.GPIO_Pin = GPIO_Pin_3;
	GPIO_Init(GPIOA, &GPIO_InitStructure);				//PA3 = IN1

	GPIO_InitStructure.GPIO_Pin = GPIO_Pin_1;
	GPIO_Init(GPIOB, &GPIO_InitStructure);				//PB1 = IN2

	TIM_InternalClockConfig(TIM2);

	TIM_TimeBaseInitStructure.TIM_ClockDivision = TIM_CKD_DIV1;
	TIM_TimeBaseInitStructure.TIM_CounterMode = TIM_CounterMode_Up;
	TIM_TimeBaseInitStructure.TIM_Period = 100 - 1;
	TIM_TimeBaseInitStructure.TIM_Prescaler = 36 - 1;
	TIM_TimeBaseInitStructure.TIM_RepetitionCounter = 0;
	TIM_TimeBaseInit(TIM2, &TIM_TimeBaseInitStructure);

	TIM_OCStructInit(&TIM_OCInitStructure);				//结构体全部字段先给默认值，避免栈上垃圾
	TIM_OCInitStructure.TIM_OCMode = TIM_OCMode_PWM1;
	TIM_OCInitStructure.TIM_OutputState = TIM_OutputState_Enable;
	TIM_OCInitStructure.TIM_Pulse = 0;
	TIM_OCInitStructure.TIM_OCPolarity = TIM_OCPolarity_High;
	TIM_OC3Init(TIM2, &TIM_OCInitStructure);
	TIM_OC3PreloadConfig(TIM2, TIM_OCPreload_Enable);

	TIM_ARRPreloadConfig(TIM2, ENABLE);
	TIM_Cmd(TIM2, ENABLE);
}

/**
  * 函    数：设定电机速度
  * 参    数：Speed -100~100，正转 / 反转由 IN1、IN2 决定
  * 返 回 值：无
  */
void Motor_SetSpeed(int16_t Speed)
{
	uint16_t Duty;

	if (Speed > 100)  { Speed = 100;  }
	if (Speed < -100) { Speed = -100; }

	if (Speed > 0)
	{
		GPIO_SetBits(GPIOA, GPIO_Pin_3);
		GPIO_ResetBits(GPIOB, GPIO_Pin_1);
	}
	else if (Speed < 0)
	{
		GPIO_ResetBits(GPIOA, GPIO_Pin_3);
		GPIO_SetBits(GPIOB, GPIO_Pin_1);
	}
	else
	{
		GPIO_ResetBits(GPIOA, GPIO_Pin_3);
		GPIO_ResetBits(GPIOB, GPIO_Pin_1);
	}

	Duty = (uint16_t)((Speed >= 0) ? Speed : -Speed);
	TIM_SetCompare3(TIM2, Duty);
	MotorSpeed = Speed;
}

/**
  * 函    数：读回最近一次设定的速度
  * 参    数：无
  * 返 回 值：-100~100
  */
int16_t Motor_GetSpeed(void)
{
	return MotorSpeed;
}
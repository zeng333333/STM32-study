#include "stm32f10x.h"                  // Device header
#include "Servo.h"

static uint8_t ServoAngle;

/**
  * 函    数：舵机 PWM 初始化
  * 参    数：无
  * 返 回 值：无
  * 说    明：PB6 = TIM4_CH1，PSC 72-1、ARR 20000-1 -> 50Hz；
  *           高电平 0.5~2.5ms 对应 0~180 度，即 CCR 500~2500
  */
void Servo_Init(void)
{
	GPIO_InitTypeDef GPIO_InitStructure;
	TIM_TimeBaseInitTypeDef TIM_TimeBaseInitStructure;
	TIM_OCInitTypeDef TIM_OCInitStructure;

	RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOB, ENABLE);
	RCC_APB1PeriphClockCmd(RCC_APB1Periph_TIM4, ENABLE);

	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_AF_PP;
	GPIO_InitStructure.GPIO_Pin = GPIO_Pin_6;
	GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
	GPIO_Init(GPIOB, &GPIO_InitStructure);

	TIM_InternalClockConfig(TIM4);

	TIM_TimeBaseInitStructure.TIM_ClockDivision = TIM_CKD_DIV1;
	TIM_TimeBaseInitStructure.TIM_CounterMode = TIM_CounterMode_Up;
	TIM_TimeBaseInitStructure.TIM_Period = 20000 - 1;
	TIM_TimeBaseInitStructure.TIM_Prescaler = 72 - 1;
	TIM_TimeBaseInitStructure.TIM_RepetitionCounter = 0;
	TIM_TimeBaseInit(TIM4, &TIM_TimeBaseInitStructure);

	TIM_OCStructInit(&TIM_OCInitStructure);
	TIM_OCInitStructure.TIM_OCMode = TIM_OCMode_PWM1;
	TIM_OCInitStructure.TIM_OutputState = TIM_OutputState_Enable;
	TIM_OCInitStructure.TIM_Pulse = 500;
	TIM_OCInitStructure.TIM_OCPolarity = TIM_OCPolarity_High;
	TIM_OC1Init(TIM4, &TIM_OCInitStructure);
	TIM_OC1PreloadConfig(TIM4, TIM_OCPreload_Enable);

	TIM_ARRPreloadConfig(TIM4, ENABLE);
	TIM_Cmd(TIM4, ENABLE);

	ServoAngle = 0;
}

/**
  * 函    数：设定舵机角度
  * 参    数：Angle 0~180
  * 返 回 值：无
  */
void Servo_SetAngle(uint8_t Angle)
{
	if (Angle > 180) { Angle = 180; }
	TIM_SetCompare1(TIM4, (uint16_t)(500 + (uint16_t)Angle * 2000 / 180));
	ServoAngle = Angle;
}

/**
  * 函    数：读回当前角度
  * 参    数：无
  * 返 回 值：0~180
  */
uint8_t Servo_GetAngle(void)
{
	return ServoAngle;
}
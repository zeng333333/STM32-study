#include "stm32f10x.h"                  // Device header
#include "Encoder.h"

/**
  * 函    数：编码器接口初始化
  * 参    数：无
  * 返 回 值：无
  * 说    明：TIM3 部分重映射后 CH1=PB4、CH2=PB5；
  *           PB4 出厂是 NJTRST，必须先关 JTAG 才能当复用输入（SWD 仍保留）
  */
void Encoder_Init(void)
{
	GPIO_InitTypeDef GPIO_InitStructure;
	TIM_TimeBaseInitTypeDef TIM_TimeBaseInitStructure;

	RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOB | RCC_APB2Periph_AFIO, ENABLE);
	RCC_APB1PeriphClockCmd(RCC_APB1Periph_TIM3, ENABLE);

	GPIO_PinRemapConfig(GPIO_Remap_SWJ_JTAGDisable, ENABLE);	//释放 PB4，保留 SWD
	GPIO_PinRemapConfig(GPIO_PartialRemap_TIM3, ENABLE);		//TIM3_CH1/CH2 -> PB4/PB5

	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_IPU;
	GPIO_InitStructure.GPIO_Pin = GPIO_Pin_4 | GPIO_Pin_5;
	GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
	GPIO_Init(GPIOB, &GPIO_InitStructure);

	TIM_TimeBaseInitStructure.TIM_ClockDivision = TIM_CKD_DIV1;
	TIM_TimeBaseInitStructure.TIM_CounterMode = TIM_CounterMode_Up;
	TIM_TimeBaseInitStructure.TIM_Period = 65536 - 1;
	TIM_TimeBaseInitStructure.TIM_Prescaler = 1 - 1;
	TIM_TimeBaseInitStructure.TIM_RepetitionCounter = 0;
	TIM_TimeBaseInit(TIM3, &TIM_TimeBaseInitStructure);

	TIM_EncoderInterfaceConfig(TIM3, TIM_EncoderMode_TI12,
	                           TIM_ICPolarity_Rising, TIM_ICPolarity_Rising);

	TIM_SetCounter(TIM3, 0);
	TIM_Cmd(TIM3, ENABLE);
}

/**
  * 函    数：读取编码器计数增量
  * 参    数：无
  * 返 回 值：自上次调用以来的计数差，正反转符号相反
  */
int16_t Encoder_Get(void)
{
	int16_t Value = (int16_t)TIM_GetCounter(TIM3);
	TIM_SetCounter(TIM3, 0);
	return Value;
}

/**
  * 函    数：把 TIM3 切换成 PWM 输入模式
  * 参    数：无
  * 返 回 值：无
  * 说    明：与编码器模式共用 TIM3，二者不能同时工作；
  *           PWM 输入要求 IC1、IC2 都来自 TI1，用 TIM_PWMIConfig 一次配好
  */
void Encoder_InitPwmi(void)
{
	TIM_ICInitTypeDef TIM_ICInitStructure;

	TIM_Cmd(TIM3, DISABLE);

	GPIO_InitTypeDef GPIO_InitStructure;
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_IPU;
	GPIO_InitStructure.GPIO_Pin = GPIO_Pin_4 | GPIO_Pin_5;
	GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
	GPIO_Init(GPIOB, &GPIO_InitStructure);

	TIM_TimeBaseInitTypeDef TIM_TimeBaseInitStructure;
	TIM_TimeBaseInitStructure.TIM_ClockDivision = TIM_CKD_DIV1;
	TIM_TimeBaseInitStructure.TIM_CounterMode = TIM_CounterMode_Up;
	TIM_TimeBaseInitStructure.TIM_Period = 65536 - 1;
	TIM_TimeBaseInitStructure.TIM_Prescaler = 72 - 1;			//1MHz 计数，量 1Hz~1MHz
	TIM_TimeBaseInitStructure.TIM_RepetitionCounter = 0;
	TIM_TimeBaseInit(TIM3, &TIM_TimeBaseInitStructure);

	TIM_ICInitStructure.TIM_Channel = TIM_Channel_1;
	TIM_ICInitStructure.TIM_ICPolarity = TIM_ICPolarity_Rising;
	TIM_ICInitStructure.TIM_ICSelection = TIM_ICSelection_DirectTI;
	TIM_ICInitStructure.TIM_ICPrescaler = TIM_ICPSC_DIV1;
	TIM_ICInitStructure.TIM_ICFilter = 0xF;
	TIM_PWMIConfig(TIM3, &TIM_ICInitStructure);

	TIM_SelectInputTrigger(TIM3, TIM_TS_TI1FP1);
	TIM_SelectSlaveMode(TIM3, TIM_SlaveMode_Reset);
	TIM_Cmd(TIM3, ENABLE);
}

/**
  * 函    数：读取 PWMI 测量结果
  * 参    数：Freq 频率（Hz）；Duty 占空比（0.1% 为单位）
  * 返 回 值：无
  */
void Encoder_ReadPwmi(uint32_t *Freq, uint16_t *Duty)
{
	uint16_t Period = (uint16_t)TIM_GetCapture1(TIM3);	//一个完整周期的高电平+低电平
	uint16_t High   = (uint16_t)TIM_GetCapture2(TIM3);	//高电平时间

	if (Period == 0)
	{
		*Freq = 0;
		*Duty = 0;
		return;
	}

	*Freq = 1000000UL / Period;						//计数时钟 1MHz
	*Duty = (uint16_t)((uint32_t)High * 1000UL / Period);
}
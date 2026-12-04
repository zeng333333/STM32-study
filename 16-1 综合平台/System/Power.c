#include "stm32f10x.h"                  // Device header
#include "Power.h"
#include "Delay.h"

/**
  * 函    数：取本次复位来源
  * 参    数：无
  * 返 回 值：静态字符串
  * 说    明：调用后需由调用方执行 RCC_ClearFlag()，否则标志会一直保留
  */
const char *Power_ResetSourceText(void)
{
	if (RCC_GetFlagStatus(RCC_FLAG_IWDGRST) != RESET) { return "IWDG"; }
	if (RCC_GetFlagStatus(RCC_FLAG_WWDGRST) != RESET) { return "WWDG"; }
	if (RCC_GetFlagStatus(RCC_FLAG_SFTRST)  != RESET) { return "SW";   }
	if (RCC_GetFlagStatus(RCC_FLAG_PORRST)  != RESET) { return "POR";  }
	if (RCC_GetFlagStatus(RCC_FLAG_PINRST)  != RESET) { return "NRST"; }
	return "STANDBY";					//待机唤醒不置任何标准复位标志，走的正是这里
}

/**
  * 函    数：独立看门狗初始化
  * 参    数：无
  * 返 回 值：无
  * 说    明：LSI 40kHz / 64 = 625Hz，重装值 2499 -> (2499+1)/625 = 4 秒
  *           LSI 有频偏，实际在 3~5 秒之间，只适合兜底，不能当定时器
  */
void Power_IWDG_Init(void)
{
	IWDG_WriteAccessCmd(IWDG_WriteAccess_Enable);
	IWDG_SetPrescaler(IWDG_Prescaler_64);
	IWDG_SetReload(2499);
	IWDG_ReloadCounter();				//先预置计数器，再使能
	IWDG_Enable();
}

/**
  * 函    数：进入睡眠模式
  * 参    数：无
  * 返 回 值：无
  * 说    明：只关 CPU 时钟，外设照常运行，任意中断都能唤醒
  */
void Power_EnterSleep(void)
{
	__WFI();
}

/**
  * 函    数：配置 RTC 闹钟并把闹钟事件接到 EXTI17
  * 参    数：Seconds 多久之后触发
  * 返 回 值：无
  * 说    明：Stop / Standby 都靠它把 CPU 唤醒；原工程缺 RTC_ITConfig 与 EXTI17，
  *           所以闹钟实际上无法唤醒待机
  */
static void RTC_AlarmConfig(uint32_t Seconds)
{
	EXTI_InitTypeDef EXTI_InitStructure;
	NVIC_InitTypeDef NVIC_InitStructure;

	RCC_APB1PeriphClockCmd(RCC_APB1Periph_PWR | RCC_APB1Periph_BKP, ENABLE);
	PWR_BackupAccessCmd(ENABLE);

	RTC_SetAlarm(RTC_GetCounter() + Seconds);
	RTC_WaitForLastTask();

	RTC_ClearFlag(RTC_FLAG_ALR);
	RTC_ITConfig(RTC_IT_ALR, ENABLE);
	RTC_WaitForLastTask();

	EXTI_InitStructure.EXTI_Line = EXTI_Line17;
	EXTI_InitStructure.EXTI_Mode = EXTI_Mode_Interrupt;
	EXTI_InitStructure.EXTI_Trigger = EXTI_Trigger_Rising;
	EXTI_InitStructure.EXTI_LineCmd = ENABLE;
	EXTI_Init(&EXTI_InitStructure);

	NVIC_InitStructure.NVIC_IRQChannel = RTCAlarm_IRQn;
	NVIC_InitStructure.NVIC_IRQChannelPreemptionPriority = 1;
	NVIC_InitStructure.NVIC_IRQChannelSubPriority = 0;
	NVIC_InitStructure.NVIC_IRQChannelCmd = ENABLE;
	NVIC_Init(&NVIC_InitStructure);
}

/**
  * 函    数：进入停止模式（由 RTC 闹钟定时唤醒）
  * 参    数：无
  * 返 回 值：无
  * 说    明：唤醒后系统时钟被切回 HSI 8MHz，必须重新 SystemInit 才能回到 72MHz；
  *           闹钟周期取 3 秒，短于 IWDG 的 4 秒，避免休眠时被看门狗复位
  */
void Power_EnterStop(void)
{
	RCC_APB1PeriphClockCmd(RCC_APB1Periph_PWR, ENABLE);

	RTC_AlarmConfig(3);
	IWDG_ReloadCounter();

	PWR_EnterSTOPMode(PWR_Regulator_ON, PWR_STOPEntry_WFI);

	SystemInit();						//恢复 HSE + PLL，回到 72MHz
}

/**
  * 函    数：进入待机模式（RTC 闹钟唤醒）
  * 参    数：Seconds 多久后唤醒，建议小于 4 秒（IWDG 仍在计数）
  * 返 回 值：无，唤醒后等同复位，不会返回到调用点
  */
void Power_EnterStandby(uint32_t Seconds)
{
	RTC_AlarmConfig(Seconds);
	IWDG_ReloadCounter();

	PWR_ClearFlag(PWR_FLAG_WU);
	PWR_EnterSTANDBYMode();
}

/**
  * 函    数：窗口看门狗演示
  * 参    数：无
  * 返 回 值：无
  * 说    明：PCLK1 = 36MHz 时每个计数约 0.91ms，初值 0x7F 到复位约 58ms；
  *           函数内故意延时 100ms 不喂狗，必然触发复位，用于观察 RST=WWDG
  */
void Power_WWDG_Demo(void)
{
	RCC_APB1PeriphClockCmd(RCC_APB1Periph_WWDG, ENABLE);

	WWDG_SetPrescaler(WWDG_Prescaler_8);
	WWDG_SetWindowValue(0x40 | 0x35);		//窗口 0x75：早于此时喂狗也会复位
	WWDG_Enable(0x7F);						//初值 0x7F

	Delay_ms(100);							//故意不喂，约 58ms 后复位
}

/**
  * 函    数：RTC 闹钟中断服务函数
  * 参    数：无
  * 返 回 值：无
  * 说    明：待机唤醒不依赖中断服务内容，清标志即可
  */
void RTCAlarm_IRQHandler(void)
{
	if (EXTI_GetITStatus(EXTI_Line17) != RESET)
	{
		RTC_ClearITPendingBit(RTC_IT_ALR);
		RTC_WaitForLastTask();
		EXTI_ClearITPendingBit(EXTI_Line17);
	}
}
#include "stm32f10x.h"                  // Device header
#include "MyRTC.h"
#include <time.h>

uint16_t MyRTC_Time[] = {2023, 1, 1, 23, 59, 55};	//年、月、日、时、分、秒

#define RTC_SRC_LSE		1
#define RTC_SRC_LSI		2

uint8_t MyRTC_Source;								//实际使用的 RTC 时钟源：1=LSE，2=LSI

/**
  * 函    数：启动 LSE，带超时
  * 参    数：无
  * 返 回 值：1 起振成功，0 超时（多半是板上没有 32.768kHz 晶振或负载电容不匹配）
  */
static uint8_t RTC_StartLSE(void)
{
	uint32_t Timeout = 0x000FFFFF;

	RCC_LSEConfig(RCC_LSE_ON);
	while (RCC_GetFlagStatus(RCC_FLAG_LSERDY) != SET)
	{
		Timeout --;
		if (Timeout == 0)
		{
			RCC_LSEConfig(RCC_LSE_OFF);
			return 0;
		}
	}
	return 1;
}

/**
  * 函    数：启动 LSI
  * 参    数：无
  * 返 回 值：无
  */
static void RTC_StartLSI(void)
{
	RCC_LSICmd(ENABLE);
	while (RCC_GetFlagStatus(RCC_FLAG_LSIRDY) != SET);
}

/**
  * 函    数：RTC初始化
  * 参    数：无
  * 返 回 值：无
  * 说    明：优先用 LSE（32768 分频，走时准）；LSE 超时则自动回退 LSI（40000 分频）
  *           实际使用的时钟源记录在 BKP_DR2，复位后据此重新使能对应时钟
  */
void MyRTC_Init(void)
{
	RCC_APB1PeriphClockCmd(RCC_APB1Periph_PWR, ENABLE);
	RCC_APB1PeriphClockCmd(RCC_APB1Periph_BKP, ENABLE);

	PWR_BackupAccessCmd(ENABLE);

	if (BKP_ReadBackupRegister(BKP_DR1) != 0xA5A5)
	{
		/*首次配置：确定时钟源*/
		if (RTC_StartLSE())
		{
			RCC_RTCCLKConfig(RCC_RTCCLKSource_LSE);
			BKP_WriteBackupRegister(BKP_DR2, RTC_SRC_LSE);
		}
		else
		{
			RTC_StartLSI();
			RCC_RTCCLKConfig(RCC_RTCCLKSource_LSI);
			BKP_WriteBackupRegister(BKP_DR2, RTC_SRC_LSI);
		}

		RCC_RTCCLKCmd(ENABLE);
		RTC_WaitForSynchro();
		RTC_WaitForLastTask();

		/*预分频必须在 RTC 时钟使能之后写，否则不生效*/
		if (BKP_ReadBackupRegister(BKP_DR2) == RTC_SRC_LSI)
		{
			RTC_SetPrescaler(40000 - 1);			//LSI 40kHz
		}
		else
		{
			RTC_SetPrescaler(32768 - 1);			//LSE 32.768kHz
		}
		RTC_WaitForLastTask();

		MyRTC_SetTime();

		BKP_WriteBackupRegister(BKP_DR1, 0xA5A5);
	}
	else
	{
		/*非首次：复位后 RCC 寄存器被清，需按上次记录的源重新使能*/
		if (BKP_ReadBackupRegister(BKP_DR2) == RTC_SRC_LSI)
		{
			RTC_StartLSI();
			RCC_RTCCLKConfig(RCC_RTCCLKSource_LSI);
		}
		else
		{
			RTC_StartLSE();
			RCC_RTCCLKConfig(RCC_RTCCLKSource_LSE);
		}

		RCC_RTCCLKCmd(ENABLE);
		RTC_WaitForSynchro();
		RTC_WaitForLastTask();
	}
	MyRTC_Source = BKP_ReadBackupRegister(BKP_DR2);
}

/**
  * 函    数：把 MyRTC_Time 数组写入 RTC 计数器
  * 参    数：无
  * 返 回 值：无
  */
void MyRTC_SetTime(void)
{
	time_t time_cnt;
	struct tm time_date;

	time_date.tm_year = MyRTC_Time[0] - 1900;
	time_date.tm_mon  = MyRTC_Time[1] - 1;
	time_date.tm_mday = MyRTC_Time[2];
	time_date.tm_hour = MyRTC_Time[3];
	time_date.tm_min  = MyRTC_Time[4];
	time_date.tm_sec  = MyRTC_Time[5];

	time_cnt = mktime(&time_date) - 8 * 60 * 60;		//东八区换算
	RTC_SetCounter(time_cnt);
	RTC_WaitForLastTask();
}

/**
  * 函    数：读 RTC 计数器并刷新 MyRTC_Time 数组
  * 参    数：无
  * 返 回 值：无
  */
void MyRTC_ReadTime(void)
{
	time_t time_cnt;
	struct tm time_date;

	time_cnt = RTC_GetCounter() + 8 * 60 * 60;
	time_date = *localtime(&time_cnt);

	MyRTC_Time[0] = time_date.tm_year + 1900;
	MyRTC_Time[1] = time_date.tm_mon + 1;
	MyRTC_Time[2] = time_date.tm_mday;
	MyRTC_Time[3] = time_date.tm_hour;
	MyRTC_Time[4] = time_date.tm_min;
	MyRTC_Time[5] = time_date.tm_sec;
}
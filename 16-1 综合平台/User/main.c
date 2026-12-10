#include "stm32f10x.h"                  // Device header
#include "Delay.h"
#include "OLED.h"
#include "Serial.h"
#include "LED.h"
#include "Key.h"
#include "Buzzer.h"
#include "LightSensor.h"
#include "CountSensor.h"
#include "AD.h"
#include "MPU6050.h"
#include "MyRTC.h"
#include "Timer.h"
#include "MyDMA.h"
#include "W25Q64.h"
#include "MySPI.h"
#include "Logger.h"
#include "Store.h"
#include "Power.h"
#include "Motor.h"
#include "Servo.h"
#include "Encoder.h"

/* 系统存储区固定地址，取自 15-2 读取芯片ID 工程 */
#define UID_BASE        0x1FFFF7E8      // 96 位产品唯一身份标识，共 6 个半字
#define FLASH_SIZE_ADDR 0x1FFFF7E0      // Flash 容量，单位 KB

#define PAGE_COUNT      7               // 页面数：系统/环境/计数/睡眠/采集/姿态/运动
#define SLEEP_OFF       0               // 睡眠等级：不睡（调试）
#define SLEEP_SLEEP     1               // 睡眠等级：空闲时进入 Sleep
#define SLEEP_STOP      4               // 睡眠等级：串口静默 5 秒后进入 Stop

uint16_t UID[6];                        // 上电读一次，后续上报复用
static uint8_t CurrentPage;             // 当前 OLED 页面
static uint8_t SleepLevel;              // 当前睡眠等级（0/1/4），由串口 sleepmode 命令修改
static int16_t AccX, AccY, AccZ, GyroX, GyroY, GyroZ;	// MPU6050 六轴数据
static uint16_t AD_Snapshot[2];         // AD_Value 的 M2M DMA 快照（两路）
static uint16_t SampleCount;            // 已采样次数
static uint8_t MPU_Present;             // 1 = 检测到 MPU6050，0 = 未接
static uint8_t W25Q_Present;            // 1 = 检测到 W25Q64，0 = 未接
static const char *ResetSrc;            // 本次复位的来源，开机时抓一次
static int16_t EncDelta;                // 最近一次编码器计数增量
static int16_t KnobValue;               // 旋钮当前值（舵机角度或电机占空比）
static uint8_t KnobTarget;              // 旋钮控制对象：0=关闭 1=舵机 2=电机
static uint8_t W25Q_MID;                // 最近一次读到的厂商 ID
static uint16_t W25Q_DID;               // 最近一次读到的设备 ID

/*采样与打印（定义在文件后部，先声明）*/
static void DoSample(void);
static void PrintSample(void);
static void PrintAD(void);
static void PrintMPU(void);
static void PrintTime(void);
static void PrintDump(uint16_t Count);
static void PrintHexFrame(void);
static uint16_t ParseNumberArg(const char *Line, uint16_t Default);
static int16_t ParseSignedArg(const char *Line, int16_t Default);
static void PrintPinTest(void);
static void PrintLoopTest(void);

/**
  * 函    数：读取 96 位 UID 到全局数组
  * 参    数：无
  * 返 回 值：无
  */
static void ReadChipInfo(void)
{
	uint8_t i;
	for (i = 0; i < 6; i ++)
	{
		UID[i] = *((__IO uint16_t *)(UID_BASE + i * 2));
	}
}

/**
  * 函    数：通过 USART1 上报设备身份
  * 参    数：无
  * 返 回 值：无
  */
static void ReportChipInfo(void)
{
	uint16_t FlashSize = *((__IO uint16_t *)FLASH_SIZE_ADDR);

	Serial_Printf("MultiBench P5\r\n");
	Serial_Printf("UID: %04X%04X%04X%04X%04X%04X\r\n",
	              (unsigned int)UID[0], (unsigned int)UID[1], (unsigned int)UID[2],
	              (unsigned int)UID[3], (unsigned int)UID[4], (unsigned int)UID[5]);
	Serial_Printf("FLASH: %uKB\r\n", (unsigned int)FlashSize);
	Serial_Printf("RTC: %s\r\n", (MyRTC_Source == 2) ? "LSI 40kHz" : "LSE 32.768kHz");
	Serial_Printf("W25Q64: %s (MID=%02X DID=%04X)\r\n",
	              W25Q_Present ? "OK" : "NO",
	              (unsigned int)W25Q_MID, (unsigned int)W25Q_DID);
	Serial_Printf("LOG: %u frames, next sector %u\r\n",
	              (unsigned int)Logger_Count(), (unsigned int)Logger_Sector());
	Serial_Printf("CFG: sleep=%u rate=%u buzz=%u\r\n",
	              (unsigned int)g_Config.Mode, (unsigned int)g_Config.Rate, (unsigned int)g_Config.BuzzerEn);
	Serial_Printf("RST: %s\r\n", ResetSrc);
}

/**
  * 函    数：判断一条命令是否匹配指定名字
  * 参    数：Line 收到的整行；Name 期望的命令名（不含 @）
  * 返 回 值：1 匹配，0 不匹配
  * 说    明：允许带或不带前导 '@'，不区分大小写；
  *           命令名之后允许跟空格或 '=' 加参数（如 "dump 5"）
  */
static uint8_t IsCommand(const char *Line, const char *Name)
{
	char Ca, Cb;

	if (*Line == '@')
	{
		Line ++;
	}

	while (*Name != '\0')
	{
		if (*Line == '\0')
		{
			return 0;
		}
		Ca = *Line;
		Cb = *Name;
		if (Ca >= 'a' && Ca <= 'z') { Ca -= 32; }
		if (Cb >= 'a' && Cb <= 'z') { Cb -= 32; }
		if (Ca != Cb)
		{
			return 0;
		}
		Line ++;
		Name ++;
	}

	/*命令名之后必须是结束、空格或等号，避免 dumpx 误匹配 dump*/
	return (*Line == '\0' || *Line == ' ' || *Line == '=') ? 1 : 0;
}

/**
  * 函    数：解析 "sleepmode 0|1|4" / "sleepmode=4" / "@SLEEPMODE=4"
  * 参    数：Line 收到的整行
  * 参    数：Level 解析出的睡眠等级（输出参数）
  * 返 回 值：1 解析成功，0 不是合法命令
  * 说    明：只接受 0（不睡）、1（Sleep）、4（Stop）三个有效等级，
  *           其余数值（2/3）为历史遗留，不再接受。
  */
static uint8_t ParseSleepModeValue(const char *Line, uint8_t *Level)
{
	uint8_t Value = 0;

	if (*Line == '@')
	{
		Line ++;
	}
	/*命令名必须是 sleepmode，不区分大小写（9 个字符）*/
	if ((Line[0] != 's' && Line[0] != 'S') ||
	    (Line[1] != 'l' && Line[1] != 'L') ||
	    (Line[2] != 'e' && Line[2] != 'E') ||
	    (Line[3] != 'e' && Line[3] != 'E') ||
	    (Line[4] != 'p' && Line[4] != 'P') ||
	    (Line[5] != 'm' && Line[5] != 'M') ||
	    (Line[6] != 'o' && Line[6] != 'O') ||
	    (Line[7] != 'd' && Line[7] != 'D') ||
	    (Line[8] != 'e' && Line[8] != 'E'))
	{
		return 0;
	}
	Line += 9;

	if (*Line != '=' && *Line != ' ' && *Line != ':') { return 0; }
	Line ++;
	while (*Line == ' ') { Line ++; }
	if (*Line < '0' || *Line > '9') { return 0; }

	while (*Line >= '0' && *Line <= '9')
	{
		Value = Value * 10 + (uint8_t)(*Line - '0');
		if (Value > SLEEP_STOP) { return 0; }
		Line ++;
	}
	if (*Line != '\0') { return 0; }

	/*只接受 0 / 1 / 4 三个有效等级*/
	if (Value != SLEEP_OFF && Value != SLEEP_SLEEP && Value != SLEEP_STOP)
	{
		return 0;
	}

	*Level = Value;
	return 1;
}

/**
  * 函    数：打印帮助信息
  * 参    数：无
  * 返 回 值：无
  */
static void PrintHelp(void)
{
	Serial_SendString("=== MultiBench Help ===\r\n");
	Serial_SendString("Build: P5 PWR+WDG\r\n");
	Serial_SendString("Commands:\r\n");
	Serial_SendString("  help             show this message\r\n");
	Serial_SendString("  uid              read 96-bit chip UID\r\n");
	Serial_SendString("  ping             link test\r\n");
	Serial_SendString("  sleepmode 0|1|4 set idle sleep: 0=off 1=Sleep 4=Stop\r\n");
	Serial_SendString("  sample / @SAMPLE one frame: T + A1 A2 + MPU\r\n");
	Serial_SendString("  ad     / @AD     read A1 A2 only\r\n");
	Serial_SendString("  mpu    / @MPU    read MPU6050 six axis\r\n");
	Serial_SendString("  time   / @TIME   read RTC time\r\n");
	Serial_SendString("  log    / @LOG    append one frame now\r\n");
	Serial_SendString("  dump   / @DUMP n dump latest n frames (CSV)\r\n");
	Serial_SendString("  hex    / @HEX    one frame in HEX + CRC16\r\n");
	Serial_SendString("  clear  / @CLEAR  reset log pointer\r\n");
	Serial_SendString("  cfg    / @CFG    show saved config\r\n");
	Serial_SendString("  save   / @SAVE   save sleepmode to internal flash\r\n");
	Serial_SendString("  sleep            enter Sleep (any IRQ wakes)\r\n");
	Serial_SendString("  stop             enter Stop (RTC 3s / PB14 wakes)\r\n");
	Serial_SendString("  standby          enter Standby (RTC wakes, resets)\r\n");
	Serial_SendString("  wwdg             WWDG demo, resets in ~58ms\r\n");
	Serial_SendString("  motor n          PA2 PWM, n = -100~100\r\n");
	Serial_SendString("  servo n          PB6 servo, n = 0~180\r\n");
	Serial_SendString("  enc              read encoder delta (PB4/PB5)\r\n");
	Serial_SendString("  knob n           knob -> 0:off 1:servo 2:motor\r\n");
	Serial_SendString("  pwmi / encmode   switch TIM3 to PWM input / back\r\n");
	Serial_SendString("  din              PB4/PB5 level + TIM3 CNT + CCR3\r\n");
	Serial_SendString("  dinp             pull-down test on PB4/PB5\r\n");
	Serial_SendString("  spi    / @SPI    raw W25Q64 ID + first 8 bytes\r\n");
	Serial_Printf("Sleep level: %u\r\n", (unsigned int)SleepLevel);
}

/**
  * 函    数：解析并执行一条命令
  * 参    数：Line 收到的整行（不含回车换行）
  * 返 回 值：无
  */
static void HandleCommand(char *Line)
{
	if (IsCommand(Line, "help"))
	{
		PrintHelp();
	}
	else if (IsCommand(Line, "uid"))
	{
		ReportChipInfo();
	}
	else if (IsCommand(Line, "ping"))
	{
		Serial_SendString("PONG\r\n");
	}
	else if (IsCommand(Line, "sample"))
	{
		PrintSample();
	}
	else if (IsCommand(Line, "ad"))
	{
		PrintAD();
	}
	else if (IsCommand(Line, "mpu"))
	{
		PrintMPU();
	}
	else if (IsCommand(Line, "time"))
	{
		PrintTime();
	}
	else if (IsCommand(Line, "log"))
	{
		if (!W25Q_Present)
		{
			Serial_SendString("W25Q64=NO\r\n");
		}
		else
		{
			DoSample();
			Serial_Printf("OK LOG total=%u sector=%u off=%u\r\n",
			              (unsigned int)Logger_Count(),
			              (unsigned int)Logger_Sector(),
			              (unsigned int)Logger_Offset());
		}
	}
	else if (IsCommand(Line, "dump"))
	{
		PrintDump(ParseNumberArg(Line, 10));
	}
	else if (IsCommand(Line, "clear"))
	{
		if (!W25Q_Present)
		{
			Serial_SendString("W25Q64=NO\r\n");
		}
		else
		{
			Logger_Clear();
			Serial_SendString("OK CLEARED\r\n");
		}
	}
	else if (IsCommand(Line, "cfg"))
	{
		Serial_Printf("CFG magic=%04X sleep=%u rate=%u buzz=%u\r\n",
		              (unsigned int)g_Config.Magic, (unsigned int)g_Config.Mode,
		              (unsigned int)g_Config.Rate, (unsigned int)g_Config.BuzzerEn);
	}
	else if (IsCommand(Line, "save"))
	{
		g_Config.Mode = SleepLevel;
		Store_Save();
		Serial_SendString("OK SAVED\r\n");
	}
	else if (IsCommand(Line, "hex"))
	{
		PrintHexFrame();
	}
	else if (IsCommand(Line, "spi"))
	{
		uint8_t Mid = 0;
		uint16_t Did = 0;
		uint8_t Buf[8];

		W25Q64_ReadID(&Mid, &Did);
		Serial_Printf("SPI1 MID=%02X DID=%04X\r\n", (unsigned int)Mid, (unsigned int)Did);
		W25Q64_ReadData(0x000000, Buf, 8);
		Serial_Printf("MEM[0..7]=%02X %02X %02X %02X %02X %02X %02X %02X\r\n",
		              (unsigned int)Buf[0], (unsigned int)Buf[1], (unsigned int)Buf[2], (unsigned int)Buf[3],
		              (unsigned int)Buf[4], (unsigned int)Buf[5], (unsigned int)Buf[6], (unsigned int)Buf[7]);
	}
	else if (IsCommand(Line, "pin"))
	{
		PrintPinTest();
	}
	else if (IsCommand(Line, "loop"))
	{
		PrintLoopTest();
	}
	else if (IsCommand(Line, "reg"))
	{
		Serial_Printf("SPI1 CR1=%04X CR2=%04X SR=%04X\r\n",
		              (unsigned int)SPI1->CR1, (unsigned int)SPI1->CR2, (unsigned int)SPI1->SR);
		Serial_Printf("GPIOA CRL=%08X CRH=%08X\r\n",
		              (unsigned int)GPIOA->CRL, (unsigned int)GPIOA->CRH);
	}
	else if (IsCommand(Line, "motor"))
	{
		int16_t v = ParseSignedArg(Line, 0);
		KnobTarget = 0;							//手动给 PWM 时退出旋钮控制
		Motor_SetSpeed(v);
		Serial_Printf("OK MOTOR=%d\r\n", (int)v);
	}
	else if (IsCommand(Line, "servo"))
	{
		uint8_t a = (uint8_t)ParseNumberArg(Line, 0);
		KnobTarget = 0;							//手动给角度时退出旋钮控制
		Servo_SetAngle(a);
		Serial_Printf("OK SERVO=%u\r\n", (unsigned int)Servo_GetAngle());
	}
	else if (IsCommand(Line, "din"))
	{
		Serial_Printf("DIN B4=%u B5=%u A4=%u A5=%u A6=%u A7=%u\r\n",
		              (unsigned int)GPIO_ReadInputDataBit(GPIOB, GPIO_Pin_4),
		              (unsigned int)GPIO_ReadInputDataBit(GPIOB, GPIO_Pin_5),
		              (unsigned int)GPIO_ReadInputDataBit(GPIOA, GPIO_Pin_4),
		              (unsigned int)GPIO_ReadInputDataBit(GPIOA, GPIO_Pin_5),
		              (unsigned int)GPIO_ReadInputDataBit(GPIOA, GPIO_Pin_6),
		              (unsigned int)GPIO_ReadInputDataBit(GPIOA, GPIO_Pin_7));
		Serial_Printf("    CNT=%u CCR3=%u IN1=%u IN2=%u MAPR=%08X\r\n",
		              (unsigned int)TIM_GetCounter(TIM3),
		              (unsigned int)TIM_GetCapture3(TIM2),
		              (unsigned int)GPIO_ReadOutputDataBit(GPIOA, GPIO_Pin_3),
		              (unsigned int)GPIO_ReadOutputDataBit(GPIOB, GPIO_Pin_1),
		              (unsigned int)AFIO->MAPR);
		Serial_Printf("    T4 CR1=%04X CCER=%04X CNT=%u CCR1=%u\r\n",
		              (unsigned int)TIM4->CR1, (unsigned int)TIM4->CCER,
		              (unsigned int)TIM4->CNT, (unsigned int)TIM4->CCR1);
	}
	else if (IsCommand(Line, "dinp"))
	{
		GPIO_InitTypeDef GPIO_InitStructure;
		unsigned int d4, d5;

		GPIO_InitStructure.GPIO_Mode = GPIO_Mode_IPD;
		GPIO_InitStructure.GPIO_Pin = GPIO_Pin_4 | GPIO_Pin_5;
		GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
		GPIO_Init(GPIOB, &GPIO_InitStructure);
		Delay_ms(5);
		d4 = (unsigned int)GPIO_ReadInputDataBit(GPIOB, GPIO_Pin_4);
		d5 = (unsigned int)GPIO_ReadInputDataBit(GPIOB, GPIO_Pin_5);

		GPIO_InitStructure.GPIO_Mode = GPIO_Mode_IPU;
		GPIO_Init(GPIOB, &GPIO_InitStructure);

		Serial_Printf("DINP pulldown B4=%u B5=%u  (0=floating/no signal, 1=driven high)\r\n", d4, d5);
	}
	else if (IsCommand(Line, "enc"))
	{
		EncDelta = Encoder_Get();
		Serial_Printf("ENC delta=%d\r\n", (int)EncDelta);
	}
	else if (IsCommand(Line, "knob"))
	{
		uint8_t t = (uint8_t)ParseNumberArg(Line, KnobTarget);

		if (t > 2) t = 0;
		KnobTarget = t;
		if (t != 0)
		{
			Encoder_Init();						//确保 TIM3 处于编码器模式（可能刚做过 pwmi 测试）
		}
		if (t == 1) KnobValue = Servo_GetAngle();
		if (t == 2) KnobValue = Motor_GetSpeed();
		Encoder_Get();							//丢掉切换瞬间的残留计数
		Serial_Printf("OK KNOB=%u VAL=%d\r\n", (unsigned int)t, (int)KnobValue);
	}
	else if (IsCommand(Line, "pwmi"))
	{
		uint32_t Freq = 0;
		uint16_t Duty = 0;

		Encoder_InitPwmi();
		Delay_ms(300);							//等至少一个完整周期被捕获
		Encoder_ReadPwmi(&Freq, &Duty);
		Serial_Printf("PWMI F=%luHz D=%u.%u%%\r\n",
		              (unsigned long)Freq, (unsigned int)(Duty / 10), (unsigned int)(Duty % 10));
	}
	else if (IsCommand(Line, "encmode"))
	{
		Encoder_Init();
		Serial_SendString("OK ENCODER mode\r\n");
	}
	else if (IsCommand(Line, "sleep"))
	{
		Serial_SendString("OK SLEEP\r\n");
		Delay_ms(20);
		Power_EnterSleep();
		Serial_SendString("WAKE\r\n");
	}
	else if (IsCommand(Line, "stop"))
	{
		Serial_SendString("OK STOP (RTC alarm 3s or block PB14 to wake)\r\n");
		Delay_ms(30);
		Power_EnterStop();
		Serial_SendString("WAKE (72MHz restored)\r\n");
	}
	else if (IsCommand(Line, "standby"))
	{
		Serial_SendString("OK STANDBY, wake by RTC alarm in 3s\r\n");
		Delay_ms(30);
		Power_EnterStandby(3);
	}
	else if (IsCommand(Line, "wwdg"))
	{
		Serial_SendString("OK WWDG DEMO, expect reset in ~58ms\r\n");
		Delay_ms(20);
		Power_WWDG_Demo();
	}
	else if (ParseSleepModeValue(Line, &SleepLevel))
	{
		Serial_Printf("OK_SLEEP=%u\r\n", (unsigned int)SleepLevel);
		if (CurrentPage == 3)
		{
			OLED_ShowNum(2, 7, SleepLevel, 1);
		}
	}
	else
	{
		Serial_SendString("ERROR_COMMAND\r\n");
		Serial_SendString("Send @HELP for commands\r\n");
	}
}

/**
  * 函    数：刷新当前页面中会变化的字段
  * 参    数：无
  * 返 回 值：无
  * 说    明：只重写值，不清屏，避免闪烁
  */
static void UpdateDynamic(void)
{
	if (CurrentPage == 1)
	{
		OLED_ShowNum(2, 8, LightSensor_Get(), 1);
		OLED_ShowString(3, 8, Buzzer_IsOn() ? "ON " : "OFF");
	}
	else if (CurrentPage == 2)
	{
		OLED_ShowNum(2, 7, CountSensor_Get(), 5);
	}
	else if (CurrentPage == 3)
	{
		OLED_ShowNum(2, 7, SleepLevel, 1);
	}
	else if (CurrentPage == 4)
	{
		OLED_ShowNum(2, 4, AD_Snapshot[0], 4);
		OLED_ShowNum(2, 12, AD_Snapshot[1], 4);

		OLED_ShowNum(3, 9, MyRTC_Time[3], 2);
		OLED_ShowString(3, 11, ":");
		OLED_ShowNum(3, 12, MyRTC_Time[4], 2);
		OLED_ShowString(3, 14, ":");
		OLED_ShowNum(3, 15, MyRTC_Time[5], 2);

		OLED_ShowNum(4, 3, SampleCount, 4);
		OLED_ShowNum(4, 12, (uint16_t)Logger_Count(), 4);
	}
	else if (CurrentPage == 5 && MPU_Present)
	{
		OLED_ShowSignedNum(2, 4, AccX, 5);
		OLED_ShowSignedNum(2, 12, AccY, 5);
		OLED_ShowSignedNum(3, 4, AccZ, 5);
		OLED_ShowSignedNum(3, 12, GyroX, 5);
		OLED_ShowSignedNum(4, 4, GyroY, 5);
		OLED_ShowSignedNum(4, 12, GyroZ, 5);
	}
	else if (CurrentPage == 6)
	{
		OLED_ShowSignedNum(2, 5, Motor_GetSpeed(), 4);
		OLED_ShowNum(2, 14, Servo_GetAngle(), 3);
		OLED_ShowSignedNum(3, 5, EncDelta, 5);
		OLED_ShowSignedNum(4, 6, KnobValue, 4);
		OLED_ShowString(4, 11, KnobTarget == 1 ? "SRV" : (KnobTarget == 2 ? "MOT" : "OFF"));
	}
}

/**
  * 函    数：采样一次（RTC 时间 + ADC 快照 + MPU6050），只更新全局变量
  * 参    数：无
  * 返 回 值：无
  */
static void DoSample(void)
{
	MyRTC_ReadTime();

	if (MPU_Present)
	{
		MPU6050_GetData(&AccX, &AccY, &AccZ, &GyroX, &GyroY, &GyroZ);
	}

	MyDMA_Transfer();					//AD_Value[2] -> AD_Snapshot[2]
	SampleCount ++;

	/*静默写入 W25Q64，不进串口*/
	if (W25Q_Present)
	{
		Logger_Append(RTC_GetCounter(), AD_Snapshot[0], AD_Snapshot[1], AccX, AccY, AccZ);
	}
}

/**
  * 函    数：响应 sample 命令，采集一帧并回送
  * 参    数：无
  * 返 回 值：无
  */
static void PrintSample(void)
{
	DoSample();

	Serial_Printf("$D,T=%04u-%02u-%02u %02u:%02u:%02u,A1=%u,A2=%u",
	              (unsigned int)MyRTC_Time[0], (unsigned int)MyRTC_Time[1], (unsigned int)MyRTC_Time[2],
	              (unsigned int)MyRTC_Time[3], (unsigned int)MyRTC_Time[4], (unsigned int)MyRTC_Time[5],
	              (unsigned int)AD_Snapshot[0], (unsigned int)AD_Snapshot[1]);

	if (MPU_Present)
	{
		Serial_Printf(",MPU=OK,AX=%d,AY=%d,AZ=%d,GX=%d,GY=%d,GZ=%d",
		              (int)AccX, (int)AccY, (int)AccZ, (int)GyroX, (int)GyroY, (int)GyroZ);
	}
	else
	{
		Serial_SendString(",MPU=NO  (check PB10/PB11)");
	}

	Serial_Printf(",N=%u\r\n", (unsigned int)SampleCount);
}

/**
  * 函    数：响应 ad 命令，只回两路电位器
  * 参    数：无
  * 返 回 值：无
  */
static void PrintAD(void)
{
	MyDMA_Transfer();
	Serial_Printf("AD A1=%u A2=%u\r\n",
	              (unsigned int)AD_Snapshot[0], (unsigned int)AD_Snapshot[1]);
}

/**
  * 函    数：响应 mpu 命令，只回六轴
  * 参    数：无
  * 返 回 值：无
  */
static void PrintMPU(void)
{
	if (!MPU_Present)
	{
		Serial_SendString("MPU=NO  (check PB10/PB11)\r\n");
		return;
	}

	MPU6050_GetData(&AccX, &AccY, &AccZ, &GyroX, &GyroY, &GyroZ);
	Serial_Printf("MPU AX=%d AY=%d AZ=%d GX=%d GY=%d GZ=%d\r\n",
	              (int)AccX, (int)AccY, (int)AccZ, (int)GyroX, (int)GyroY, (int)GyroZ);
}

/**
  * 函    数：响应 time 命令
  * 参    数：无
  * 返 回 值：无
  */
static void PrintTime(void)
{
	MyRTC_ReadTime();
	Serial_Printf("T=%04u-%02u-%02u %02u:%02u:%02u\r\n",
	              (unsigned int)MyRTC_Time[0], (unsigned int)MyRTC_Time[1], (unsigned int)MyRTC_Time[2],
	              (unsigned int)MyRTC_Time[3], (unsigned int)MyRTC_Time[4], (unsigned int)MyRTC_Time[5]);
	Serial_Printf("RTC source: %s\r\n", (MyRTC_Source == 2) ? "LSI 40kHz" : "LSE 32.768kHz");
}

/**
  * 函    数：取命令后面的十进制参数
  * 参    数：Line 命令行；Default 没有参数时的默认值
  * 返 回 值：解析出的数值
  */
static uint16_t ParseNumberArg(const char *Line, uint16_t Default)
{
	const char *P = Line;
	uint16_t Value = 0;
	uint8_t Found = 0;

	if (*P == '@')
	{
		P ++;
	}
	while (*P != '\0' && *P != ' ' && *P != '=')		//跳过命令名
	{
		P ++;
	}
	while (*P == ' ' || *P == '=')
	{
		P ++;
	}
	while (*P >= '0' && *P <= '9')
	{
		Value = (uint16_t)(Value * 10 + (*P - '0'));
		Found = 1;
		P ++;
	}
	return Found ? Value : Default;
}

/**
  * 函    数：取命令后面的带符号十进制参数
  * 参    数：Line 命令行；Default 没有参数时的默认值
  * 返 回 值：解析出的数值，允许前导 '-' 
  */
static int16_t ParseSignedArg(const char *Line, int16_t Default)
{
	const char *P = Line;
	int16_t Value = 0;
	uint8_t Found = 0;
	uint8_t Neg = 0;

	if (*P == '@') { P ++; }
	while (*P != '\0' && *P != ' ' && *P != '=') { P ++; }
	while (*P == ' ' || *P == '=') { P ++; }

	if (*P == '-') { Neg = 1; P ++; }

	while (*P >= '0' && *P <= '9')
	{
		Value = (int16_t)(Value * 10 + (*P - '0'));
		Found = 1;
		P ++;
	}
	if (!Found) { return Default; }
	return Neg ? (int16_t)(-Value) : Value;
}

/**
  * 函    数：按时间倒序导出最近 Count 帧
  * 参    数：Count 帧数
  * 返 回 值：无
  */
static void PrintDump(uint16_t Count)
{
	LogRecord_t Rec;
	uint32_t Total;
	uint16_t i;

	if (!W25Q_Present)
	{
		Serial_SendString("W25Q64=NO\r\n");
		return;
	}

	Total = Logger_Count();
	if (Total == 0)
	{
		Serial_SendString("LOG EMPTY\r\n");
		return;
	}

	if (Count == 0)
	{
		Count = 10;
	}
	if (Count > Total)
	{
		Count = (uint16_t)Total;
	}

	Serial_Printf("# dump %u of %u frames\r\n", (unsigned int)Count, (unsigned int)Total);
	Serial_SendString("# ts,A1,A2,AX,AY,AZ\r\n");

	for (i = 0; i < Count; i ++)
	{
		IWDG_ReloadCounter();				//导出可能耗时数秒，必须喂狗
		if (Logger_ReadByAge(i, &Rec))
		{
			Serial_Printf("%u,%u,%u,%d,%d,%d\r\n",
			              (unsigned int)Rec.Timestamp, (unsigned int)Rec.A1, (unsigned int)Rec.A2,
			              (int)Rec.AX, (int)Rec.AY, (int)Rec.AZ);
		}
		else
		{
			Serial_SendString("# CRC ERROR\r\n");
		}
	}
}

/**
  * 函    数：输出一帧 HEX 格式数据（16 字节 + CRC16 尾两字节）
  * 参    数：无
  * 返 回 值：无
  */
static void PrintHexFrame(void)
{
	uint8_t Frame[LOG_FRAME_SIZE];
	uint8_t i;

	DoSample();
	Logger_BuildFrame(RTC_GetCounter(), AD_Snapshot[0], AD_Snapshot[1], AccX, AccY, AccZ, Frame);

	Serial_SendString("$H ");
	for (i = 0; i < LOG_FRAME_SIZE; i ++)
	{
		Serial_Printf("%02X ", Frame[i]);
	}
	Serial_SendString("\r\n");
}

/**
  * 函    数：PA6 / PA7 物理连通性自检
  * 参    数：无
  * 返 回 值：无
  * 说    明：把 PA7 当普通输出、PA6 当上拉输入，分别输出 0 和 1 后读 PA6。
  *           测试完重新初始化 SPI1 恢复复用功能
  */
static void PrintPinTest(void)
{
	GPIO_InitTypeDef GPIO_InitStructure;
	uint8_t ReadLow, ReadHigh;

	GPIO_InitStructure.GPIO_Pin = GPIO_Pin_7;
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_Out_PP;
	GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
	GPIO_Init(GPIOA, &GPIO_InitStructure);

	GPIO_InitStructure.GPIO_Pin = GPIO_Pin_6;
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_IPU;
	GPIO_Init(GPIOA, &GPIO_InitStructure);

	GPIO_ResetBits(GPIOA, GPIO_Pin_7);
	Delay_ms(1);
	ReadLow = GPIO_ReadInputDataBit(GPIOA, GPIO_Pin_6);

	GPIO_SetBits(GPIOA, GPIO_Pin_7);
	Delay_ms(1);
	ReadHigh = GPIO_ReadInputDataBit(GPIOA, GPIO_Pin_6);

	Serial_Printf("PA7=0 -> PA6=%u ; PA7=1 -> PA6=%u\r\n",
	              (unsigned int)ReadLow, (unsigned int)ReadHigh);

	MySPI_Init();						//恢复 SPI1 复用
}

/**
  * 函    数：SPI 回环自检（需短接 PA6 与 PA7）
  * 参    数：无
  * 返 回 值：无
  * 说    明：发送可区分的字节并打印同时收到的值；
  *           短接时收到值应与发送值相同，不能用 0xFF 哑字节测
  */
static void PrintLoopTest(void)
{
	GPIO_InitTypeDef GPIO_InitStructure;
	uint8_t PinLow, PinHigh, R55;
	uint16_t SrAfter;

	/*第 1 步：用 GPIO 确认 PA6 / PA7 此刻是否真的短接*/
	GPIO_InitStructure.GPIO_Pin = GPIO_Pin_7;
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_Out_PP;
	GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
	GPIO_Init(GPIOA, &GPIO_InitStructure);

	GPIO_InitStructure.GPIO_Pin = GPIO_Pin_6;
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_IPU;
	GPIO_Init(GPIOA, &GPIO_InitStructure);

	GPIO_ResetBits(GPIOA, GPIO_Pin_7);
	Delay_ms(1);
	PinLow = GPIO_ReadInputDataBit(GPIOA, GPIO_Pin_6);

	GPIO_SetBits(GPIOA, GPIO_Pin_7);
	Delay_ms(1);
	PinHigh = GPIO_ReadInputDataBit(GPIOA, GPIO_Pin_6);

	/*第 2 步：恢复 SPI1 复用，再做回环*/
	MySPI_Init();

	MySPI_Start();
	R55 = MySPI_SwapByte(0x55);
	MySPI_Stop();
	SrAfter = SPI1->SR;

	Serial_Printf("PIN PA7=0->%u  PA7=1->%u\r\n",
	              (unsigned int)PinLow, (unsigned int)PinHigh);
	Serial_Printf("SPI 55->%02X  SR=%04X APB2ENR=%08X MAPR=%08X\r\n",
	              (unsigned int)R55, (unsigned int)SrAfter,
	              (unsigned int)RCC->APB2ENR, (unsigned int)AFIO->MAPR);
}

/**
  * 函    数：整屏重绘当前页面
  * 参    数：无
  * 返 回 值：无
  * 说    明：OLED 为 8x16 字库，每行 16 列
  */
static void DrawPage(void)
{
	OLED_Clear();
	OLED_ShowString(1, 1, "MultiBench P5");

	switch (CurrentPage)
	{
		case 0:
			OLED_ShowString(2, 1, "UID:");
			OLED_ShowHexNum(2, 5,  UID[0], 4);
			OLED_ShowHexNum(2, 9,  UID[1], 4);
			OLED_ShowHexNum(2, 13, UID[2], 4);
			OLED_ShowHexNum(3, 1,  UID[3], 4);
			OLED_ShowHexNum(3, 5,  UID[4], 4);
			OLED_ShowHexNum(3, 9,  UID[5], 4);
			break;

		case 1:
			OLED_ShowString(2, 1, "LIGHT:");
			OLED_ShowString(3, 1, "BUZZ :");
			break;

		case 2:
			OLED_ShowString(2, 1, "HITS:");
			OLED_ShowString(3, 1, "EXTI14 PB14");
			break;

		case 3:
			OLED_ShowString(2, 1, "SLEEP:");
			OLED_ShowString(3, 1, "sleepmode 0|1|4");
			break;

		case 4:
			OLED_ShowString(2, 1, "A1:");
			OLED_ShowString(2, 9, "A2:");
			OLED_ShowString(3, 1, "MPU:");
			OLED_ShowString(3, 5, MPU_Present ? "OK" : "NO");
			OLED_ShowString(4, 1, "N:");
			OLED_ShowString(4, 8, "LOG:");
			break;

		case 5:
			if (MPU_Present)
			{
				OLED_ShowString(2, 1, "AX:");
				OLED_ShowString(2, 9, "AY:");
				OLED_ShowString(3, 1, "AZ:");
				OLED_ShowString(3, 9, "GX:");
				OLED_ShowString(4, 1, "GY:");
				OLED_ShowString(4, 9, "GZ:");
			}
			else
			{
				OLED_ShowString(2, 1, "MPU NOT FOUND");
				OLED_ShowString(3, 1, "CHECK PB10/PB11");
			}
			break;

		case 6:
			OLED_ShowString(2, 1, "MOT:");
			OLED_ShowString(2, 10, "SRV:");
			OLED_ShowString(3, 1, "ENC:");
			OLED_ShowString(4, 1, "KNOB:");
			break;
	}

	/*页脚只在前四页显示，后两页第 4 行被数据占满*/
	if (CurrentPage <= 3)
	{
		OLED_ShowString(4, 1, "KEY:NEXT");
		OLED_ShowNum(4, 14, CurrentPage, 1);
		OLED_ShowString(4, 15, "/5");
	}

	UpdateDynamic();
}

int main(void)
{
	char LineCopy[SERIAL_RX_LINE_MAX];
	uint8_t i;
	uint16_t Tick = 0;					//10ms 计数，累计到 20 即 200ms 节拍
	uint16_t LedTick = 0;				//状态灯翻转计数
	uint8_t AlarmTick = 0;				//报警翻转计数
	uint16_t IdleTick = 0;				//睡眠等级 4 时串口静默计数，静默 5 秒才进 Stop

	/*NVIC 分组整个工程只配置一次，必须在各外设 NVIC_Init 之前*/
	NVIC_PriorityGroupConfig(NVIC_PriorityGroup_2);

	/*先抓复位来源再清标志，之后 banner 里才有 RST=WWDG / IWDG / POR 可看*/
	ResetSrc = Power_ResetSourceText();
	RCC_ClearFlag();

	/*模块初始化*/
	OLED_Init();						//PB8=SCL / PB9=SDA
	Serial_Init();						//PA9=TX / PA10=RX，9600 8N1
	LED_Init();							//PC13 状态灯
	Key_Init();							//PB6 翻页键
	Buzzer_Init();						//PB12 蜂鸣器
	LightSensor_Init();					//PB13 光敏
	CountSensor_Init();					//PB14 对射计数
	AD_Init();							//PA0~PA3 四通道 + DMA1_CH1 循环采样
	MPU6050_Init();						//PB10/PB11 硬件 I2C2
	MPU_Present = (MPU6050_GetID() == 0x68) ? 1 : 0;	//WHO_AM_I 为 0x68 说明模块在位

	W25Q64_Init();						//PA4~PA7 硬件 SPI1
	W25Q64_ReadID(&W25Q_MID, &W25Q_DID);
	W25Q_Present = ((W25Q_MID == 0xEF) || (W25Q_DID == 0x4017)) ? 1 : 0;	//厂商ID或设备ID任一匹配即在位
	if (W25Q_Present)
	{
		Logger_Init();					//恢复写指针并扫描当前扇区
	}

	Store_Init();						//内部 Flash 末页读取配置
	SleepLevel = (uint8_t)g_Config.Mode;
	/*仅接受 0/1/4，其余一律回落到"不睡"，避免历史脏值误触发低功耗*/
	if (SleepLevel != SLEEP_OFF && SleepLevel != SLEEP_SLEEP && SleepLevel != SLEEP_STOP)
	{
		SleepLevel = SLEEP_OFF;
	}
	MyRTC_Init();						//LSE 32.768kHz，1Hz 计数
	Timer_Init();						//TIM4 1Hz 采样节拍
	MyDMA_Init((uint32_t)AD_Value, (uint32_t)AD_Snapshot, 2);	//M2M 快照通道
	Motor_Init();						//PA2 PWM + PA3/PB1 方向
	Servo_Init();						//PB6 50Hz 舵机
	Encoder_Init();						//PB4/PB5 编码器（会关闭 JTAG，保留 SWD）
	Power_IWDG_Init();					//独立看门狗，约 4 秒兜底，必须最后初始化

	ReadChipInfo();
	ReportChipInfo();
	Serial_SendString("Send @HELP for commands\r\n");
	DrawPage();

	while (1)
	{
		/*1Hz 本地采样：只刷新 OLED，不向串口发送任何数据*/
		if (SampleFlag)
		{
			SampleFlag = 0;
			DoSample();
			UpdateDynamic();
		}

		/*串口命令*/
		if (Serial_RxFlag)
		{
			for (i = 0; i < SERIAL_RX_LINE_MAX; i ++)
			{
				LineCopy[i] = Serial_RxLine[i];
			}
			Serial_RxFlag = 0;
			IdleTick = 0;					//有命令就把静默计数清零，睡眠等级 4 下保持清醒

			Serial_Printf("RX: %s\r\n", LineCopy);
			HandleCommand(LineCopy);
		}

		/*翻页键：短鸣一声作为按键反馈*/
		if (Key_GetNum() == 1)
		{
			CurrentPage = (CurrentPage + 1) % PAGE_COUNT;
			DrawPage();
			Buzzer_ON();
			Delay_ms(30);
			Buzzer_OFF();
		}

		/*200ms 节拍：刷新页面、处理报警与状态灯*/
		Tick ++;
		if (Tick >= 20)
		{
			Tick = 0;
			UpdateDynamic();

			/*光敏输出 1（光弱）时间歇报警，每 3 拍翻转一次蜂鸣器*/
			if (LightSensor_Get() == 1)
			{
				AlarmTick ++;
				if (AlarmTick >= 3)
				{
					AlarmTick = 0;
					Buzzer_Turn();
				}
			}
			else
			{
				if (Buzzer_IsOn())
				{
					Buzzer_OFF();
				}
				AlarmTick = 0;
			}

			/*旋钮输入：每 200ms 读一次增量，累加后直接驱动舵机角度或电机占空比*/
			{
				int16_t d = Encoder_Get();

				EncDelta = d;
				if (KnobTarget == 1)
				{
					KnobValue = (int16_t)(KnobValue + d * 5);
					if (KnobValue < 0)   KnobValue = 0;
					if (KnobValue > 180) KnobValue = 180;
					Servo_SetAngle((uint8_t)KnobValue);
				}
				else if (KnobTarget == 2)
				{
					KnobValue = (int16_t)(KnobValue + d * 5);
					if (KnobValue < -100) KnobValue = -100;
					if (KnobValue > 100)  KnobValue = 100;
					Motor_SetSpeed(KnobValue);
				}
			}

			/*状态灯每 1s 翻转一次，指示主循环仍在运行*/
			LedTick ++;
			if (LedTick >= 5)
			{
				LedTick = 0;
				LED_Turn();
			}
		}

		/*喂狗放在主循环，绝不放中断里，否则卡死检测就失效了*/
		IWDG_ReloadCounter();

		/*按睡眠等级决定空闲行为：0=不睡，1=Sleep，4=串口静默 5 秒后 Stop（RTC 3s 唤醒）*/
		if (SleepLevel == SLEEP_STOP)
		{
			IdleTick ++;
			if (IdleTick >= 500)			//串口静默 5 秒才休眠，避免命令被 Stop 吞掉
			{
				IdleTick = 0;
				Power_EnterStop();
			}
		}
		else if (SleepLevel == SLEEP_SLEEP)
		{
			Power_EnterSleep();
		}

		Delay_ms(10);
	}
}
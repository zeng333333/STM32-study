#include "stm32f10x.h"                  // Device header
#include "W25Q64.h"
#include "Logger.h"

/* 存储布局：第 0 扇区存元数据，第 1~2047 扇区存日志帧，每帧 16 字节、每扇区 256 帧 */
#define META_ADDR               0x000000
#define DATA_START_SECTOR       1
#define DATA_SECTOR_COUNT       2047
#define SECTOR_SIZE             4096
#define META_MAGIC              0x5A5A
#define META_CRC_SEED           0xA5A5

static uint16_t LogSector;          /* 当前写入扇区号 */
static uint16_t LogOffset;          /* 当前扇区内已写帧数 0~255 */
static uint32_t LogTotal;           /* 累计帧数（回绕后继续累加） */

/**
  * 函    数：CRC16-CCITT
  * 参    数：Data 数据首地址；Len 长度
  * 返 回 值：16 位校验值
  */
uint16_t Logger_Crc16(const uint8_t *Data, uint16_t Len)
{
	uint16_t Crc = 0xFFFF;
	uint16_t i, j;

	for (i = 0; i < Len; i ++)
	{
		Crc ^= (uint16_t)Data[i] << 8;
		for (j = 0; j < 8; j ++)
		{
			if (Crc & 0x8000)
			{
				Crc = (uint16_t)((Crc << 1) ^ 0x1021);
			}
			else
			{
				Crc <<= 1;
			}
		}
	}
	return Crc;
}

/**
  * 函    数：打包一帧 16 字节日志
  * 参    数：Timestamp 秒计数器；A1 A2 两路 ADC；AX AY AZ 三轴加速度
  * 参    数：Frame 输出缓冲区，长度必须为 16
  * 返 回 值：无
  * 说    明：0~3 时间戳，4~5 A1，6~7 A2，8~13 三轴，14~15 CRC16
  */
void Logger_BuildFrame(uint32_t Timestamp, uint16_t A1, uint16_t A2,
                       int16_t AX, int16_t AY, int16_t AZ, uint8_t *Frame)
{
	uint16_t Crc;

	Frame[0] = (uint8_t)(Timestamp);
	Frame[1] = (uint8_t)(Timestamp >> 8);
	Frame[2] = (uint8_t)(Timestamp >> 16);
	Frame[3] = (uint8_t)(Timestamp >> 24);

	Frame[4] = (uint8_t)(A1);
	Frame[5] = (uint8_t)(A1 >> 8);
	Frame[6] = (uint8_t)(A2);
	Frame[7] = (uint8_t)(A2 >> 8);

	Frame[8]  = (uint8_t)((uint16_t)AX);
	Frame[9]  = (uint8_t)((uint16_t)AX >> 8);
	Frame[10] = (uint8_t)((uint16_t)AY);
	Frame[11] = (uint8_t)((uint16_t)AY >> 8);
	Frame[12] = (uint8_t)((uint16_t)AZ);
	Frame[13] = (uint8_t)((uint16_t)AZ >> 8);

	Crc = Logger_Crc16(Frame, 14);
	Frame[14] = (uint8_t)Crc;
	Frame[15] = (uint8_t)(Crc >> 8);
}

/**
  * 函    数：校验并解出帧内容
  * 参    数：Frame 16 字节帧；Rec 输出结构体
  * 返 回 值：1 有效，0 CRC 不符（掉电半写）
  */
static uint8_t Logger_ParseFrame(const uint8_t *Frame, LogRecord_t *Rec)
{
	uint16_t Crc = (uint16_t)Frame[14] | ((uint16_t)Frame[15] << 8);

	if (Crc != Logger_Crc16(Frame, 14))
	{
		return 0;
	}

	Rec->Timestamp = (uint32_t)Frame[0] | ((uint32_t)Frame[1] << 8) |
	                 ((uint32_t)Frame[2] << 16) | ((uint32_t)Frame[3] << 24);
	Rec->A1 = (uint16_t)Frame[4] | ((uint16_t)Frame[5] << 8);
	Rec->A2 = (uint16_t)Frame[6] | ((uint16_t)Frame[7] << 8);
	Rec->AX = (int16_t)((uint16_t)Frame[8]  | ((uint16_t)Frame[9]  << 8));
	Rec->AY = (int16_t)((uint16_t)Frame[10] | ((uint16_t)Frame[11] << 8));
	Rec->AZ = (int16_t)((uint16_t)Frame[12] | ((uint16_t)Frame[13] << 8));
	return 1;
}

/**
  * 函    数：把写指针写入第 0 扇区元数据区
  * 参    数：无
  * 返 回 值：无
  */
static void Logger_SaveMeta(void)
{
	uint8_t Buf[12];
	uint16_t w[5];
	uint16_t Crc;
	uint8_t i;

	w[0] = META_MAGIC;
	w[1] = LogSector;
	w[2] = LogOffset;
	w[3] = (uint16_t)(LogTotal & 0xFFFF);
	w[4] = (uint16_t)(LogTotal >> 16);

	Crc = (uint16_t)(w[0] ^ w[1] ^ w[2] ^ w[3] ^ w[4] ^ META_CRC_SEED);

	for (i = 0; i < 5; i ++)
	{
		Buf[i * 2]     = (uint8_t)(w[i]);
		Buf[i * 2 + 1] = (uint8_t)(w[i] >> 8);
	}
	Buf[10] = (uint8_t)Crc;
	Buf[11] = (uint8_t)(Crc >> 8);

	W25Q64_SectorErase(META_ADDR);
	W25Q64_PageProgram(META_ADDR, Buf, 12);
}

/**
  * 函    数：日志初始化
  * 参    数：无
  * 返 回 值：无
  * 说    明：读元数据；无效则从头开始。随后扫描当前扇区已写入的帧，
  *           修正掉电时来不及保存的扇区内偏移
  */
void Logger_Init(void)
{
	uint8_t Buf[LOG_FRAME_SIZE];
	uint16_t w[6];
	uint16_t Crc;
	LogRecord_t Rec;

	W25Q64_ReadData(META_ADDR, Buf, 12);
	w[0] = (uint16_t)Buf[0] | ((uint16_t)Buf[1] << 8);
	w[1] = (uint16_t)Buf[2] | ((uint16_t)Buf[3] << 8);
	w[2] = (uint16_t)Buf[4] | ((uint16_t)Buf[5] << 8);
	w[3] = (uint16_t)Buf[6] | ((uint16_t)Buf[7] << 8);
	w[4] = (uint16_t)Buf[8] | ((uint16_t)Buf[9] << 8);
	Crc  = (uint16_t)Buf[10] | ((uint16_t)Buf[11] << 8);

	if (w[0] == META_MAGIC &&
	    Crc == (uint16_t)(w[0] ^ w[1] ^ w[2] ^ w[3] ^ w[4] ^ META_CRC_SEED) &&
	    w[1] >= DATA_START_SECTOR &&
	    w[1] < DATA_START_SECTOR + DATA_SECTOR_COUNT &&
	    w[2] <= LOG_FRAMES_PER_SECTOR)
	{
		LogSector = w[1];
		LogOffset = w[2];
		LogTotal = (uint32_t)w[3] | ((uint32_t)w[4] << 16);
	}
	else
	{
		LogSector = DATA_START_SECTOR;
		LogOffset = 0;
		LogTotal = 0;
		W25Q64_SectorErase((uint32_t)LogSector * SECTOR_SIZE);
		Logger_SaveMeta();
	}

	/*扫描本扇区连续有效帧，补回掉电前的扇区内进度*/
	while (LogOffset < LOG_FRAMES_PER_SECTOR)
	{
		W25Q64_ReadData((uint32_t)LogSector * SECTOR_SIZE + (uint32_t)LogOffset * LOG_FRAME_SIZE,
		                Buf, LOG_FRAME_SIZE);
		if (!Logger_ParseFrame(Buf, &Rec))
		{
			break;
		}
		LogOffset ++;
		LogTotal ++;
	}

	/*扫描发现本扇区已写满：推进到下一扇区*/
	if (LogOffset >= LOG_FRAMES_PER_SECTOR)
	{
		LogSector ++;
		if (LogSector >= DATA_START_SECTOR + DATA_SECTOR_COUNT)
		{
			LogSector = DATA_START_SECTOR;
		}
		LogOffset = 0;
		W25Q64_SectorErase((uint32_t)LogSector * SECTOR_SIZE);
		Logger_SaveMeta();
	}
}

/**
  * 函    数：追加一帧日志
  * 参    数：同 Logger_BuildFrame
  * 返 回 值：1 写入成功
  */
uint8_t Logger_Append(uint32_t Timestamp, uint16_t A1, uint16_t A2,
                      int16_t AX, int16_t AY, int16_t AZ)
{
	uint8_t Frame[LOG_FRAME_SIZE];
	uint32_t Addr;

	if (LogOffset >= LOG_FRAMES_PER_SECTOR)
	{
		return 0;
	}

	Logger_BuildFrame(Timestamp, A1, A2, AX, AY, AZ, Frame);

	Addr = (uint32_t)LogSector * SECTOR_SIZE + (uint32_t)LogOffset * LOG_FRAME_SIZE;
	W25Q64_PageProgram(Addr, Frame, LOG_FRAME_SIZE);

	LogOffset ++;
	LogTotal ++;

	/*扇区写满：跳到下一扇区，先擦后写，并保存一次元数据*/
	if (LogOffset >= LOG_FRAMES_PER_SECTOR)
	{
		LogSector ++;
		if (LogSector >= DATA_START_SECTOR + DATA_SECTOR_COUNT)
		{
			LogSector = DATA_START_SECTOR;
		}
		LogOffset = 0;
		W25Q64_SectorErase((uint32_t)LogSector * SECTOR_SIZE);
		Logger_SaveMeta();
	}

	return 1;
}

/**
  * 函    数：按时间倒序读取第 Age 帧（0 为最新）
  * 参    数：Age 距最新一帧的偏移；Rec 输出
  * 返 回 值：1 读取成功且 CRC 有效
  */
uint8_t Logger_ReadByAge(uint16_t Age, LogRecord_t *Rec)
{
	uint32_t Idx;
	uint32_t SectorIdx;
	uint16_t Sec, Off;
	uint8_t Frame[LOG_FRAME_SIZE];

	if (Age >= LogTotal)
	{
		return 0;
	}

	Idx = LogTotal - 1 - Age;
	SectorIdx = Idx / LOG_FRAMES_PER_SECTOR;
	Sec = (uint16_t)(DATA_START_SECTOR + SectorIdx % DATA_SECTOR_COUNT);
	Off = (uint16_t)(Idx % LOG_FRAMES_PER_SECTOR);

	W25Q64_ReadData((uint32_t)Sec * SECTOR_SIZE + (uint32_t)Off * LOG_FRAME_SIZE,
	                Frame, LOG_FRAME_SIZE);

	return Logger_ParseFrame(Frame, Rec);
}

uint32_t Logger_Count(void)
{
	return LogTotal;
}

uint16_t Logger_Sector(void)
{
	return LogSector;
}

uint16_t Logger_Offset(void)
{
	return LogOffset;
}

/**
  * 函    数：清空日志（只重置指针，不做全片擦除）
  * 参    数：无
  * 返 回 值：无
  */
void Logger_Clear(void)
{
	LogSector = DATA_START_SECTOR;
	LogOffset = 0;
	LogTotal = 0;
	W25Q64_SectorErase((uint32_t)LogSector * SECTOR_SIZE);
	Logger_SaveMeta();
}
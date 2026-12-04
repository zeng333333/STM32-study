#ifndef __LOGGER_H
#define __LOGGER_H

#include <stdint.h>

#define LOG_FRAME_SIZE          16
#define LOG_FRAMES_PER_SECTOR   256

typedef struct
{
	uint32_t Timestamp;     /* RTC 秒计数器 */
	uint16_t A1;
	uint16_t A2;
	int16_t AX;
	int16_t AY;
	int16_t AZ;
} LogRecord_t;

void Logger_Init(void);
uint8_t Logger_Append(uint32_t Timestamp, uint16_t A1, uint16_t A2,
                      int16_t AX, int16_t AY, int16_t AZ);
uint8_t Logger_ReadByAge(uint16_t Age, LogRecord_t *Rec);   /* Age=0 为最新一帧 */
uint32_t Logger_Count(void);
uint16_t Logger_Sector(void);
uint16_t Logger_Offset(void);
void Logger_Clear(void);
uint16_t Logger_Crc16(const uint8_t *Data, uint16_t Len);
void Logger_BuildFrame(uint32_t Timestamp, uint16_t A1, uint16_t A2,
                       int16_t AX, int16_t AY, int16_t AZ, uint8_t *Frame);

#endif
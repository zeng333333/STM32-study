#ifndef __STORE_H
#define __STORE_H

#include <stdint.h>

#define STORE_ADDR      0x0800FC00      /* 内部 Flash 最后一页（1KB），链接脚本已把代码限制在 0xFC00 以内 */
#define STORE_MAGIC     0xA5C3

typedef struct
{
	uint16_t Magic;
	uint16_t Mode;          /* 上次的睡眠等级（0=不睡 / 1=Sleep / 4=Stop） */
	uint16_t Rate;          /* 采样率 Hz */
	uint16_t BuzzerEn;      /* 报警使能 */
	uint16_t Crc;           /* 前四个半字的校验 */
} Config_t;

extern Config_t g_Config;

void Store_Init(void);
void Store_Save(void);

#endif
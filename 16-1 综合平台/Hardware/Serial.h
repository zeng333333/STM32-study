#ifndef __SERIAL_H
#define __SERIAL_H

#include <stdio.h>
#include <stdint.h>

#define SERIAL_RX_LINE_MAX  64          /* 单行命令最大长度（含结束符） */

extern char Serial_RxLine[SERIAL_RX_LINE_MAX];   /* 收到的一整行（不含回车换行） */
extern volatile uint8_t Serial_RxFlag;           /* 行接收完成标志 */
extern volatile uint16_t Serial_RxCount;         /* 累计收到的完整行数，用于不依赖 TX 的自检 */

void Serial_Init(void);
void Serial_SendByte(uint8_t Byte);
void Serial_SendArray(uint8_t *Array, uint16_t Length);
void Serial_SendString(char *String);
void Serial_SendNumber(uint32_t Number, uint8_t Length);
void Serial_Printf(char *format, ...);

#endif
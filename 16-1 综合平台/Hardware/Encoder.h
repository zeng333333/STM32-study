#ifndef __ENCODER_H
#define __ENCODER_H

#include <stdint.h>

/* TIM3 部分重映射：CH1=PB4、CH2=PB5（PB4 需先关 JTAG，SWD 保留） */
void Encoder_Init(void);

/* 读一次计数增量并把计数器清零，返回 -32768~32767 */
int16_t Encoder_Get(void);

/* 把 TIM3 切成 PWM 输入（PWMI）模式，测外部信号的频率与占空比 */
void Encoder_InitPwmi(void);

/* 读 PWMI 结果：Freq 单位 Hz，Duty 单位 0.1%（0~1000） */
void Encoder_ReadPwmi(uint32_t *Freq, uint16_t *Duty);

#endif
#ifndef __TIMER_H
#define __TIMER_H

#include <stdint.h>

extern volatile uint8_t SampleFlag;     /* 1Hz 采样节拍标志，中断置位、主循环清零 */

void Timer_Init(void);

#endif
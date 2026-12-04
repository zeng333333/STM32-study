#ifndef __AD_H
#define __AD_H

#include <stdint.h>

extern uint16_t AD_Value[2];       /* ADC1 两通道转换结果，由 DMA 循环写入 */

void AD_Init(void);

#endif
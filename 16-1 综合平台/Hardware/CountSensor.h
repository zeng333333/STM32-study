#ifndef __COUNTSENSOR_H
#define __COUNTSENSOR_H

#include <stdint.h>

extern volatile uint16_t CountSensor_Count;

void CountSensor_Init(void);
uint16_t CountSensor_Get(void);
void CountSensor_Clear(void);

#endif
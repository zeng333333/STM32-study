#ifndef __SERVO_H
#define __SERVO_H

#include <stdint.h>

void Servo_Init(void);
void Servo_SetAngle(uint8_t Angle);		/* 0~180 度 */
uint8_t Servo_GetAngle(void);

#endif
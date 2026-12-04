#ifndef __MOTOR_H
#define __MOTOR_H

#include <stdint.h>

void Motor_Init(void);
void Motor_SetSpeed(int16_t Speed);		/* -100~100，负为反转 */
int16_t Motor_GetSpeed(void);

#endif
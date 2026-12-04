#ifndef __MYRTC_H
#define __MYRTC_H

#include <stdint.h>

extern uint16_t MyRTC_Time[6];     /* 年 月 日 时 分 秒 */
extern uint8_t MyRTC_Source;       /* 1 = LSE，2 = LSI */

void MyRTC_Init(void);
void MyRTC_SetTime(void);
void MyRTC_ReadTime(void);

#endif
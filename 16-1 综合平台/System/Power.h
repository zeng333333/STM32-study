#ifndef __POWER_H
#define __POWER_H

#include <stdint.h>

/* 取本次复位的来源，返回静态字符串（POR / NRST / IWDG / WWDG / SW） */
const char *Power_ResetSourceText(void);

/* 独立看门狗：LSI 40kHz / 64 分频 / 重装 2499 -> 约 4 秒超时 */
void Power_IWDG_Init(void);

/* 进入睡眠（Sleep）：CPU 停转，任意中断唤醒 */
void Power_EnterSleep(void);

/* 进入停止（Stop）：唤醒后时钟回到 HSI 8MHz，函数内部已调用 SystemInit 恢复 72MHz */
void Power_EnterStop(void);

/* 进入待机（Standby）：靠 RTC 闹钟唤醒，唤醒等同复位，函数不返回 */
void Power_EnterStandby(uint32_t Seconds);

/* 窗口看门狗演示：使能后故意阻塞，约 58ms 后触发复位 */
void Power_WWDG_Demo(void);

#endif
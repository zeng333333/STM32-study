#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include <sys/stat.h>
#include <sys/types.h>
#include "stm32f10x.h"

/* 链接脚本提供的符号 */
extern uint8_t _end;                                   /* .bss 结束地址，堆起点 */
extern uint8_t _estack;                                /* RAM 顶端，栈底 */

/**
  * 函    数：newlib 的堆增长函数（_sbrk 的底层实现）
  * 参    数：incr 需要增加的字节数
  * 返 回 值：分配到的首地址，失败返回 (void *)-1
  * 说    明：nano.specs 下 vsprintf 系列会引用 _sbrk，本工程不做动态分配，
  *           这里只给一个"够用即止"的静态堆，用于满足链接并留出余量
  */
void *_sbrk(ptrdiff_t incr)
{
	static uint8_t *HeapEnd = 0;
	uint8_t *PrevHeapEnd;

	if (HeapEnd == 0)
	{
		HeapEnd = &_end;                               /* 首次调用时初始化堆指针 */
	}

	PrevHeapEnd = HeapEnd;

	if ((uintptr_t)HeapEnd + (uintptr_t)incr > (uintptr_t)&_estack - 512)   /* 预留 512 字节栈空间 */
	{
		errno = ENOMEM;
		return (void *)-1;
	}

	HeapEnd += incr;
	return (void *)PrevHeapEnd;
}

/**
  * 函    数：newlib 的字符输出重定向
  * 参    数：file 文件描述符（忽略）；ptr 数据首地址；len 长度
  * 返 回 值：实际写出的字节数
  * 说    明：把 printf 输出到 USART1，波特率由 Serial_Init 决定；需先完成串口初始化
  */
int _write(int file, char *ptr, int len)
{
	int i;
	(void)file;

	for (i = 0; i < len; i ++)
	{
		while (USART_GetFlagStatus(USART1, USART_FLAG_TXE) == RESET);
		USART_SendData(USART1, (uint8_t)ptr[i]);
	}
	return len;
}

int _read(int file, char *ptr, int len)
{
	(void)file;
	(void)ptr;
	(void)len;
	return 0;                                          /* 本工程不用标准输入 */
}

int _close(int file)
{
	(void)file;
	return -1;
}

int _lseek(int file, int ptr, int dir)
{
	(void)file;
	(void)ptr;
	(void)dir;
	return 0;
}

int _isatty(int file)
{
	(void)file;
	return 1;
}

int _fstat(int file, struct stat *st)
{
	(void)file;
	st->st_mode = S_IFCHR;                             /* 按字符设备处理 */
	return 0;
}

int _kill(int pid, int sig)
{
	(void)pid;
	(void)sig;
	errno = EINVAL;
	return -1;
}

int _getpid(void)
{
	return 1;
}

void _exit(int status)
{
	(void)status;
	while (1);
}
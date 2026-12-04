#include "stm32f10x.h"                  // Device header
#include "Store.h"
#include "MyFLASH.h"

Config_t g_Config;

/**
  * 函    数：计算配置校验值
  * 参    数：Cfg 配置结构体
  * 返 回 值：异或校验结果
  */
static uint16_t Store_Crc(const Config_t *Cfg)
{
	return (uint16_t)(Cfg->Magic ^ Cfg->Mode ^ Cfg->Rate ^ Cfg->BuzzerEn ^ 0xA5A5);
}

/**
  * 函    数：从内部 Flash 末页加载配置
  * 参    数：无
  * 返 回 值：无
  * 说    明：魔数或校验不符时写入默认配置
  */
void Store_Init(void)
{
	uint16_t *p = (uint16_t *)&g_Config;

	p[0] = MyFLASH_ReadHalfWord(STORE_ADDR + 0);
	p[1] = MyFLASH_ReadHalfWord(STORE_ADDR + 2);
	p[2] = MyFLASH_ReadHalfWord(STORE_ADDR + 4);
	p[3] = MyFLASH_ReadHalfWord(STORE_ADDR + 6);
	p[4] = MyFLASH_ReadHalfWord(STORE_ADDR + 8);

	if (g_Config.Magic != STORE_MAGIC || g_Config.Crc != Store_Crc(&g_Config))
	{
		g_Config.Magic = STORE_MAGIC;
		g_Config.Mode = 0;
		g_Config.Rate = 1;
		g_Config.BuzzerEn = 1;
		g_Config.Crc = Store_Crc(&g_Config);
		Store_Save();
	}
}

/**
  * 函    数：把当前配置写回内部 Flash 末页
  * 参    数：无
  * 返 回 值：无
  * 说    明：先擦后写，5 个半字；只在用户显式保存时调用，避免频繁擦写
  */
void Store_Save(void)
{
	uint16_t *p = (uint16_t *)&g_Config;
	uint8_t i;

	g_Config.Crc = Store_Crc(&g_Config);

	MyFLASH_ErasePage(STORE_ADDR);
	for (i = 0; i < 5; i ++)
	{
		MyFLASH_ProgramHalfWord(STORE_ADDR + i * 2, p[i]);
	}
}
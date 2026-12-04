# ============================================================
#  MultiBench P1 底座 - STM32F103C8T6 (标准外设库)
#  内容：72MHz 时钟 + OLED(软件I2C) + USART1 + Delay + 读 UID
#  构建：make          清理：make clean
#  烧录：make flash    （需连接 ST-Link）
# ============================================================

TARGET = MultiBench
BUILD_DIR = build

# ---------- 工具链 ----------
PREFIX   = /Users/gdlocal/arm-gnu-toolchain/arm-gnu-toolchain-13.3.rel1-darwin-x86_64-arm-none-eabi/bin/arm-none-eabi-
CC       = $(PREFIX)gcc
AS       = $(PREFIX)gcc -x assembler-with-cpp
CP       = $(PREFIX)objcopy
SZ       = $(PREFIX)size
HEX      = $(CP) -O ihex
BIN      = $(CP) -O binary -S

# ---------- 芯片与编译选项 ----------
MCU       = -mcpu=cortex-m3 -mthumb
FPU       =
FLOAT-ABI =
DEFS      = -DUSE_STDPERIPH_DRIVER -DSTM32F10X_MD
CFLAGS    = $(MCU) $(FPU) $(FLOAT-ABI) $(DEFS) -g -Wall -O2 -ffunction-sections -fdata-sections
ASFLAGS   = $(MCU) $(FPU) $(FLOAT-ABI) -g
LDFLAGS   = $(MCU) $(FPU) $(FLOAT-ABI) -Tstm32f103c8t6_flash.ld \
            --specs=nano.specs -Wl,--gc-sections -Wl,-Map=$(BUILD_DIR)/$(TARGET).map

# ---------- 源文件 ----------
C_SOURCES = \
  $(wildcard Start/*.c) \
  $(wildcard Library/*.c) \
  $(wildcard System/*.c) \
  $(wildcard Hardware/*.c) \
  $(wildcard User/*.c)

# 中容量(STM32F103C8)启动文件（GNU 汇编版本，供 GCC 使用）
ASM_SOURCES = Start/startup_stm32f10x_md_gnu.s

# ---------- include 路径 ----------
INCLUDES = -IStart -ILibrary -ISystem -IHardware -IUser

# ---------- 目标文件 ----------
OBJECTS = $(addprefix $(BUILD_DIR)/,$(notdir $(C_SOURCES:.c=.o)))
vpath %.c $(sort $(dir $(C_SOURCES)))
OBJECTS += $(addprefix $(BUILD_DIR)/,$(notdir $(ASM_SOURCES:.s=.o)))
vpath %.s $(sort $(dir $(ASM_SOURCES)))

# ---------- 规则 ----------
all: $(BUILD_DIR)/$(TARGET).elf $(BUILD_DIR)/$(TARGET).hex $(BUILD_DIR)/$(TARGET).bin
	$(SZ) $(BUILD_DIR)/$(TARGET).elf

$(BUILD_DIR)/%.o: %.c Makefile | $(BUILD_DIR)
	$(CC) -c $(CFLAGS) $(INCLUDES) -o $@ $<

$(BUILD_DIR)/%.o: %.s Makefile | $(BUILD_DIR)
	$(AS) -c $(ASFLAGS) -o $@ $<

$(BUILD_DIR)/$(TARGET).elf: $(OBJECTS) Makefile
	$(CC) $(OBJECTS) $(LDFLAGS) -o $@

$(BUILD_DIR)/%.hex: $(BUILD_DIR)/%.elf | $(BUILD_DIR)
	$(HEX) $< $@

$(BUILD_DIR)/%.bin: $(BUILD_DIR)/%.elf | $(BUILD_DIR)
	$(BIN) $< $@

$(BUILD_DIR):
	mkdir -p $@

# ---------- 烧录（ST-Link） ----------
flash: all
	openocd -f interface/stlink.cfg -f target/stm32f1x.cfg \
		-c "program $(BUILD_DIR)/$(TARGET).elf verify reset exit"

clean:
	rm -rf $(BUILD_DIR)

.PHONY: all clean flash

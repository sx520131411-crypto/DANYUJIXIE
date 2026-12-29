# 郸宇机械 淬火炉固件 Makefile
#   make sim       - 电脑端测试与 13 页界面仿真
#   make firmware  - 编译 STM32G070CBT6 烧录文件 (.elf / .hex / .bin)

TARGET      ?= danyu_furnace
MCU_DEF     ?= -DSTM32G070xx -DDY_MCU_STM32G070CB=1
CUBE_G0_DIR ?= C:/Users/m1753/.platformio/packages/framework-stm32cubeg0/Drivers

HOST_CC     ?= gcc
ARM_CC      ?= arm-none-eabi-gcc
ARM_OBJCOPY ?= arm-none-eabi-objcopy
ARM_SIZE    ?= arm-none-eabi-size

APP_SRCS = \
	App/app_material.c \
	App/app_learn.c \
	App/app_ctrl.c \
	App/app_gfx.c \
	App/app_ui.c \
	Assets/font_data.c

BSP_SRCS = \
	App/main.c \
	Drivers/bsp_mcu.c \
	Drivers/bsp_heater_io.c \
	Drivers/bsp_encoder_key.c \
	Drivers/bsp_thermocouple.c \
	Drivers/bsp_lcd.c \
	Drivers/bsp_flash.c

HAL_SRCS = \
	$(CUBE_G0_DIR)/CMSIS/Device/ST/STM32G0xx/Source/Templates/system_stm32g0xx.c \
	$(CUBE_G0_DIR)/STM32G0xx_HAL_Driver/Src/stm32g0xx_hal.c \
	$(CUBE_G0_DIR)/STM32G0xx_HAL_Driver/Src/stm32g0xx_hal_cortex.c \
	$(CUBE_G0_DIR)/STM32G0xx_HAL_Driver/Src/stm32g0xx_hal_flash.c \
	$(CUBE_G0_DIR)/STM32G0xx_HAL_Driver/Src/stm32g0xx_hal_flash_ex.c \
	$(CUBE_G0_DIR)/STM32G0xx_HAL_Driver/Src/stm32g0xx_hal_gpio.c \
	$(CUBE_G0_DIR)/STM32G0xx_HAL_Driver/Src/stm32g0xx_hal_iwdg.c \
	$(CUBE_G0_DIR)/STM32G0xx_HAL_Driver/Src/stm32g0xx_hal_pwr.c \
	$(CUBE_G0_DIR)/STM32G0xx_HAL_Driver/Src/stm32g0xx_hal_pwr_ex.c \
	$(CUBE_G0_DIR)/STM32G0xx_HAL_Driver/Src/stm32g0xx_hal_rcc.c \
	$(CUBE_G0_DIR)/STM32G0xx_HAL_Driver/Src/stm32g0xx_hal_rcc_ex.c \
	$(CUBE_G0_DIR)/STM32G0xx_HAL_Driver/Src/stm32g0xx_hal_spi.c \
	$(CUBE_G0_DIR)/STM32G0xx_HAL_Driver/Src/stm32g0xx_hal_spi_ex.c \
	$(CUBE_G0_DIR)/STM32G0xx_HAL_Driver/Src/stm32g0xx_hal_tim.c \
	$(CUBE_G0_DIR)/STM32G0xx_HAL_Driver/Src/stm32g0xx_hal_tim_ex.c

STARTUP_ASM ?= $(CUBE_G0_DIR)/CMSIS/Device/ST/STM32G0xx/Source/Templates/gcc/startup_stm32g070xx.s

HOST_CFLAGS = -std=c99 -Wall -Wextra -Werror -O2 -IApp -IDrivers -IAssets -Isim -finput-charset=UTF-8 -fexec-charset=UTF-8

ARM_CFLAGS = \
	-mcpu=cortex-m0plus -mthumb -std=c99 -Os -ffunction-sections -fdata-sections \
	-Wall -Wextra $(MCU_DEF) -DUSE_HAL_DRIVER \
	-IApp -IDrivers -IAssets \
	-I$(CUBE_G0_DIR)/CMSIS/Include \
	-I$(CUBE_G0_DIR)/CMSIS/Device/ST/STM32G0xx/Include \
	-I$(CUBE_G0_DIR)/STM32G0xx_HAL_Driver/Inc \
	-I$(CUBE_G0_DIR)/STM32G0xx_HAL_Driver/Inc/Legacy

ARM_LDFLAGS = \
	-mcpu=cortex-m0plus -mthumb -specs=nano.specs -specs=nosys.specs \
	-TSTM32G070CBTX_FLASH.ld -Wl,--gc-sections -Wl,-Map=build_stm32/$(TARGET).map

.PHONY: all sim firmware clean

all: firmware

sim:
	@mkdir -p build sim/screenshots
	$(HOST_CC) $(HOST_CFLAGS) sim/test_all.c App/app_material.c App/app_learn.c App/app_ctrl.c -o build/test_all
	$(HOST_CC) $(HOST_CFLAGS) sim/sim_main.c sim/bsp_sim.c $(APP_SRCS) -o build/sim_main
	./build/test_all
	./build/sim_main

firmware:
	@mkdir -p build_stm32
	$(ARM_CC) $(ARM_CFLAGS) $(APP_SRCS) $(BSP_SRCS) $(HAL_SRCS) $(STARTUP_ASM) $(ARM_LDFLAGS) -o build_stm32/$(TARGET).elf
	$(ARM_OBJCOPY) -O ihex build_stm32/$(TARGET).elf build_stm32/$(TARGET).hex
	$(ARM_OBJCOPY) -O binary build_stm32/$(TARGET).elf build_stm32/$(TARGET).bin
	$(ARM_SIZE) build_stm32/$(TARGET).elf

clean:
	rm -rf build build_stm32

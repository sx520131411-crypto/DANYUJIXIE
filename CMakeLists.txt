cmake_minimum_required(VERSION 3.16)
project(danyu_furnace C ASM)

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)

option(BUILD_SIM "Build host PC simulator and unit tests" OFF)

set(APP_SOURCES
    App/app_material.c
    App/app_learn.c
    App/app_ctrl.c
    App/app_gfx.c
    App/app_ui.c
    Assets/font_data.c
)

if(BUILD_SIM)
    add_executable(test_all
        sim/test_all.c
        App/app_material.c
        App/app_learn.c
        App/app_ctrl.c
    )
    target_include_directories(test_all PRIVATE App Drivers Assets)
    target_compile_options(test_all PRIVATE -Wall -Wextra -Werror -O2)

    add_executable(sim_main
        sim/sim_main.c
        sim/bsp_sim.c
        ${APP_SOURCES}
    )
    target_include_directories(sim_main PRIVATE App Drivers Assets sim)
    target_compile_options(sim_main PRIVATE -Wall -Wextra -Werror -O2)
else()
    set(CUBE_G0_DIR "C:/Users/m1753/.platformio/packages/framework-stm32cubeg0/Drivers" CACHE PATH "Path to STM32CubeG0 Drivers")
    add_executable(danyu_furnace.elf
        ${APP_SOURCES}
        App/main.c
        Drivers/bsp_mcu.c
        Drivers/bsp_heater_io.c
        Drivers/bsp_encoder_key.c
        Drivers/bsp_thermocouple.c
        Drivers/bsp_lcd.c
        Drivers/bsp_flash.c
        ${CUBE_G0_DIR}/CMSIS/Device/ST/STM32G0xx/Source/Templates/gcc/startup_stm32g070xx.s
        ${CUBE_G0_DIR}/CMSIS/Device/ST/STM32G0xx/Source/Templates/system_stm32g0xx.c
        ${CUBE_G0_DIR}/STM32G0xx_HAL_Driver/Src/stm32g0xx_hal.c
        ${CUBE_G0_DIR}/STM32G0xx_HAL_Driver/Src/stm32g0xx_hal_cortex.c
        ${CUBE_G0_DIR}/STM32G0xx_HAL_Driver/Src/stm32g0xx_hal_flash.c
        ${CUBE_G0_DIR}/STM32G0xx_HAL_Driver/Src/stm32g0xx_hal_flash_ex.c
        ${CUBE_G0_DIR}/STM32G0xx_HAL_Driver/Src/stm32g0xx_hal_gpio.c
        ${CUBE_G0_DIR}/STM32G0xx_HAL_Driver/Src/stm32g0xx_hal_iwdg.c
        ${CUBE_G0_DIR}/STM32G0xx_HAL_Driver/Src/stm32g0xx_hal_pwr.c
        ${CUBE_G0_DIR}/STM32G0xx_HAL_Driver/Src/stm32g0xx_hal_pwr_ex.c
        ${CUBE_G0_DIR}/STM32G0xx_HAL_Driver/Src/stm32g0xx_hal_rcc.c
        ${CUBE_G0_DIR}/STM32G0xx_HAL_Driver/Src/stm32g0xx_hal_rcc_ex.c
        ${CUBE_G0_DIR}/STM32G0xx_HAL_Driver/Src/stm32g0xx_hal_spi.c
        ${CUBE_G0_DIR}/STM32G0xx_HAL_Driver/Src/stm32g0xx_hal_spi_ex.c
        ${CUBE_G0_DIR}/STM32G0xx_HAL_Driver/Src/stm32g0xx_hal_tim.c
        ${CUBE_G0_DIR}/STM32G0xx_HAL_Driver/Src/stm32g0xx_hal_tim_ex.c
    )
    target_compile_definitions(danyu_furnace.elf PRIVATE STM32G070xx DY_MCU_STM32G070CB=1 USE_HAL_DRIVER)
    target_include_directories(danyu_furnace.elf PRIVATE
        App Drivers Assets
        ${CUBE_G0_DIR}/CMSIS/Include
        ${CUBE_G0_DIR}/CMSIS/Device/ST/STM32G0xx/Include
        ${CUBE_G0_DIR}/STM32G0xx_HAL_Driver/Inc
        ${CUBE_G0_DIR}/STM32G0xx_HAL_Driver/Inc/Legacy
    )
    target_link_options(danyu_furnace.elf PRIVATE
        -T${CMAKE_SOURCE_DIR}/STM32G070CBTX_FLASH.ld
        -specs=nano.specs
        -specs=nosys.specs
        -Wl,--gc-sections
    )
endif()

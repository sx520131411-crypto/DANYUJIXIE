param(
    [switch]$Compact,
    [switch]$Clean
)

$ErrorActionPreference = 'Stop'
$Root = Split-Path -Parent $PSScriptRoot
Set-Location $Root

$ArmBin = 'C:\Users\m1753\.platformio\packages\toolchain-gccarmnoneeabi\bin'
if (-not (Test-Path "$ArmBin\arm-none-eabi-gcc.exe")) {
    $cmd = Get-Command arm-none-eabi-gcc -ErrorAction SilentlyContinue
    if (-not $cmd) { throw "找不到 arm-none-eabi-gcc.exe，请检查工具链路径。" }
    $ArmBin = Split-Path -Parent $cmd.Source
}
$ArmGcc     = "$ArmBin\arm-none-eabi-gcc.exe"
$ArmObjcopy = "$ArmBin\arm-none-eabi-objcopy.exe"
$ArmSize    = "$ArmBin\arm-none-eabi-size.exe"

$CubeG0 = 'C:\Users\m1753\.platformio\packages\framework-stm32cubeg0\Drivers'
if (-not (Test-Path $CubeG0)) {
    throw "找不到 STM32CubeG0 Drivers 目录: $CubeG0"
}

$OutDir = 'build_stm32'
$ObjDir = 'build_stm32\obj'
if ($Clean -and (Test-Path $OutDir)) {
    Remove-Item -Recurse -Force $OutDir
}
New-Item -ItemType Directory -Force -Path $OutDir, $ObjDir | Out-Null

$McuDefs = @('-DUSE_HAL_DRIVER')
if ($Compact) {
    throw "当前完整固件（160 材料 + 退火 + 硬度学习，静态 RAM > 13 KB / Flash > 116 KB）超出 STM32G030C8T6（64 KB Flash / 8 KB RAM）硬件上限，且工程未提供 G030 启动文件与链接脚本，请选用 STM32G070CBT6 编译。"
} else {
    $McuDefs += @('-DSTM32G070xx', '-DDY_MCU_STM32G070CB=1')
    $FlashLimit = 122 * 1024
    $RamLimit   = 36 * 1024
    $TargetDesc = 'STM32G070CBT6 (标准完整模式)'
}

$IncDirs = @(
    '-IApp',
    '-IDrivers',
    '-IAssets',
    "-I$CubeG0\CMSIS\Include",
    "-I$CubeG0\CMSIS\Device\ST\STM32G0xx\Include",
    "-I$CubeG0\STM32G0xx_HAL_Driver\Inc",
    "-I$CubeG0\STM32G0xx_HAL_Driver\Inc\Legacy"
)

$CommonFlags = @(
    '-mcpu=cortex-m0plus', '-mthumb', '-std=c99', '-Os',
    '-ffunction-sections', '-fdata-sections',
    '-finput-charset=UTF-8', '-fexec-charset=UTF-8'
) + $McuDefs + $IncDirs

$AppFiles = @(
    'App\main.c',
    'App\app_material.c',
    'App\app_learn.c',
    'App\app_ctrl.c',
    'App\app_gfx.c',
    'App\app_ui.c',
    'Drivers\bsp_mcu.c',
    'Drivers\bsp_heater_io.c',
    'Drivers\bsp_encoder_key.c',
    'Drivers\bsp_thermocouple.c',
    'Drivers\bsp_lcd.c',
    'Drivers\bsp_flash.c',
    'Assets\font_data.c'
)

$HalFiles = @(
    "$CubeG0\CMSIS\Device\ST\STM32G0xx\Source\Templates\system_stm32g0xx.c",
    "$CubeG0\STM32G0xx_HAL_Driver\Src\stm32g0xx_hal.c",
    "$CubeG0\STM32G0xx_HAL_Driver\Src\stm32g0xx_hal_cortex.c",
    "$CubeG0\STM32G0xx_HAL_Driver\Src\stm32g0xx_hal_flash.c",
    "$CubeG0\STM32G0xx_HAL_Driver\Src\stm32g0xx_hal_flash_ex.c",
    "$CubeG0\STM32G0xx_HAL_Driver\Src\stm32g0xx_hal_gpio.c",
    "$CubeG0\STM32G0xx_HAL_Driver\Src\stm32g0xx_hal_iwdg.c",
    "$CubeG0\STM32G0xx_HAL_Driver\Src\stm32g0xx_hal_pwr.c",
    "$CubeG0\STM32G0xx_HAL_Driver\Src\stm32g0xx_hal_pwr_ex.c",
    "$CubeG0\STM32G0xx_HAL_Driver\Src\stm32g0xx_hal_rcc.c",
    "$CubeG0\STM32G0xx_HAL_Driver\Src\stm32g0xx_hal_rcc_ex.c",
    "$CubeG0\STM32G0xx_HAL_Driver\Src\stm32g0xx_hal_spi.c",
    "$CubeG0\STM32G0xx_HAL_Driver\Src\stm32g0xx_hal_spi_ex.c",
    "$CubeG0\STM32G0xx_HAL_Driver\Src\stm32g0xx_hal_tim.c",
    "$CubeG0\STM32G0xx_HAL_Driver\Src\stm32g0xx_hal_tim_ex.c"
)

$StartupAsm = "$CubeG0\CMSIS\Device\ST\STM32G0xx\Source\Templates\gcc\startup_stm32g070xx.s"
$Objs = @()

Write-Host "=== 开始编译 $TargetDesc ===" -ForegroundColor Cyan

foreach ($src in $AppFiles) {
    $name = [IO.Path]::GetFileNameWithoutExtension($src)
    $obj  = Join-Path $ObjDir "$name.o"
    $Objs += $obj
    & $ArmGcc @CommonFlags -Wall -Wextra -Werror -c $src -o $obj
    if ($LASTEXITCODE -ne 0) { throw "编译失败: $src" }
}

$HalConfTime = (Get-Item 'Drivers\stm32g0xx_hal_conf.h').LastWriteTime
foreach ($src in $HalFiles) {
    $name = [IO.Path]::GetFileNameWithoutExtension($src)
    $obj  = Join-Path $ObjDir "$name.o"
    $Objs += $obj
    if (-not (Test-Path $obj) -or
        ((Get-Item $src).LastWriteTime -gt (Get-Item $obj).LastWriteTime) -or
        ($HalConfTime -gt (Get-Item $obj).LastWriteTime)) {
        & $ArmGcc @CommonFlags -Wall -Wno-unused-parameter -c $src -o $obj
        if ($LASTEXITCODE -ne 0) { throw "编译 HAL 失败: $src" }
    }
}

$StartupObj = Join-Path $ObjDir 'startup_stm32g070xx.o'
$Objs += $StartupObj
& $ArmGcc -mcpu=cortex-m0plus -mthumb -x assembler-with-cpp -c $StartupAsm -o $StartupObj
if ($LASTEXITCODE -ne 0) { throw "汇编启动文件失败" }

$Elf = 'build_stm32\danyu_furnace.elf'
$Hex = 'build_stm32\danyu_furnace.hex'
$Bin = 'build_stm32\danyu_furnace.bin'
$Map = 'build_stm32\danyu_furnace.map'

& $ArmGcc -mcpu=cortex-m0plus -mthumb '-specs=nano.specs' '-specs=nosys.specs' `
    '-T' 'STM32G070CBTX_FLASH.ld' '-Wl,--gc-sections' "-Wl,-Map=$Map" @Objs -o $Elf
if ($LASTEXITCODE -ne 0) { throw "链接失败" }

& $ArmObjcopy -O ihex $Elf $Hex
if ($LASTEXITCODE -ne 0) { throw "生成 HEX 失败" }

& $ArmObjcopy -O binary $Elf $Bin
if ($LASTEXITCODE -ne 0) { throw "生成 BIN 失败" }

$SizeOut = & $ArmSize $Elf
$SizeOut | Write-Host

$LastLine = ($SizeOut | Select-Object -Last 1).Trim() -split '\s+'
$TextB = [int]$LastLine[0]
$DataB = [int]$LastLine[1]
$BssB  = [int]$LastLine[2]
$FlashUsed = $TextB + $DataB
$RamUsed   = $DataB + $BssB
$FlashPct  = [Math]::Round($FlashUsed * 100.0 / $FlashLimit, 1)
$RamPct    = [Math]::Round($RamUsed * 100.0 / $RamLimit, 1)

Write-Host ""
Write-Host "编译成功！输出烧录文件：" -ForegroundColor Green
Write-Host "  HEX : $(Join-Path $Root $Hex)"
Write-Host "  BIN : $(Join-Path $Root $Bin)"
Write-Host "  ELF : $(Join-Path $Root $Elf)"
Write-Host ("  Flash 占用: {0} / {1} 字节 ({2}%) [已预留顶部 6 KB 存参数/快照/硬度学习]" -f $FlashUsed, $FlashLimit, $FlashPct)
Write-Host ("  RAM   占用: {0} / {1} 字节 ({2}%)" -f $RamUsed, $RamLimit, $RamPct)

if ($FlashUsed -gt $FlashLimit) {
    throw "错误：Flash 超出上限 ($FlashUsed > $FlashLimit)！"
}
if ($RamUsed -gt ($RamLimit - 1024)) {
    throw "错误：RAM 剩余不足 1 KB 栈空间！"
}

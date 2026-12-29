param(
    [switch]$EnableBOR,
    [switch]$SkipBuildCheck
)

$ErrorActionPreference = 'Stop'
$Root = Split-Path -Parent $PSScriptRoot
Set-Location $Root
$Hex  = 'build_stm32\danyu_furnace.hex'

$Cli = 'C:\Users\m1753\AppData\Local\stm32cube\bundles\programmer\2.23.0\bin\STM32_Programmer_CLI.exe'
if (-not (Test-Path $Cli)) {
    $cmd = Get-Command STM32_Programmer_CLI -ErrorAction SilentlyContinue
    if (-not $cmd) { throw "找不到 STM32_Programmer_CLI.exe" }
    $Cli = $cmd.Source
}

$NeedBuild = -not (Test-Path $Hex)
if (-not $NeedBuild -and -not $SkipBuildCheck) {
    $HexTime = (Get-Item $Hex).LastWriteTime
    $SrcFiles = Get-ChildItem -Path 'App','Drivers','Assets' -File -Include '*.c','*.h' -Recurse
    $SrcFiles += Get-Item 'STM32G070CBTX_FLASH.ld'
    foreach ($f in $SrcFiles) {
        if ($f.LastWriteTime -gt $HexTime) {
            Write-Host "检测到源码 $($f.Name) 比现有 HEX 更新，先自动重新编译..." -ForegroundColor Yellow
            $NeedBuild = $true
            break
        }
    }
}

if ($NeedBuild) {
    & "$PSScriptRoot\build_stm32.ps1"
}

Write-Host "=== 通过 ST-Link (SWD) 烧录 $Hex ===" -ForegroundColor Cyan
& $Cli -c port=SWD freq=4000 -w $Hex -v -rst
if ($LASTEXITCODE -ne 0) {
    throw "烧录失败，请检查 ST-Link 连接（PA13/PA14/GND/3.3V）及芯片供电。"
}

if ($EnableBOR) {
    Write-Host "=== 配置 STM32G0 掉电复位 (BOR_EN=1, 约 2.5V/2.4V) ===" -ForegroundColor Cyan
    & $Cli -c port=SWD freq=4000 -ob BOR_EN=1 BORR_LEV=2 BORF_LEV=2
    if ($LASTEXITCODE -ne 0) {
        throw "配置 BOR 选项字节失败，请检查芯片保护状态。"
    }
}
Write-Host "烧录并校验成功！单片机已自动复位运行。" -ForegroundColor Green

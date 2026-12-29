$ErrorActionPreference = 'Stop'
$Root = Split-Path -Parent $PSScriptRoot
Set-Location $Root

$Gcc = 'B:\访问：httpsjmeubank.github.iotdm-gcc\bin\gcc.exe'
if (-not (Test-Path $Gcc)) {
    $cmd = Get-Command gcc -ErrorAction SilentlyContinue
    if (-not $cmd) { throw "找不到电脑端 gcc.exe" }
    $Gcc = $cmd.Source
}
$Py = 'B:\hermes\hermes-agent\.venv\Scripts\python.exe'
if (-not (Test-Path $Py)) {
    $Py = (Get-Command python -ErrorAction Stop).Source
}

New-Item -ItemType Directory -Force -Path 'build', 'sim\screenshots' | Out-Null

$HostFlags = @(
    '-std=c99', '-Wall', '-Wextra', '-Werror', '-O2',
    '-IApp', '-IDrivers', '-IAssets', '-Isim',
    '-finput-charset=UTF-8', '-fexec-charset=UTF-8'
)

Write-Host '=== 1. 编译并运行单元测试 (test_all.exe) ===' -ForegroundColor Cyan
& $Gcc @HostFlags sim/test_all.c App/app_material.c App/app_learn.c App/app_ctrl.c -o build/test_all.exe
if ($LASTEXITCODE -ne 0) { throw "test_all 编译失败" }
& '.\build\test_all.exe'
if ($LASTEXITCODE -ne 0) { throw "test_all 运行失败" }

Write-Host '=== 2. 核对 98 种材料 x 3 组工件 (294 组与 HTML 一致性) ===' -ForegroundColor Cyan
& $Py tools/verify_parity.py 'build\test_all.exe'
if ($LASTEXITCODE -ne 0) { throw "294 组一致性核对失败" }

Write-Host '=== 3. 编译并运行 PC 全界面仿真 (标准 + 精简模式) ===' -ForegroundColor Cyan
& $Gcc @HostFlags sim/sim_main.c sim/bsp_sim.c App/app_material.c App/app_learn.c App/app_ctrl.c App/app_gfx.c App/app_ui.c Assets/font_data.c -o build/sim_main.exe
if ($LASTEXITCODE -ne 0) { throw "sim_main 编译失败" }

& $Gcc @HostFlags -DDY_MCU_STM32G030C8=1 sim/sim_main.c sim/bsp_sim.c App/app_material.c App/app_learn.c App/app_ctrl.c App/app_gfx.c App/app_ui.c Assets/font_data.c -o build/sim_main_compact.exe
if ($LASTEXITCODE -ne 0) { throw "sim_main_compact 编译失败" }

& '.\build\sim_main.exe'
if ($LASTEXITCODE -ne 0) { throw "sim_main 运行失败" }
& '.\build\sim_main_compact.exe'
if ($LASTEXITCODE -ne 0) { throw "sim_main_compact 运行失败" }

Write-Host '=== 4. 导出 13 张 480x320 PNG 截图 ===' -ForegroundColor Cyan
& $Py tools/ppm_to_png.py
if ($LASTEXITCODE -ne 0) { throw "PNG 转换失败" }

Write-Host "PC 端全套测试与 13 页界面仿真全部通过！" -ForegroundColor Green

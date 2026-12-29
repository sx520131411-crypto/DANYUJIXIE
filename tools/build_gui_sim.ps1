param(
    [switch]$Launch
)

$ErrorActionPreference = 'Stop'
$Root = Split-Path -Parent $PSScriptRoot
Set-Location $Root

$Gcc = 'B:\访问：httpsjmeubank.github.iotdm-gcc\bin\gcc.exe'
if (-not (Test-Path $Gcc)) {
    $cmd = Get-Command gcc -ErrorAction SilentlyContinue
    if (-not $cmd) { throw "找不到电脑端 gcc.exe" }
    $Gcc = $cmd.Source
}

New-Item -ItemType Directory -Force -Path 'build' | Out-Null

$Flags = @(
    '-std=c99', '-Wall', '-Wextra', '-Werror', '-O2',
    '-DUNICODE', '-D_UNICODE',
    '-IApp', '-IDrivers', '-IAssets',
    '-finput-charset=UTF-8', '-fexec-charset=UTF-8'
)

Write-Host '=== 正在编译 PC 实操交互模拟器 (danyu_sim_gui.exe) ===' -ForegroundColor Cyan
& $Gcc @Flags sim/sim_gui.c App/app_material.c App/app_learn.c App/app_ctrl.c App/app_gfx.c App/app_ui.c Assets/font_data.c -mwindows -lgdi32 -luser32 -o build/danyu_sim_gui.exe
if ($LASTEXITCODE -ne 0) { throw "编译 danyu_sim_gui.exe 失败" }

Write-Host "编译成功: $(Join-Path $Root 'build\danyu_sim_gui.exe')" -ForegroundColor Green

if ($Launch) {
    Start-Process -FilePath (Join-Path $Root 'build\danyu_sim_gui.exe')
}

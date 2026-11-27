param(
    [string]$Port = "",
    [string]$Fqbn = "esp32:esp32:esp32c6"
)

$ErrorActionPreference = "Stop"

# Чтобы кириллица в консоли не превращалась в кракозябры
try { [Console]::OutputEncoding = [System.Text.Encoding]::UTF8 } catch { }

$sketch = Join-Path $PSScriptRoot "firmware\ServoTester-URAL"

if (-not (Get-Command arduino-cli -ErrorAction SilentlyContinue)) {
    Write-Host "arduino-cli не найден. Установите:" -ForegroundColor Red
    Write-Host "  winget install ArduinoSA.CLI"
    exit 1
}

Write-Host "Проверяю ядро esp32..." -ForegroundColor Cyan
$cores = arduino-cli core list 2>&1 | Out-String
if ($cores -notmatch "esp32:esp32") {
    Write-Host "Ставлю ядро esp32 (это долго, один раз)..." -ForegroundColor Yellow
    arduino-cli core update-index
    arduino-cli core install esp32:esp32
}

Write-Host "Проверяю библиотеки..." -ForegroundColor Cyan
$libs = arduino-cli lib list 2>&1 | Out-String
$need = @(
    @{ Check = "GFX Library for Arduino"; Install = "GFX Library for Arduino" },
    @{ Check = "ESP32Servo";             Install = "ESP32Servo" },
    @{ Check = "INA219_WE";              Install = "INA219_WE" }
)
foreach ($l in $need) {
    if ($libs -notmatch [regex]::Escape($l.Check)) {
        Write-Host "  ставлю $($l.Install)" -ForegroundColor Yellow
        arduino-cli lib install $l.Install
        if ($LASTEXITCODE -ne 0) {
            Write-Host "  не удалось поставить $($l.Install) — установите вручную через Менеджер библиотек" -ForegroundColor Red
            exit 1
        }
    }
}

if ($Port -eq "") {
    Write-Host "Ищу плату..." -ForegroundColor Cyan
    $json = arduino-cli board list --format json | ConvertFrom-Json
    $ports = @($json.detected_ports | Where-Object { $_.port.protocol -eq "serial" })
    $found = @($ports | Where-Object { $_.matching_boards -and $_.matching_boards.Count -gt 0 })

    if ($found.Count -gt 0) {
        $Port = $found[0].port.address
        Write-Host "  найдена плата на $Port" -ForegroundColor Green
    } else {
        $real = @($ports | Where-Object { $_.port.address -ne "COM1" })
        if ($real.Count -eq 1) {
            $Port = $real[0].port.address
            Write-Host "  плата не опознана, но порт один: $Port" -ForegroundColor Yellow
        }
    }

    if ($Port -eq "") {
        Write-Host "Плата не найдена. Подключите её по USB или укажите порт вручную:" -ForegroundColor Red
        Write-Host "  .\flash.ps1 COM5"
        Write-Host ""
        Write-Host "Все последовательные порты:"
        arduino-cli board list
        exit 1
    }
}

Write-Host "Собираю..." -ForegroundColor Cyan
arduino-cli compile --fqbn $Fqbn $sketch
if ($LASTEXITCODE -ne 0) { Write-Host "Сборка не удалась." -ForegroundColor Red; exit 1 }

Write-Host "Заливаю в $Port..." -ForegroundColor Cyan
arduino-cli upload --fqbn $Fqbn -p $Port $sketch
if ($LASTEXITCODE -ne 0) { Write-Host "Загрузка не удалась." -ForegroundColor Red; exit 1 }

Write-Host "Готово. Прошивка залита в $Port" -ForegroundColor Green

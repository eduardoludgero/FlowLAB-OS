<#
.SYNOPSIS
    Compila um app do FlowAPP Hub com o ESP-IDF 6.1.1 e o Tactility SDK.

.DESCRIPTION
    Ativa o ESP-IDF 6.1.1 na sessao atual (a mesma que roda o build) e chama o tt.py.
    Assim o idf.py fica no PATH e o IDF_PATH definido, que e o que o build do Tactility exige.

.EXAMPLE
    .\build.ps1 -App HelloWorld -Arch esp32s3

.EXAMPLE
    .\build.ps1 -App AirMouse -Arch esp32s3
#>
param(
    [Parameter(Mandatory = $true)]
    [string]$App,

    [string]$Arch = 'esp32s3'
)

$ErrorActionPreference = 'Stop'

$idfActivation = 'C:\Espressif\tools\Microsoft.v6.1.1.PowerShell_profile.ps1'
if (-not (Test-Path -LiteralPath $idfActivation)) {
    throw "Script de ativacao do ESP-IDF nao encontrado: $idfActivation"
}

# Ativa o ESP-IDF 6.1.1 nesta sessao: IDF_PATH, PATH, toolchain e venv Python.
# O $PROFILE ja ativa por padrao; reativar aqui duplicaria o PATH a cada build.
if ($env:IDF_PATH -ne 'C:\esp\v6.1.1\esp-idf') {
    . $idfActivation
}

if (-not $env:IDF_PATH -or -not (Test-Path -LiteralPath (Join-Path $env:IDF_PATH 'export.ps1'))) {
    throw "IDF_PATH nao foi definido corretamente (valor atual: '$env:IDF_PATH')"
}

$appPath = Join-Path $PSScriptRoot "Apps\$App"
if (-not (Test-Path -LiteralPath $appPath)) {
    throw "App nao encontrado: $appPath"
}

$tt = Join-Path $PSScriptRoot 'tt.py'

Push-Location -LiteralPath $appPath
try {
    Write-Host "Compilando $App para $Arch..." -ForegroundColor Cyan
    python $tt app build -a $Arch
    if ($LASTEXITCODE -ne 0) {
        throw "O build falhou (codigo $LASTEXITCODE)."
    }
    Write-Host "OK: pacote em $appPath\build" -ForegroundColor Green
}
finally {
    Pop-Location
}

<#
.SYNOPSIS
    Compila um app do FlowAPP Hub com o ESP-IDF 6.1.x e o FlowLAB SDK.

.DESCRIPTION
    Ativa o ESP-IDF na sessão atual (a mesma que roda o build) e chama o tt.py.
    Assim o idf.py fica no PATH e o IDF_PATH definido, que é o que o build do FlowLAB exige.

    Os caminhos desta máquina ficam em env.local.cmd (não versionado) — o mesmo arquivo
    lido pelo build.cmd e pelo build_and_publish.py. Copie env.local.example.cmd para
    env.local.cmd e ajuste. Sem o arquivo, o script usa os padrões da máquina original.

.EXAMPLE
    .\build.ps1 -App Calculator -Arch esp32p4

.EXAMPLE
    .\build.ps1 -App AirMouse
#>
param(
    [Parameter(Mandatory = $true)]
    [string]$App,

    [string]$Arch = 'esp32p4'
)

$ErrorActionPreference = 'Stop'

# ── Configuracao da maquina ──────────────────────────────────────────────────
# Mesmo arquivo do build.cmd: linhas `set "NOME=VALOR"`.
$localEnv = Join-Path $PSScriptRoot 'env.local.cmd'
if (Test-Path -LiteralPath $localEnv) {
    foreach ($line in Get-Content -LiteralPath $localEnv) {
        if ($line -match '^\s*set\s+"([^=]+)=(.*)"\s*$') {
            Set-Item -Path "Env:$($matches[1])" -Value $matches[2]
        }
    }
} else {
    Write-Warning "env.local.cmd não encontrado em $PSScriptRoot; usando os padrões desta máquina."
    Write-Warning "Copie env.local.example.cmd para env.local.cmd e ajuste os caminhos."
    if (-not $env:IDF_PATH)     { $env:IDF_PATH = 'C:\esp\v6.1.1\esp-idf' }
    if (-not $env:IDF_PROFILE)  { $env:IDF_PROFILE = 'C:\Espressif\tools\Microsoft.v6.1.1.PowerShell_profile.ps1' }
    if (-not $env:HOST_GCC_BIN) { $env:HOST_GCC_BIN = 'C:\Users\Public\mingw64\bin' }
}

# g++ do host (ferramenta de fontes do SDK), em caminho sem espaços.
if ($env:HOST_GCC_BIN) {
    $gxx = Join-Path $env:HOST_GCC_BIN 'g++.exe'
    if (Test-Path -LiteralPath $gxx) { $env:Path = "$($env:HOST_GCC_BIN);$($env:Path)" }
}

$idfActivation = $env:IDF_PROFILE
if (-not $idfActivation -or -not (Test-Path -LiteralPath $idfActivation)) {
    throw "Script de ativação do ESP-IDF não encontrado: $idfActivation (ajuste IDF_PROFILE no env.local.cmd)"
}

# Ativa o ESP-IDF nesta sessão: IDF_PATH, PATH, toolchain e venv Python.
# O critério é o idf.py responder, não o IDF_PATH existir: o env.local.cmd já define
# IDF_PATH, mas sem a ativação o PATH continua sem as ferramentas do IDF.
if (-not (Get-Command idf.py -ErrorAction SilentlyContinue)) {
    . $idfActivation
}

if (-not $env:IDF_PATH -or -not (Test-Path -LiteralPath (Join-Path $env:IDF_PATH 'export.ps1'))) {
    throw "IDF_PATH não foi definido corretamente (valor atual: '$env:IDF_PATH')"
}

$appPath = Join-Path $PSScriptRoot "Apps\$App"
if (-not (Test-Path -LiteralPath $appPath)) {
    throw "App não encontrado: $appPath"
}

$tt = Join-Path $PSScriptRoot 'tt.py'

Push-Location -LiteralPath $appPath
try {
    Write-Host "Compilando $App para $Arch..." -ForegroundColor Cyan
    python $tt app build -a $Arch
    if ($LASTEXITCODE -ne 0) {
        throw "O build falhou (código $LASTEXITCODE)."
    }
    Write-Host "OK: pacote em $appPath\build" -ForegroundColor Green
}
finally {
    Pop-Location
}

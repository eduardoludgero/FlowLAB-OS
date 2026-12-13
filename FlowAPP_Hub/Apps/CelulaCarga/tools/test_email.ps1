[CmdletBinding()]
param(
    [string]$Url,
    [string]$To,
    [string]$CsvPath,
    [string]$Secret,
    [switch]$DryRun
)

$ErrorActionPreference = 'Stop'

if (-not $Url) {
    $Url = Read-Host 'Cole a URL do Web App (termina em /exec)'
}
if (-not $To) {
    $To = Read-Host 'E-mail de destino'
}
if (-not $Secret) {
    $secure = Read-Host 'Cole o SHARED_SECRET' -AsSecureString
    $ptr = [Runtime.InteropServices.Marshal]::SecureStringToBSTR($secure)
    try {
        $Secret = [Runtime.InteropServices.Marshal]::PtrToStringBSTR($ptr)
    } finally {
        [Runtime.InteropServices.Marshal]::ZeroFreeBSTR($ptr)
    }
}

if ($Url -notmatch '^https://script\.google\.com/macros/s/.+/exec') {
    Write-Warning 'A URL normalmente termina em /exec. Continuando mesmo assim.'
}
if ($To -notmatch '^[^@\s]+@[^@\s]+\.[^@\s]+$') {
    throw "E-mail de destino invalido: $To"
}
# Evita espaço/quebra de linha invisível vindo do Read-Host/colagem.
$Secret = $Secret.Trim()
if ($Secret.Length -lt 16) {
    throw 'O SHARED_SECRET parece curto demais.'
}
Write-Host "SHARED_SECRET: $($Secret.Length) caracteres"

if (-not $CsvPath) {
    $CsvPath = Join-Path $env:TEMP 'flowlab_test.csv'
    $csv = "tempo [s];forca [N];deslocamento [mm]`r`n0.000;0.00;0.0000`r`n"
    [IO.File]::WriteAllText($CsvPath, $csv, [Text.UTF8Encoding]::new($false))
}
if (-not (Test-Path -LiteralPath $CsvPath)) {
    throw "CSV nao encontrado: $CsvPath"
}

$bytes = [IO.File]::ReadAllBytes((Resolve-Path -LiteralPath $CsvPath).Path)
$base64 = [Convert]::ToBase64String($bytes)
$payload = [ordered]@{
    secret    = $Secret
    to        = $To
    filename  = [IO.Path]::GetFileName($CsvPath)
    subject   = 'Teste FlowLAB'
    body      = 'CSV de teste em anexo.'
    csvBase64 = $base64
}
$json = $payload | ConvertTo-Json -Compress -Depth 5

if ($DryRun) {
    $payload.secret = '***'
    $payload.csvBase64 = "<$($base64.Length) caracteres base64>"
    Write-Host '--- DryRun: nada foi enviado ---'
    $payload | ConvertTo-Json -Depth 5
    return
}

$jsonPath = Join-Path $env:TEMP 'flowlab_email.json'
[IO.File]::WriteAllText($jsonPath, $json, [Text.UTF8Encoding]::new($false))

Write-Host "POST $Url"
if (Get-Command curl.exe -ErrorAction SilentlyContinue) {
    $response = & curl.exe -sS -L --max-time 60 -H 'Content-Type: application/json' --data-binary "@$jsonPath" $Url
} else {
    $response = Invoke-RestMethod -Uri $Url -Method Post -ContentType 'application/json' -Body $json -MaximumRedirection 5
}

$text = ($response | Out-String).Trim()
Write-Host $text

try {
    $obj = $text | ConvertFrom-Json
    if ($obj.ok -eq $true) {
        Write-Host 'OK: o Web App aceitou o POST. Confira a caixa de entrada/spam.' -ForegroundColor Green
    } else {
        Write-Warning "O Web App respondeu com erro: $text"
    }
} catch {
    Write-Warning 'Resposta nao parece JSON. Veja o texto acima.'
}

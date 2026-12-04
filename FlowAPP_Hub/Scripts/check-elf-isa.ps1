#requires -Version 7.0
<#
    Checa se um ELF de app usa instrucoes bitmanip (Zba: sh1add/sh2add/sh3add).

    A placa Guition JC8012P4A1C e "eco2" (rev < 3) e NAO decodifica bitmanip: uma unica
    instrucao dessas derruba o app com "Illegal instruction" ao executar aquele trecho.

    A versao anterior varria o arquivo inteiro, byte a byte, e por isso acusava falso positivo
    em apps com muitos dados (fontes, PNGs, tiles): qualquer sequencia de 4 bytes que casasse
    com o padrao contava. Agora o script le a tabela de secoes do ELF e examina apenas as
    secoes executaveis (SHF_EXECINSTR), em passos de 4 bytes (alinhamento de instrucao).

    Uso:
        pwsh Scripts\check-elf-isa.ps1 [-Elf <caminho>]

    Sem -Elf, usa o ELF do Calculator. Codigo de saida: 0 quando limpo, 1 quando acha bitmanip.
#>

param(
    [string]$Elf
)

$ErrorActionPreference = 'Stop'

# Defaults to the Calculator ELF, relative to the hub root (the parent of this Scripts folder),
# so the script works from any working directory.
if (-not $Elf) {
    $Elf = Join-Path (Split-Path $PSScriptRoot -Parent) "Apps\Calculator\build\cmake-build-esp32p4\calculator.app.elf"
}

$resolved = Resolve-Path $Elf -ErrorAction SilentlyContinue
if (-not $resolved) {
    Write-Error "ELF not found: $Elf (build the app first)"
    exit 1
}
$path = $resolved.Path
$bytes = [System.IO.File]::ReadAllBytes($path)

if ($bytes.Length -lt 52 -or $bytes[0] -ne 0x7F -or $bytes[1] -ne 0x45 -or $bytes[2] -ne 0x4C -or $bytes[3] -ne 0x46) {
    Write-Error "not an ELF file: $path"
    exit 1
}
if ($bytes[5] -ne 1) { Write-Error "only little-endian ELF is supported"; exit 1 }
$is64 = ($bytes[4] -eq 2)

function Read-U16([int]$o) { [System.BitConverter]::ToUInt16($bytes, $o) }
function Read-U32([int]$o) { [System.BitConverter]::ToUInt32($bytes, $o) }
function Read-U64([int]$o) { [System.BitConverter]::ToUInt64($bytes, $o) }

if ($is64) {
    $shoff = [int](Read-U64 0x28); $shentsize = [int](Read-U16 0x3A)
    $shnum = [int](Read-U16 0x3C); $shstrndx = [int](Read-U16 0x3E)
} else {
    $shoff = [int](Read-U32 0x20); $shentsize = [int](Read-U16 0x2E)
    $shnum = [int](Read-U16 0x30); $shstrndx = [int](Read-U16 0x32)
}
if ($shoff -le 0 -or $shnum -le 0) { Write-Error "ELF has no section table: $path"; exit 1 }

$sections = @()
for ($i = 0; $i -lt $shnum; $i++) {
    $b = $shoff + ($i * $shentsize)
    if ($is64) {
        $sections += [pscustomobject]@{
            NameOffset = [int](Read-U32 $b); Flags = [uint64](Read-U64 ($b + 8))
            Offset = [int](Read-U64 ($b + 0x18)); Size = [int](Read-U64 ($b + 0x20))
        }
    } else {
        $sections += [pscustomobject]@{
            NameOffset = [int](Read-U32 $b); Flags = [uint64](Read-U32 ($b + 8))
            Offset = [int](Read-U32 ($b + 0x10)); Size = [int](Read-U32 ($b + 0x14))
        }
    }
}

$strtabOffset = $sections[$shstrndx].Offset
function Get-SectionName([int]$off) {
    $p = $strtabOffset + $off
    $end = $p
    while ($end -lt $bytes.Length -and $bytes[$end] -ne 0) { $end++ }
    [System.Text.Encoding]::ASCII.GetString($bytes, $p, $end - $p)
}

$SHF_EXECINSTR = 0x4
$exec = @()
foreach ($s in $sections) {
    if (($s.Flags -band $SHF_EXECINSTR) -ne 0 -and $s.Size -gt 0) {
        $exec += [pscustomobject]@{ Name = (Get-SectionName $s.NameOffset); Offset = $s.Offset; Size = $s.Size }
    }
}
if ($exec.Count -eq 0) { Write-Error "no executable section found: $path"; exit 1 }

$zba = 0
$old = 0
foreach ($sec in $exec) {
    $last = [Math]::Min($sec.Offset + $sec.Size, $bytes.Length) - 4
    for ($i = $sec.Offset; $i -le $last; $i += 4) {
        $w = [uint32]$bytes[$i] -bor ([uint32]$bytes[$i + 1] -shl 8) -bor `
             ([uint32]$bytes[$i + 2] -shl 16) -bor ([uint32]$bytes[$i + 3] -shl 24)
        # opcode 0x33 (OP), funct7 0x10 e funct3 2/4/6 => sh1add/sh2add/sh3add (Zba)
        if (($w -band 0x7F) -eq 0x33 -and (($w -shr 25) -band 0x7F) -eq 0x10 -and
            ((($w -shr 12) -band 0x7) -in 2, 4, 6)) { $zba++ }
        if ($w -eq 0x20A9C9B3) { $old++ }
    }
}

"ELF                  : $path"
"secoes de codigo     : " + (($exec | ForEach-Object { "{0} ({1} B)" -f $_.Name, $_.Size }) -join ', ')
"bitmanip (Zba) words : $zba"
"palavra da falha antiga: $old"

if ($zba -gt 0 -or $old -gt 0) {
    Write-Host "REPROVADO: o app usa bitmanip e reinicia na placa (rev < 3)." -ForegroundColor Red
    exit 1
}
exit 0

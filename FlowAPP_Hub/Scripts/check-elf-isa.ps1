param(
    [string]$Elf
)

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

$bytes = [System.IO.File]::ReadAllBytes($resolved)
$zba = 0
$old = 0
for ($i = 0; $i -le $bytes.Length - 4; $i++) {
    $w = [uint32]$bytes[$i] -bor ([uint32]$bytes[$i + 1] -shl 8) -bor `
         ([uint32]$bytes[$i + 2] -shl 16) -bor ([uint32]$bytes[$i + 3] -shl 24)
    # opcode 0x33 (OP), funct7 0x10 e funct3 2/4/6 => sh1add/sh2add/sh3add (Zba)
    if (($w -band 0x7f) -eq 0x33 -and (($w -shr 25) -band 0x7f) -eq 0x10) { $zba++ }
    if ($w -eq 0x20a9c9b3) { $old++ }
}
"ELF                  : $resolved"
"bitmanip (Zba) words : $zba"
"palavra da falha antiga: $old"

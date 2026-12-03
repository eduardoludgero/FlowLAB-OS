# Build de apps Tactility no Windows — três falhas, três correções

Notas de campo de uma sessão de build/instalação do app **Calculator** no Windows, com o projeto e o SDK em
caminhos que contêm espaço (`C:\Users\Eduardo Ludgero\...`), ESP-IDF 6.1.1 e uma placa ESP32-P4 **eco2** (revisão < 3).

Três falhas apareceram em sequência. Nenhuma era bug do app: duas eram caminho de arquivo tratado como código CMake,
e uma era o app compilado para uma revisão de silício mais nova que a da placa.

## Ambiente

| Item | Valor |
|---|---|
| Projeto | `C:\Users\Eduardo Ludgero\FlowLAB OS Configs\FlowLAB-OS\FlowAPP_Hub` |
| SDK | Tactility `0.8.0-dev`, plataforma `esp32p4` (`~/.tactility/sdk/...`) |
| ESP-IDF | `v6.1.1` em `C:\esp\v6.1.1\esp-idf` |
| CMake | `3.30.2` (`C:\Espressif\tools\cmake\3.30.2`) |
| Toolchain | `riscv32-esp-elf esp-15.2.0_20251204` |
| Placa | ESP32-P4 **eco2**, `ESP-ROM:esp32p4-eco2-20240710` (revisão < 3) |
| Comando | `python tt.py app build --path Apps/Calculator --architecture esp32p4` |

## TL;DR

| # | Sintoma | Causa raiz | Correção | Onde |
|---|---|---|---|---|
| 1 | Configure: `Invalid character escape '\U'` em `TactilitySDK.cmake:147` | `$ENV{TACTILITY_SDK_PATH}` (com `\`) passado ao `cmake_parse_arguments`, que re-parseia os argumentos como código CMake | Não passar caminho absoluto do SDK no `INCLUDE_DIRS` (o `REQUIRES` do módulo já exporta) | **No repositório**: `Apps/Calculator/main/CMakeLists.txt` |
| 2 | Compile: `cannot specify '-o' with '-c', '-S' or '-E' with multiple files` | `SHELL:-include ${TACTILITY_SDK_PATH}/...` é dividido por `separate_arguments(UNIX_COMMAND)` e o espaço em "Eduardo Ludgero" quebra o argumento em três | Citar o caminho dentro da string `SHELL:` | **Na SDK**: `TactilitySDK.cmake:42-43` |
| 3 | Runtime: `Guru Meditation ... Illegal instruction` ao calcular | App compilado com `-march=rv32imafcb_...` (bitmanip) porque o `sdkconfig` de app não fixava a revisão do chip; a placa eco2 não decodifica `sh2add` | Fixar `CONFIG_ESP32P4_SELECTS_REV_LESS_V3=y` (rev < 3) no `sdkconfig` de app | **Na SDK**: `sdkconfig.app.esp32p4` |
| 4 | Ativação: `tool ... has no installed versions` e depois `'idf.py' não é reconhecido` | `IDF_TOOLS_PATH` em `C:\Espressif\tools` (o `idf_tools` anexa `tools\` de novo → `C:\Espressif\tools\tools\...`) e, com o caminho certo, falta `C:\Espressif\espidf.constraints.v6.1.txt` | `IDF_TOOLS_PATH=C:\Espressif` no `build.cmd` + copiar o `constraints` da versão para `C:\Espressif` | **Repo** (`build.cmd`) e **fora** (`C:\Espressif`) |

---

## 1. `Invalid character escape '\U'` no configure

### Sintoma

```
CMake Error at .../TactilitySDK/TactilitySDK.cmake:147 (cmake_parse_arguments):
  Syntax error in cmake code at .../TactilitySDK.cmake:147
  when parsing string
    SRCS;../../../Libraries/AppLocalisation/Source/AppLocalisation.c;INCLUDE_DIRS;...;C:\Users\Eduardo Ludgero\.tactility\...\localisation-module\include;REQUIRES;localisation-module
  Invalid character escape '\U'.
```

Junto vinha um `CMake Warning (dev)` sobre `build_properties.temp.cmake:8` (`IDF_VER="v6.1.1"`). **Esse warning é ruído**:
ele só aparece porque o IDF imprime o stderr inteiro do processo auxiliar quando ele falha. Não é a causa.

### Causa

`tactility_component_register()` é uma macro que repassa `${ARGN}` para `cmake_parse_arguments()`. O
`cmake_parse_arguments` **re-parseia** a lista de argumentos como se fosse código CMake — por isso a mensagem mostra
todos os argumentos unidos por `;`. Nesse reparse, `\U` de `C:\Users` é um escape inválido. Como o projeto define
`cmake_minimum_required(VERSION 3.20)`, a política CMP0010 fica em `NEW` e a mensagem vira erro fatal
(nos scripts internos do IDF, que rodam com políticas antigas, ela aparece só como warning).

O valor vinha de `$ENV{TACTILITY_SDK_PATH}`, exportado pelo `tt` como `C:\Users\...\platform-esp32p4\TactilitySDK`.

### Correção (no repositório)

`Apps/Calculator/main/CMakeLists.txt`: remover o include do SDK. Ele era redundante — `REQUIRES localisation-module`
já exporta o `include` público do módulo (`___idf_localisation-module INCLUDE_DIRS "include"`).

```cmake
include("$ENV{TACTILITY_SDK_PATH}/TactilitySDK.cmake")

file(GLOB_RECURSE SOURCE_FILES Source/*.c*)
set(L10N_DIR ../../../Libraries/AppLocalisation)

tactility_component_register(
    SRCS ${SOURCE_FILES} ${L10N_DIR}/Source/AppLocalisation.c
    INCLUDE_DIRS "${L10N_DIR}/Include"
    REQUIRES localisation-module
)
```

### Como reproduzir só esta etapa (sem compilar)

O IDF roda a coleta de requirements num processo CMake separado. Com um build dir que já tenha os arquivos temporários:

```powershell
$env:TACTILITY_SDK_PATH = "C:\Users\Eduardo Ludgero\.tactility\sdk\0.8.0-dev\platform-esp32p4\TactilitySDK"
$env:ESP_IDF_VERSION   = "v6.1.1"
$b = "Apps\Calculator\build\cmake-build-esp32p4"

& "C:\Espressif\tools\cmake\3.30.2\bin\cmake.exe" -D ESP_PLATFORM=1 `
  "-D" "BUILD_PROPERTIES_FILE=$b\build_properties.temp.cmake" `
  "-D" "COMPONENT_PROPERTIES_FILE=$b\component_properties.temp.cmake" `
  "-D" "COMPONENT_REQUIRES_FILE=$b\component_requires.temp.cmake" `
  -P "C:/esp/v6.1.1/esp-idf/tools/cmake/scripts/component_get_requirements.cmake"
```

### Verificação

Código de saída `0` e o arquivo gerado com os includes corretos:

```powershell
Select-String "$b\component_requires.temp.cmake" -Pattern '___idf_main'
# __component_set_property(___idf_main REQUIRES "TactilitySDK;localisation-module")
# __component_set_property(___idf_main INCLUDE_DIRS "../../../Libraries/AppLocalisation/Include")
```

### Vale para os outros apps

Praticamente todos os apps do hub passam `$ENV{TACTILITY_SDK_PATH}/Modules/<x>/include` no `INCLUDE_DIRS` **e** listam
o mesmo módulo no `REQUIRES` (verificado em MystifyDemo, GpsViewer e Snake), então vão falhar igual no configure.
A mesma remoção resolve — dá para automatizar comparando os módulos citados no caminho com o `REQUIRES` de cada app.

---

## 2. `cannot specify '-o' with '-c' ... with multiple files`

### Sintoma

```
riscv32-esp-elf-gcc.exe: fatal error: cannot specify '-o' with '-c', '-S' or '-E' with multiple files
compilation terminated.
ninja: build stopped: subcommand failed.
```

O erro aparece num arquivo qualquer do IDF (aqui, `esp_driver_i2s/i2s_etm.c`), porque a flag problemática é global.

### Causa

`TactilitySDK.cmake:42-43` fazia:

```cmake
idf_build_set_property(C_COMPILE_OPTIONS "SHELL:-include ${TACTILITY_SDK_PATH}/Modules/app-module/include/sys/ioctl.h" APPEND)
```

O prefixo `SHELL:` é dividido com as regras do `separate_arguments(UNIX_COMMAND)` — espaço separa argumentos e `\` escapa.
Com o caminho contendo `Eduardo Ludgero`, o gcc recebia **três** argumentos:

```
-include
C:/Users/Eduardo
Ludgero/.tactility/sdk/.../sys/ioctl.h
```

O segundo token vira um arquivo de entrada → dois inputs com `-c -o` → erro.

Era visível no `compile_commands.json`:

```
... -include C:/Users/Eduardo Ludgero/.tactility/sdk/.../sys/ioctl.h -o ...i2s_etm.c.obj -c ...i2s_etm.c
```

### Correção (na SDK)

`~/.tactility/sdk/0.8.0-dev/platform-esp32p4/TactilitySDK/TactilitySDK.cmake` (backup em `TactilitySDK.cmake.bak`):

```cmake
idf_build_set_property(C_COMPILE_OPTIONS "SHELL:-include \"${TACTILITY_SDK_PATH}/Modules/app-module/include/sys/ioctl.h\"" APPEND)
idf_build_set_property(CXX_COMPILE_OPTIONS "SHELL:-include \"${TACTILITY_SDK_PATH}/Modules/app-module/include/sys/ioctl.h\"" APPEND)
```

Detalhe de sintaxe: as aspas internas precisam ser `\"` **e** a string CMake precisa ser fechada depois delas
(`ioctl.h\""`). Na primeira tentativa faltou essa aspa de fechamento e o CMake passou a engolir a linha seguinte.

### Verificação

Um script de 3 linhas valida a sintaxe e a expansão sem compilar nada. `check.cmake`:

```cmake
cmake_minimum_required(VERSION 3.20)
include("C:/Users/Eduardo Ludgero/.tactility/sdk/0.8.0-dev/platform-esp32p4/TactilitySDK/TactilitySDK.cmake")
message(STATUS "TactilitySDK.cmake parsed OK")
```

```powershell
& "C:\Espressif\tools\cmake\3.30.2\bin\cmake.exe" -P check.cmake
# esperado: "TactilitySDK.cmake parsed OK" e nenhum "Syntax Warning"
```

E, na expansão:

```
-include
C:/Users/Eduardo Ludgero/.tactility/sdk/.../app-module/include/sys/ioctl.h
```

(dois argumentos, caminho inteiro preservado).

---

## 3. `Guru Meditation` / `Illegal instruction` ao calcular

### Sintoma

O app abre, aceita os dígitos e reinicia no `=`:

```
Guru Meditation Error: Core 1 panic'ed (Illegal instruction). Exception was unhandled.
MEPC : 0x48942dbc   RA : 0x48942dae   MTVAL : 0x20a9c9b3
MCAUSE : 0x00000002
```

### Diagnóstico (o roteiro que funcionou)

1. **MCAUSE 2** = illegal instruction: a CPU buscou algo que não decodifica. O `MTVAL` (`0x20a9c9b3`) é a palavra que falhou.
2. Achar o **offset** da falha. O app é `ET_DYN` carregado em PSRAM; o `MEPC` sozinho não diz nada. A base foi
   deduzida pelos outros ponteiros do dump: `0x4894176c` → `.plt`, `0x48942166` / `0x48944344` / `0x4894465c` → `.text`,
   `0x489449e8` → `.rodata`. A única base que encaixa todos é **`0x4893D700`**:

   | endereço de runtime | offset | seção |
   |---|---|---|
   | `0x4894176c` | `0x406C` | `.plt` (`0x3C80..0x4150`) |
   | `0x48942166` | `0x4A66` | `.text` (`0x4150..0x70F0`) |
   | `0x48942dae` (RA) | `0x56AE` | `.text` |
   | `0x48942dbc` (MEPC) | `0x56BC` | `.text` |
   | `0x489449e8` | `0x72E8` | `.rodata` |

3. Procurar os 4 bytes de `MTVAL` (`b3 c9 a9 20`) no ELF: **uma única ocorrência**, exatamente em `0x56BC`.
4. Desmontar em volta — e o contexto é indexação de array:

   ```
   0x56b0: 0044a983   lw     x19, 4(x9)
   0x56b4: 414989b3   sub    x19, x19, x20
   0x56b8: 0019d993   srli   x19, x19, 1
   0x56bc: 20a9c9b3   sh2add x19, x19, x10   ← MTVAL, byte a byte
   0x56c0: 213a4a33   sh2add x20, x20, x19
   ```

   `sh1add`/`sh2add`/`sh3add` são da extensão **Zba (bitmanip)**. A varredura achou 16 instruções dessas entre
   `0x4150` e `0x6A00` — ou seja, espalhadas pelo `.text`, não um caso isolado.

5. Comparar os flags do app com os do firmware:

   | | `-march` |
   |---|---|
   | app (quebrado — note o `b` depois de `imafc`) | `rv32imafcb_zicsr_zifencei_zaamo_zalrsc_xesploop_xespv` |
   | firmware | `rv32imafc_zicsr_zifencei_zaamo_zalrsc_xesploop_xespv2p1` |

6. A origem do flag está em `esp-idf/components/soc/project_include.cmake`:

   ```cmake
   elseif(CONFIG_IDF_TARGET_ESP32P4 AND CONFIG_ESP32P4_SELECTS_REV_LESS_V3)
       set(_march "rv32imafc_zicsr_zifencei_zaamo_zalrsc")
   elseif(CONFIG_IDF_TARGET_ESP32H4 OR CONFIG_IDF_TARGET_ESP32P4 OR CONFIG_IDF_TARGET_ESP32S31)
       set(_march "rv32imafcb_zicsr_zifencei_zaamo_zalrsc")   # + bitmanip
   ```

7. O `sdkconfig` do firmware fixa `CONFIG_ESP32P4_SELECTS_REV_LESS_V3=y` / `REV_MIN_FULL=100`; o
   `sdkconfig.app.esp32p4` da SDK **não fixava revisão nenhuma**, então o IDF 6.1.1 assumia o default (rev ≥ 3.01) e
   compilava o app com bitmanip — que o eco2 não tem.

Por que só quebrava no `=`? Porque bitmanip só é emitido onde é vantajoso (aritmética de ponteiro em `std::deque`/
`std::string`), e esse é o primeiro caminho do app — `infixToRPN`/`evaluateRPN` dentro de `evaluateExpression` — que
faz esse tipo de indexação.

### Correção (na SDK)

`~/.tactility/sdk/0.8.0-dev/platform-esp32p4/TactilitySDK/sdkconfig.app.esp32p4` (backup em `.bak`), acrescentando:

```ini
CONFIG_ESP32P4_SELECTS_REV_LESS_V3=y
# CONFIG_ESP32P4_REV_MIN_0 is not set
# CONFIG_ESP32P4_REV_MIN_1 is not set
CONFIG_ESP32P4_REV_MIN_100=y
CONFIG_ESP32P4_REV_MIN_FULL=100
CONFIG_ESP_REV_MIN_FULL=100
```

O `tt app build` copia esse arquivo para `Apps/<App>/sdkconfig` **no início de cada build** (incondicionalmente), então
editar o `sdkconfig` do app não adianta: a próxima build sobrescreve.

### Verificação

```powershell
Get-Content Apps\Calculator\build\cmake-build-esp32p4\toolchain\cflags
# -mabi=ilp32f
# -march=rv32imafc_zicsr_zifencei_zaamo_zalrsc_xesploop_xespv2p1   (sem o "b")
# -mtune=esp-base
```

E no binário: zero instruções bitmanip e a palavra antiga ausente (script no Anexo A).

---

## 4. `tool ... has no installed versions` na ativação do ESP-IDF

### Sintoma

```
* Establishing a new ESP-IDF environment ... FAILED
ERROR: tool riscv32-esp-elf has no installed versions. Please run '... idf_tools.py install' to install it.
[... um bloco desses para cada ferramenta ...]
ERROR: Activation script failed
```

Logo depois o build para com `'idf.py' não é reconhecido como um comando interno` e `❌ Building esp32p4 ELF`.
O detalhe que denuncia o problema: as mensagens também citam `An unsupported version of tool cmake was found in
PATH: 4.4.4` para ferramentas que **estão** instaladas.

### Causa

1. `idf_tools.py` monta o caminho de cada ferramenta como `<IDF_TOOLS_PATH>\tools\<nome>` (e o `dist/` e o
   `constraints` também ficam sob `<IDF_TOOLS_PATH>`). O `build.cmd` passava
   `IDF_TOOLS_PATH=C:\Espressif\tools`, então o IDF procurava em `C:\Espressif\tools\tools\riscv32-esp-elf\...`,
   que não existe — daí "no installed versions" para tudo, sobrando só o que está no `PATH` do sistema.
   O valor correto é a pasta que **contém** `tools/`: `C:\Espressif`.
2. Com o caminho certo, a ativação avançou e parou em
   `C:\Espressif\espidf.constraints.v6.1.txt doesn't exist`: nessa instalação o arquivo da versão 6.1 ficou em
   `C:\Espressif\tools\espidf.constraints.v6.1.txt` (só os de 5.5/6.0 estão na raiz).

### Correção

No repositório, `build.cmd`:

```bat
set "IDF_TOOLS_PATH=C:\Espressif"
```

Fora do repositório, uma cópia do arquivo de constraints para a raiz esperada:

```powershell
Copy-Item C:\Espressif\tools\espidf.constraints.v6.1.txt C:\Espressif\espidf.constraints.v6.1.txt
```

### Verificação

```powershell
call C:\esp\v6.1.1\esp-idf\export.bat
# esperado: "* Establishing a new ESP-IDF environment ... OK" e "Done! You can now compile ESP-IDF projects."
idf.py --version        # ESP-IDF v6.1.1
where riscv32-esp-elf-gcc
# C:\Espressif\tools\riscv32-esp-elf\esp-15.2.0_20251204\riscv32-esp-elf\bin\riscv32-esp-elf-gcc.exe
```

### Por que só o `build.cmd` quebrava

O profile PowerShell gerado pelo EIM (`C:\Espressif\tools\Microsoft.v6.1.1.PowerShell_profile.ps1`) também define
`IDF_TOOLS_PATH=C:\Espressif\tools`, mas ele **não chama o `export.bat`**: escreve o `PATH` das ferramentas direto.
Por isso `idf.py` funciona no terminal do usuário e só o `build.cmd`, que ativa via `export.bat`, via o problema.

---

## Checklist rápido

```powershell
cd "C:\Users\Eduardo Ludgero\FlowLAB OS Configs\FlowLAB-OS\FlowAPP_Hub"

python tt.py app build --path Apps/Calculator --architecture esp32p4
# ou, do cmd.exe/PowerShell (ativa o ESP-IDF sozinho): build.cmd Calculator esp32p4

# 1) ISA correta?
Get-Content Apps\Calculator\build\cmake-build-esp32p4\toolchain\cflags

# 2) sem bitmanip no binário? (esperado: 0 e 0)
powershell -File Scripts\check-elf-isa.ps1

# 3) instalar e testar
python tt.py app install --path Apps/Calculator
# ou build+install+run:
python tt.py app bir --path Apps/Calculator --architecture esp32p4
```

---

## Arquivos alterados fora do repositório

O `tt update-sdk` reinstala a SDK e **apaga** as correções de `FlowLABSDK.cmake` e do `sdkconfig.app.esp32p4` (foi o
que aconteceu em 03/12/2026: a SDK foi reinstalada às 19:33 e o app voltou a sair com bitmanip). Guarde isto:

| Arquivo | Mudança | Backup |
|---|---|---|
| `~/.flowlab/sdk/0.8.0-dev/platform-esp32p4/FlowLABSDK/FlowLABSDK.cmake` | aspas no `SHELL:-include` (linhas 42-43) | `FlowLABSDK.cmake.bak` |
| `~/.flowlab/sdk/0.8.0-dev/platform-esp32p4/FlowLABSDK/sdkconfig.app.esp32p4` | bloco de revisão `< 3` | `sdkconfig.app.esp32p4.bak` |
| `C:\Espressif\espidf.constraints.v6.1.txt` | cópia de `C:\Espressif\tools\...` para a raiz, para o `export.bat` ativar | — |
| `Apps/Calculator/main/CMakeLists.txt` | include do SDK removido (redundante) | git |

Depois de cada `tt update-sdk`, confira os três primeiros: sem o item 1 o build falha no `SHELL:-include` (erro de
`-o` com múltiplos arquivos), sem o item 2 o app compila com bitmanip e reinicia no `=`, e sem o item 3 o
`build.cmd` nem ativa o ESP-IDF.

## Pendências e recomendações

1. **Outros apps**: os demais apps do hub vão falhar no configure pelo mesmo `\U`. A correção é a mesma (item 1); vale
   varrer o repositório.
2. **Publicação no catálogo**: o pacote publicado também precisa ser gerado com `sdkconfig` de rev < 3. O `.app` não
   carrega o ISA junto, então quem baixar numa placa eco2 pega o mesmo `Illegal instruction` sem aviso.
3. **Upstream** (dois bugs na SDK/tooling):
   - `sdkconfig.app.*` deveria fixar a revisão do silício (ou o `tt` derivá-la do firmware), em vez de herdar o default
     mais novo do IDF.
   - `tactility_component_register()` não deveria repassar caminhos absolutos de Windows para `cmake_parse_arguments()`
     (ou usar `PARSE_ARGV`, ou documentar que `INCLUDE_DIRS` não aceita caminho absoluto com espaço/`\`).
4. **Placa rev ≥ 3**: se um dia usar P4 rev ≥ 3, o bloco de revisão precisa sair — lá o bitmanip é suportado.

---

## Anexo A — varrer o ELF por instruções bitmanip

O script está em `Scripts/check-elf-isa.ps1` (sem argumentos ele varre o ELF do Calculator) e o código é este:

```powershell
param(
    [string]$Elf = "Apps\Calculator\build\cmake-build-esp32p4\calculator.app.elf"
)

$bytes = [System.IO.File]::ReadAllBytes((Resolve-Path $Elf))
$zba = 0
$old = 0
for ($i = 0; $i -le $bytes.Length - 4; $i++) {
    $w = [uint32]$bytes[$i] -bor ([uint32]$bytes[$i + 1] -shl 8) -bor `
         ([uint32]$bytes[$i + 2] -shl 16) -bor ([uint32]$bytes[$i + 3] -shl 24)
    # opcode 0x33 (OP), funct7 0x10 e funct3 2/4/6 => sh1add/sh2add/sh3add (Zba)
    if (($w -band 0x7f) -eq 0x33 -and (($w -shr 25) -band 0x7f) -eq 0x10) { $zba++ }
    if ($w -eq 0x20a9c9b3) { $old++ }
}
"bitmanip (Zba) words : $zba"
"palavra da falha antiga: $old"
```

Esperado num build correto: `0` e `0`. (A varredura é heurística e varre o arquivo inteiro, inclusive `.rodata`;
para um veredito exato, cheque o `-march` em `toolchain\cflags`.)

## Anexo B — evidências coletadas

```
# ELF do app (antes da correção)
ET_DYN, entry 0x4172
LOAD 0x000000 0x0       FileSiz 0x0734a  R E
LOAD 0x0073e4 0x00083e4 FileSiz 0x00318  RW
.text   0x4150..0x70f0
.rodata 0x70f0..0x734a

# panic
MEPC 0x48942dbc -> .text+0x56BC   (base 0x4893D700)
MTVAL 0x20a9c9b3 -> sh2add x19, x19, x10
MCAUSE 2 (illegal instruction)
```

```
# cflags do app (quebrado) e do firmware
march app      = rv32imafcb_zicsr_zifencei_zaamo_zalrsc_xesploop_xespv
march firmware = rv32imafc_zicsr_zifencei_zaamo_zalrsc_xesploop_xespv2p1
```

```
# sdkconfig: firmware vs app (antes da correção)
firmware: CONFIG_ESP32P4_SELECTS_REV_LESS_V3=y  REV_MIN_FULL=100  REV_MAX_FULL=199
app     : # CONFIG_ESP32P4_SELECTS_REV_LESS_V3 is not set   REV_MIN_FULL=301
```

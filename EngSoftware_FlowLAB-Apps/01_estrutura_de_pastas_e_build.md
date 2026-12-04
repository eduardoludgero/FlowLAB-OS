# Estrutura de pastas e sistema de build do FlowLAB-OS / FlowAPP Hub

> Especialidade: **Arquitetura de pastas e sistema de build**.
> Fonte: código real em `C:/Users/Eduardo/FlowLAB-OS/FlowAPP_Hub` (apps, bibliotecas, scripts e documentação). Nada foi inventado; caminhos e trechos citados foram lidos diretamente dos arquivos. O app **CelulaCarga** é tratado apenas como *alvo* (não foi lido/analisado).

---

## Visão geral

O repositório `FlowLAB-OS` contém, dentro de `FlowAPP_Hub`, um **hub de apps** para o framework rebatizado de Tactility (ESP32-P4, placa Guition JC8012P4A1C). Cada app é um *pacote* independente com seu próprio `CMakeLists.txt`, seu `manifest.properties`, seus ícones e seu código-fonte. O build é feito pelo utilitário `tt.py` (wrappers `tt`, `tt.ps1`, `build.cmd`, `build.ps1`), que baixa/usa o SDK do FlowLAB (`FLOWLAB_SDK_PATH`) e delega a compilação ao ESP-IDF 6.1.1.

A árvore relevante (nível superior):

```
C:/Users/Eduardo/FlowLAB-OS/
├── FlowAPP_Hub/
│   ├── Apps/            ← 31 apps (fora o alvo CelulaCarga)
│   ├── Libraries/       ← 7 bibliotecas compartilhadas (mais 2 submódulos não inicializados)
│   ├── Documentation/   ← publish-app.md, build-windows-troubleshooting.md, license-apps.md
│   ├── Scripts/         ← check-elf-isa.ps1, bump-versions.py, check-app-symbols.py, sprite_tools/
│   ├── TactilityAppPublisher/  ← submódulo git (apppublisher.py)
│   ├── .claude/rules/app-icons.md
│   ├── build.cmd · build.ps1 · tt · tt.ps1 · tt.py
│   └── .gitmodules · README.md
└── EngSoftware_FlowLAB-Apps/   ← destino desta documentação
```

Os 31 apps existentes (excluindo o alvo `CelulaCarga`): `AirMouse`, `Calculator`, `Calendar`, `Clock`, `Diceware`, `Doom`, `EspNowBridge`, `GfxBenchmark`, `GPIO`, `GpsViewer`, `HelloWorld`, `M5UnitTest`, `Maps`, `MediaKeys`, `MidiController`, `MystifyDemo`, `MystifySpiDemo`, `Neatvi`, `Rcc700`, `SatelliteTracker`, `Screensaver`, `SerialConsole`, `Snake`, `TamaTac`, `TodoList`, `Tone`, `TwoEleven`, `UnitLcdGfxDemo`, `Voidskim`, `WebServer`, `Xcc700`.

---

## 1. Layout padrão de cada app

O esqueleto canônico (a maioria dos apps segue exatamente este padrão) é:

```
Apps/<App>/
├── CMakeLists.txt              # projeto CMake raiz (13 linhas, quase idêntico em todos)
├── manifest.properties         # metadados do pacote
├── icon.svg                    # ícone colorido (96×96)
├── icon_mono.svg               # ícone monocromático (96×96, exibido a 24px)
├── translations/               # 8 arquivos .po (gettext)
│   ├── de-DE.po  es-ES.po  fr-FR.po  ja-JP.po
│   ├── ko-KR.po  pt-BR.po  zh-CN.po  zh-TW.po
└── main/
    ├── CMakeLists.txt          # componente "main" do ESP-IDF
    └── Source/                 # código-fonte (.c ou .cpp/.h)
```

Exemplos que seguem o esqueleto completo: `HelloWorld`, `Calculator`, `Clock`, `Snake`, `TodoList`, `TwoEleven`, `Tone`, `SerialConsole`, `GPIO`, `Diceware`, `Calendar`, `AirMouse`, `MediaKeys`, `EspNowBridge`, `GpsViewer`.

**Variações estruturais observadas:**

| Variação | Apps | O que muda |
|---|---|---|
| `main/Include/` (headers públicos do app) | `MystifyDemo`, `GfxBenchmark`, `Voidskim`, `MystifySpiDemo/mystifyspidemo` | além de `Source/`, há `main/Include/Application.h` etc. |
| `assets/` | `Diceware`, `Doom`, `EspNowBridge`, `Maps`, `SatelliteTracker`, `Voidskim`, `WebServer` | dados empacotados junto |
| `common/` (header compartilhado app↔module) | `WebServer`, `Screensaver`, `MystifySpiDemo` | `common/webserver.h`, `common/screensaver.h`, `common/ili9341panel.h` |
| `docs/`, `tools/`, `decor/`, `sprites/`, `CHANGELOG.md`, `THIRD_PARTY.md`, `LICENSE` | `MidiController`, `Maps`, `SatelliteTracker`, `TamaTac`, `GpsViewer`, `Clock`, `Neatvi`, `Rcc700`, `Xcc700` | material auxiliar/licenças |
| **Sem** `translations/`, `icon.svg`, `icon_mono.svg` | `Neatvi`, `Rcc700`, `Xcc700` (headless) | apps de linha de comando (`app.0.headless=true`) |
| Sem `translations/` (mas com ícones) | `M5UnitTest` | app de hardware sem textos localizados |
| Multi-projeto (app + módulo de kernel) | `WebServer`, `Screensaver` | raiz + subpastas `webserver/` + `webserver-module/` (e `screensaver/` + `screensaver-module/`), cada uma com seu próprio `CMakeLists.txt` |
| Multi-projeto **sem `CMakeLists.txt` raiz** | `MystifySpiDemo` | 5 subprojetos independentes (`mystifyspidemo`, `ili9341-panel-module`, `ili9341-panel-settings`, `ili9341panel`, `paneldashboard`), cada um com seu `CMakeLists.txt`; só há `manifest.properties` + ícones na raiz |
| Código vendored (third-party) | `Doom` (`main/doomgeneric/`), `Voidskim` (`Libraries/Jet`) | listas explícitas de arquivos em vez de só `GLOB_RECURSE` |

---

## 2. Os CMakeLists (raiz e `main/`)

### 2.1 CMakeLists.txt raiz — formato canônico

Idêntico (a menos do nome do projeto) em quase todos os apps. Exemplo real de `Apps/HelloWorld/CMakeLists.txt`:

```cmake
# tactility-cmakelists-version: 1
cmake_minimum_required(VERSION 3.20)

if (NOT DEFINED ENV{FLOWLAB_SDK_PATH})
    message(FATAL_ERROR "FLOWLAB_SDK_PATH environment variable is not set")
endif()

get_filename_component(FLOWLAB_SDK_PATH "$ENV{FLOWLAB_SDK_PATH}" ABSOLUTE)
include("${FLOWLAB_SDK_PATH}/FlowLABSDK.cmake")

tactility_project_pre(helloworld)
project(helloworld)
tactility_project_post(helloworld)
```

Pontos-chave:

- O marcador `# tactility-cmakelists-version: 1` identifica a versão do esqueleto.
- O build **exige** a variável de ambiente `FLOWLAB_SDK_PATH` (apontando para `.../platform-<arch>/FlowLABSDK`). Sem ela, o configure falha com `message(FATAL_ERROR ...)`.
- A macro `tactility_project_pre(<nome>)` / `tactility_project_post(<nome>)` envolve o `project(<nome>)` do CMake. O `<nome>` é, por convenção, **o mesmo do binário** (`app.0.binary`), em minúsculas e sem pontos.

### 2.2 CMakeLists.txt de `main/` — formato canônico (C simples)

`Apps/HelloWorld/main/CMakeLists.txt` (app C — fonte único `main.c`):

```cmake
include("$ENV{FLOWLAB_SDK_PATH}/FlowLABSDK.cmake")

file(GLOB_RECURSE SOURCE_FILES Source/*.c*)
set(L10N_DIR ../../../Libraries/AppLocalisation)

tactility_component_register(
    SRCS ${SOURCE_FILES} ${L10N_DIR}/Source/AppLocalisation.c
    INCLUDE_DIRS ${L10N_DIR}/Include $ENV{FLOWLAB_SDK_PATH}/Modules/localisation-module/include
    REQUIRES localisation-module
)
```

Anatomia do componente:

- `include("$ENV{FLOWLAB_SDK_PATH}/FlowLABSDK.cmake")` — repete o include do SDK para registrar o componente no ESP-IDF.
- `file(GLOB_RECURSE SOURCE_FILES Source/*.c*)` — o glob `*.c*` casa **tanto `.c` quanto `.cpp`**, por isso o mesmo esqueleto funciona para apps C e C++.
- `tactility_component_register(SRCS ... INCLUDE_DIRS ... REQUIRES ...)` — a macro que registra o componente. `SRCS` lista os fontes, `INCLUDE_DIRS` os diretórios de include, `REQUIRES` os componentes do ESP-IDF/SDK.
- O app que usa traduções compila **dentro dele** o `AppLocalisation.c` da biblioteca compartilhada (`${L10N_DIR}/Source/AppLocalisation.c`), referenciada por caminho relativo `../../../Libraries/AppLocalisation`.

### 2.3 Variação C++

`Apps/Calculator/main/CMakeLists.txt` (app C++ — `Source/main.cpp`, `Calculator.cpp/.h`) tem uma nota importante sobre caminho do SDK no Windows:

```cmake
include("$ENV{FLOWLAB_SDK_PATH}/FlowLABSDK.cmake")

file(GLOB_RECURSE SOURCE_FILES Source/*.c*)
set(L10N_DIR ../../../Libraries/AppLocalisation)

# The SDK's include directory is not passed here on purpose: REQUIRES below already exports
# localisation-module's public include dir. Passing ${FLOWLAB_SDK_PATH} as an argument breaks on
# Windows paths such as "C:\Users\Eduardo Ludgero\...": cmake_parse_arguments() (inside
# tactility_component_register) re-parses its arguments as CMake code, so the backslash fails as an
# invalid escape ('\U') and the space splits the path in two.
tactility_component_register(
    SRCS ${SOURCE_FILES} ${L10N_DIR}/Source/AppLocalisation.c
    INCLUDE_DIRS "${L10N_DIR}/Include"
    REQUIRES localisation-module
)
```

> **Regra prática derivada do código**: nunca passar `$ENV{FLOWLAB_SDK_PATH}/...` dentro de `INCLUDE_DIRS`; o include público do módulo já é exportado pelo `REQUIRES`. (Detalhado em `Documentation/build-windows-troubleshooting.md`, seção 1.)

### 2.4 Variações de `REQUIRES` e `INCLUDE_DIRS`

Conforme o app usa mais recursos do SDK/bibliotecas, o `REQUIRES` cresce:

- `REQUIRES localisation-module` — apps com traduções (padrão).
- `REQUIRES graphics-module esp_driver_ppa localisation-module` — apps de render via Gfx (`MystifyDemo`, `GfxBenchmark`, `UnitLcdGfxDemo`), que também colam `GFX_FILES` e `INPUT_FILES`:

```cmake
file(GLOB_RECURSE SOURCE_FILES Source/*.c*)
file(GLOB_RECURSE GFX_FILES ../../../Libraries/Gfx/Source/*.c*)
file(GLOB_RECURSE INPUT_FILES ../../../Libraries/Input/Source/*.c*)
set(L10N_DIR ../../../Libraries/AppLocalisation)

tactility_component_register(
    SRCS ${SOURCE_FILES} ${GFX_FILES} ${INPUT_FILES} ${L10N_DIR}/Source/AppLocalisation.c
    INCLUDE_DIRS "Include" ../../../Libraries/Gfx/Include ../../../Libraries/Input/Include $ENV{FLOWLAB_SDK_PATH}/Modules/graphics-module/include $ENV{FLOWLAB_SDK_PATH}/Libraries/FlowLABFreeRtos/Include ${L10N_DIR}/Include $ENV{FLOWLAB_SDK_PATH}/Modules/localisation-module/include
    REQUIRES graphics-module esp_driver_ppa localisation-module
)
```

  (trecho real de `Apps/MystifyDemo/main/CMakeLists.txt` — note que *este* arquivo ainda mantém os caminhos absolutos `$ENV{FLOWLAB_SDK_PATH}/...` no `INCLUDE_DIRS`; são exatamente os casos apontados como frágeis no troubleshooting).

- `REQUIRES FlowLABSDK driver esp_driver_ppa esp_mm localisation-module` — apps pesados (`Doom`, `Voidskim`).
- `REQUIRES lvgl-module wifi-module localisation-module` — app do WebServer (`webserver/main/CMakeLists.txt`).
- `REQUIRES http-module wifi-module` — o módulo `webserver-module/main/CMakeLists.txt` (não tem L10N).
- `REQUIRES lvgl-module` — `screensaver-module`.
- `REQUIRES graphics-module esp_driver_ppa log` — `mystifyspidemo` (subprojeto com `main/Include/`).
- Sem `REQUIRES` — `M5UnitTest` e `MidiController` (só colam a biblioteca `M5UnitModules`):

```cmake
file(GLOB_RECURSE SOURCE_FILES Source/*.c*)
file(GLOB_RECURSE UNIT_MODULE_FILES ../../../Libraries/M5UnitModules/Source/*.c*)
tactility_component_register(SRCS ${SOURCE_FILES} ${UNIT_MODULE_FILES} INCLUDE_DIRS ../../../Libraries/M5UnitModules/Include)
```

- `TamaTac` (SfxEngine): `tactility_component_register(SRCS ${SOURCE_FILES} ${SFX_ENGINE_FILES} INCLUDE_DIRS ../../../Libraries/SfxEngine/Include $ENV{FLOWLAB_SDK_PATH}/Libraries/FlowLABFreeRtos/Include)` — sem `REQUIRES`.

### 2.5 Caso multi-projeto: WebServer e Screensaver

O pacote tem um `CMakeLists.txt` raiz (projeto "guarda-chuva") e cada subpasta é um projeto completo.

`Apps/WebServer/CMakeLists.txt` (raiz):

```cmake
tactility_project_pre(webserver)
project(webserver)
tactility_project_post(webserver)
```

`Apps/WebServer/webserver/CMakeLists.txt` e `webserver-module/CMakeLists.txt` repetem o mesmo bloco, mas com nomes qualificados:

```cmake
tactility_project_pre(flowlab.webserver.webserver)
project(flowlab.webserver.webserver)
tactility_project_post(flowlab.webserver.webserver)
```

```cmake
tactility_project_pre(flowlab.webserver.webserver-module)
project(flowlab.webserver.webserver-module)
tactility_project_post(flowlab.webserver.webserver-module)
```

O `main/CMakeLists.txt` do subprojeto `webserver` usa `set(L10N_DIR ../../../../Libraries/AppLocalisation)` (um nível a mais de `../`), e inclui `INCLUDE_DIRS ../../common ...` para o header compartilhado `common/webserver.h`. O `manifest.properties` vincula o binário do módulo via `module.0.binary=webserver-module` (ver §3).

### 2.6 Caso multi-app sem raiz: MystifySpiDemo

`Apps/MystifySpiDemo` **não tem** `CMakeLists.txt` na raiz. Cada um dos 5 subprojetos (`mystifyspidemo/`, `ili9341-panel-module/`, `ili9341-panel-settings/`, `ili9341panel/`, `paneldashboard/`) possui seu próprio `CMakeLists.txt` completo (bloco `tactility_project_pre`/`project`/`post` + `main/CMakeLists.txt`). O `manifest.properties` mapeia cada `app.N.binary` para um desses subprojetos (e `module.0.binary=ili9341-panel-module`).

### 2.7 Apps headless (C puro, CLI)

`Apps/Neatvi/CMakeLists.txt` usa `project(vi)` (o binário é `vi`, não `neatvi`):

```cmake
tactility_project_pre(vi)
project(vi)
tactility_project_post(vi)
```

`Apps/Neatvi/main/CMakeLists.txt` — glob só de `.c` e sem L10N:

```cmake
file(GLOB_RECURSE SOURCE_FILES Source/*.c)
tactility_component_register(SRCS ${SOURCE_FILES})

# neatvi code style (third-party, kept unmodified)
set(NEATVI_COMPILE_OPTIONS -Wno-missing-field-initializers -Wno-char-subscripts -Wno-implicit-fallthrough -Wno-format-truncation)
if (DEFINED COMPONENT_LIB)
    target_compile_options(${COMPONENT_LIB} PRIVATE ${NEATVI_COMPILE_OPTIONS})
else ()
    target_compile_options(${PROJECT_NAME} PRIVATE ${NEATVI_COMPILE_OPTIONS})
endif ()
```

> Detalhe de portabilidade: apps como `Doom`, `Voidskim` e `Neatvi` diferenciam `COMPONENT_LIB` (build ESP-IDF) de `PROJECT_NAME` (build host/linux/macOS) para aplicar `target_compile_options`/`target_link_options`.

### 2.8 Código vendored com lista explícita (Doom)

`Apps/Doom/main/CMakeLists.txt` (159 linhas) é o caso extremo: além do `GLOB_RECURSE` do app, lista explicitamente ~80 fontes C/C++ de `doomgeneric/`, aplica `set_source_files_properties(... COMPILE_FLAGS ...)` para silenciar warnings de código de terceiros, define `target_compile_definitions(...)` (`DOOMGENERIC_RESX=320`, `FEATURE_SOUND`, `DBOPL_STANDALONE`) e força `target_compile_options(... PRIVATE -O2)`.

---

## 3. O formato de `manifest.properties`

### 3.1 Campos obrigatórios (base)

Exemplo real de `Apps/HelloWorld/manifest.properties`:

```properties
manifest.version=0.3
target.sdk=0.8.0-dev
target.platforms=all
id=flowlab.helloworld
version.name=0.24.0
version.code=24
name=Hello World
description.short=App de exemplo mínimo
description=App de exemplo mínimo que mostra uma janela com barra de ferramentas e uma saudação. Serve como ponto de partida para desenvolver seus próprios apps.
app.0.id=flowlab.helloworld
app.0.name=Hello World
app.0.binary=helloworld
```

Campos e significados (todos confirmados no código real):

| Campo | Significado |
|---|---|
| `manifest.version` | versão do *formato* do manifesto (sempre `0.3` em todos os apps) |
| `target.sdk` | versão do SDK FlowLAB/Tactility (todos `0.8.0-dev`) |
| `target.platforms` | arquiteturas-alvo: `all`, ou lista `esp32,esp32s3,esp32p4,esp32s31`, `esp32s3,esp32p4`, `esp32p4` etc. |
| `id` | identificador global do pacote (`flowlab.<nome>`) |
| `version.name` | versão legível exibida na UI |
| `version.code` | inteiro monotônico — decide se o hub oferece atualização |
| `name` | nome de exibição do pacote |
| `description.short` / `description` | descrições curta/longa (em pt-BR, sem variantes por idioma no catálogo) |
| `app.0.id` / `app.0.name` / `app.0.binary` | o app principal: id, nome e **nome do binário** (que coincide com o `project(...)` do CMake) |

### 3.2 Campos opcionais e variações

| Campo | Onde aparece | Significado |
|---|---|---|
| `app.N` (1, 2, 3…) | `MystifySpiDemo` (`app.1` a `app.3`) | múltiplos apps em um pacote |
| `app.N.headless=true` | `Neatvi`, `Rcc700`, `Xcc700`, `MystifySpiDemo` (`app.3`) | app sem UI (sem ícones) |
| `app.N.hidden=false` | idem | aparece/não aparece no launcher |
| `app.N.stack.depth=8192|16384` | `Neatvi`, `Rcc700`, `Xcc700`, `Calendar` | tamanho da pilha da task do app |
| `app.N.cleanup=true` | `Rcc700`, `Xcc700` | liberar recursos ao fechar |
| `module.0.binary=<nome>` | `WebServer` (`webserver-module`), `Screensaver` (`screensaver-module`), `MystifySpiDemo` (`ili9341-panel-module`) | binário do **módulo de kernel** que acompanha o pacote |
| `requires.ram=2M|8M` | `Neatvi`, `Rcc700`, `TamaTac` (`2M`), `Maps` (`8M`) | exigência de RAM |
| `requires.device.id=m5stack-tab5` | `MidiController`, `MystifySpiDemo` | exige um aparelho específico |

Exemplo de manifesto com quase tudo, `Apps/MystifySpiDemo/manifest.properties` (trecho):

```properties
app.0.id=flowlab.mystifyspidemo
app.0.name=Mystify SPI Demo
app.0.binary=mystifyspidemo
app.1.id=flowlab.ili9341panelsettings
app.1.name=ILI9341 Panel
app.1.binary=ili9341-panel-settings
app.2.id=flowlab.paneldashboard
app.2.name=Panel Dashboard
app.2.binary=paneldashboard
app.3.id=flowlab.ili9341panelcli
app.3.name=ILI9341 Panel CLI
app.3.binary=ili9341panel
app.3.headless=true
app.3.hidden=false
module.0.binary=ili9341-panel-module
requires.device.id=m5stack-tab5
```

### 3.3 Binário ≠ nome do app

`Neatvi`: `app.0.name=Neatvi` mas `app.0.binary=vi` (e `project(vi)`). `Rcc700`/`Xcc700`: `app.0.binary=rcc700`/`xcc700` (headless). O `app.0.binary` **deve** bater com o nome passado a `project(...)` e com o nome do binário gerado em `build/<id>.app`.

---

## 4. Organização de `FlowAPP_Hub/Libraries` e como os apps referenciam

Cada biblioteca compartilhada vive em `FlowAPP_Hub/Libraries/<Nome>/` com `Include/` (headers) e `Source/` (fontes), exceto as *header-only*:

```
Libraries/
├── AppLocalisation/   Include/AppLocalisation.h + Source/AppLocalisation.c   (C)
├── Bleep/             Include/Bleep/*.h + Source/*.cpp                        (C++)
├── Gfx/               Include/gfx/*.h + Source/*.cpp                          (C++)
├── Input/             Include/input/AnyInput.h + Source/AnyInput.cpp          (C++)
├── M5UnitModules/     Include/Unit*.h + Source/Unit*.cpp                      (C++)
├── SfxEngine/         Include/SfxEngine.h + Source/SfxEngine.cpp              (C++)
└── UnitLcdGfx/        Include/UnitLcdSink.h                                   (header-only)
```

Além dessas 7, o `.gitmodules` declara mais 2 submódulos que **não estão inicializados** neste checkout: `Libraries/Jet` (usado por `Voidskim`) e `Libraries/Lexbor`. Conferido: as pastas `Libraries/Jet` e `Libraries/Lexbor` **não existem** no disco. Quem for compilar `Voidskim` precisa de `git submodule update --init`.

Como os apps as referenciam — **não há** `idf_component` nem target CMake para as bibliotecas; elas são **coladas ao componente `main`** por caminho relativo:

| Biblioteca | Padrão de referência (código real) |
|---|---|
| `AppLocalisation` | `set(L10N_DIR ../../../Libraries/AppLocalisation)` + `SRCS ... ${L10N_DIR}/Source/AppLocalisation.c` + `INCLUDE_DIRS ... ${L10N_DIR}/Include` + `REQUIRES localisation-module`. (Em multi-projeto: `../../../../Libraries/AppLocalisation`.) |
| `Gfx` | `file(GLOB_RECURSE GFX_FILES ../../../Libraries/Gfx/Source/*.c*)` + `INCLUDE_DIRS .../Gfx/Include` |
| `Input` | `file(GLOB_RECURSE INPUT_FILES ../../../Libraries/Input/Source/*.c*)` + `INCLUDE_DIRS .../Input/Include` |
| `M5UnitModules` | `file(GLOB_RECURSE UNIT_MODULE_FILES ../../../Libraries/M5UnitModules/Source/*.c*)` + `INCLUDE_DIRS .../M5UnitModules/Include` (ou `file(GLOB UNIT_FILES ...UnitLcd.cpp ...UnitPaHub.cpp)` para colar só 2 fontes, em `UnitLcdGfxDemo`) |
| `SfxEngine` | `file(GLOB_RECURSE SFX_ENGINE_FILES ../../../Libraries/SfxEngine/Source/*.c*)` + `INCLUDE_DIRS .../SfxEngine/Include` (`TamaTac`) |
| `Bleep` | `set(BLEEP_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../../../Libraries/Bleep)` + `file(GLOB BLEEP_SOURCES ${BLEEP_DIR}/Source/*.cpp)` + `INCLUDE_DIRS ... "${BLEEP_DIR}/Include"` (`Voidskim`) |
| `UnitLcdGfx` | apenas `INCLUDE_DIRS ... ../../../Libraries/UnitLcdGfx/Include` (header-only, `UnitLcdGfxDemo`) |

Inclusões correspondentes no código (padrão de namespace dos headers): `#include <AppLocalisation.h>`, `#include <gfx/Gfx.h>`, `#include <input/AnyInput.h>`, `#include <UnitLcd.h>`, `#include <UnitLcdSink.h>`, `#include <UnitPaHub.h>`, `#include "SfxEngine.h"`, `#include <Bleep/AudioOutput.h>`, `#include <Bleep/Sequencer.h>`.

---

## 5. Scripts de build e documentação

### 5.1 `tt.py` — a ferramenta central

`FlowAPP_Hub/tt.py` (`TT_VERSION = "1.4.0"`) é o *driver* de todas as operações. Pontos-chave do código:

- Lê o SDK de `FLOWLAB_SDK_PATH` quando definida, senão baixa de `CDN_URL = "https://raw.githubusercontent.com/eduardoludgero/FlowLAB-OS/main/hub"` para `~/.flowlab/sdk/<versão>/...`.
- A versão do SDK vem de `target.sdk` do `manifest.properties` (função `read_project_properties`); a arquitetura vem de `target.platforms` (ou `-a/--architecture`); `target.platforms=all` expande para **todas** as plataformas do SDK (`prepare_sdk`).
- Roda `<comando>.py` da pasta `sdk/<versão>/tools/` (`run_tool`), com `environment["FLOWLAB_SDK_VERSION"]`, `FLOWLAB_SDK_PATH`, `TT_DIRECTORY`, `TT_VERSION`.
- Comandos embutidos: `tt host` e `tt sdk` (não precisam de SDK).
- Comando de build típico: `tt app build --path Apps/<App> -a esp32p4` (delegado para `tools/app.py`).

### 5.2 Wrappers

| Arquivo | Plataforma | Função |
|---|---|---|
| `tt` | Linux/macOS | `exec python3 tt.py "$@"` |
| `tt.ps1` | Windows | roda `tt.py` via `py -3` ou `python`, repassando `@args` |
| `build.cmd` | Windows (cmd.exe) | ativa o ESP-IDF 6.1.1 via `export.bat` e chama `python tt.py app build --path Apps\%APP% -a %ARCH%` (arch default `esp32p4`). Fixa `IDF_PATH=C:\esp\v6.1.1\esp-idf`, `IDF_TOOLS_PATH=C:\Espressif`, `IDF_PYTHON_ENV_PATH`, `ESP_ROM_ELF_DIR`, `OPENOCD_SCRIPTS`, `IDF_CCACHE_ENABLE=1` |
| `build.ps1` | Windows (PowerShell) | ativa o ESP-IDF via `C:\Espressif\tools\Microsoft.v6.1.1.PowerShell_profile.ps1` e chama `python tt.py app build -a $Arch` (default `esp32s3`) dentro da pasta do app |

### 5.3 Scripts auxiliares em `Scripts/`

- `check-elf-isa.ps1` — varre o ELF por instruções bitmanip (Zba) e pela palavra da falha antiga (`0x20a9c9b3`); esperado `0` e `0` para a placa P4 eco2.
- `bump-versions.py`, `check-app-symbols.py`, `sprite_tools/` (`sprite2c.py`, `spritedata2png.py`, `generate_placeholders.py`, `gen_bgdecor.py`).

### 5.4 Documentação

- `Documentation/publish-app.md` — passo a passo (validado no Calculator v33) para publicar no catálogo: bump de `version.code` > atual, `build.cmd Calculator esp32p4`, conferir ISA (`toolchain\cflags` sem `b` em `-march`), copiar `<id>-<code>.app` + ícones para `hub/apps/<sdk>/`, atualizar `<id>.json` e `list-<arch>-<page>.json`, commitar em `main`. Também documenta o fluxo `apphub refresh` no aparelho e o uso do `TactilityAppPublisher` como alternativa.
- `Documentation/build-windows-troubleshooting.md` — 4 falhas documentadas (todas em caminhos com espaço + P4 eco2): (1) `Invalid character escape '\U'` no `cmake_parse_arguments` (fix: não passar `$ENV{FLOWLAB_SDK_PATH}` em `INCLUDE_DIRS`), (2) `-o` com múltiplos arquivos por `SHELL:-include` sem aspas (fix na SDK), (3) `Guru Meditation / Illegal instruction` por bitmanip (fix: `CONFIG_ESP32P4_SELECTS_REV_LESS_V3=y` no `sdkconfig.app.esp32p4`), (4) `tool has no installed versions` (`IDF_TOOLS_PATH=C:\Espressif` + constraints). Importante: **`tt update-sdk` apaga** as correções na SDK.
- `Documentation/license-apps.md` — licenciamento (GPL v3, exceto apps com `LICENSE` próprio).

### 5.5 Convenção de ícones (`.claude/rules/app-icons.md`)

- Todo app **com UI** tem `icon.svg` (colorido) e `icon_mono.svg` (mono), na raiz ao lado de `manifest.properties`. Apps `headless=true` **não** têm ícones.
- `icon.svg`: `width="96" height="96" viewBox="0 0 96 96"`, fundo full-bleed (`<rect width="96" height="96">`), glifo sem `<text>` (desenhar dígitos/letras como paths), cor de marca quando relevante.
- `icon_mono.svg`: `width="24" height="24" viewBox="0 0 96 96"`, preto puro `#000000` em transparente, glifo ~80px dos 96px (~83%), traços com stroke 3-4 (round cap/join), nada mais fino que ~4 unidades.
- Conferência com ImageMagick (`magick`) em tamanho real e em 24px.

Exemplo real de `Apps/HelloWorld/icon.svg` (uma linha): `<svg ... width="96" height="96" viewBox="0 0 96 96"><rect width="96" height="96" fill="#EC4899"/><path .../>...</svg>`; e `icon_mono.svg` com `stroke="#000000" stroke-width="4" stroke-linecap="round" stroke-linejoin="round"`.

---

## 6. Esqueleto canônico de um novo app

Arquivos mínimos para um app **com UI e tradução** (modelo = `HelloWorld`):

```
Apps/NovoApp/
├── CMakeLists.txt            # bloco tactility_project_pre/project/post (project(<binario>))
├── manifest.properties       # manifest.version=0.3, target.sdk=0.8.0-dev, id, app.0.*
├── icon.svg                  # 96×96, fundo + glifo
├── icon_mono.svg             # 24×24 / viewBox 96, preto puro
├── translations/{de-DE,es-ES,fr-FR,ja-JP,ko-KR,pt-BR,zh-CN,zh-TW}.po
└── main/
    ├── CMakeLists.txt        # include FlowLABSDK.cmake + GLOB Source/*.c* + tactility_component_register
    └── Source/main.c (ou main.cpp)
```

**`CMakeLists.txt` raiz** (copiar de `HelloWorld`, trocando o nome):

```cmake
# tactility-cmakelists-version: 1
cmake_minimum_required(VERSION 3.20)

if (NOT DEFINED ENV{FLOWLAB_SDK_PATH})
    message(FATAL_ERROR "FLOWLAB_SDK_PATH environment variable is not set")
endif()

get_filename_component(FLOWLAB_SDK_PATH "$ENV{FLOWLAB_SDK_PATH}" ABSOLUTE)
include("${FLOWLAB_SDK_PATH}/FlowLABSDK.cmake")

tactility_project_pre(novoapp)
project(novoapp)
tactility_project_post(novoapp)
```

**`main/CMakeLists.txt`** (modelo C++ com tradução, já sem o include absoluto do SDK — a forma "corrigida" do `Calculator`):

```cmake
include("$ENV{FLOWLAB_SDK_PATH}/FlowLABSDK.cmake")

file(GLOB_RECURSE SOURCE_FILES Source/*.c*)
set(L10N_DIR ../../../Libraries/AppLocalisation)

tactility_component_register(
    SRCS ${SOURCE_FILES} ${L10N_DIR}/Source/AppLocalisation.c
    INCLUDE_DIRS "${L10N_DIR}/Include"
    REQUIRES localisation-module
)
```

**`manifest.properties`** mínimo (ajustar id/nome/versão):

```properties
manifest.version=0.3
target.sdk=0.8.0-dev
target.platforms=esp32p4
id=flowlab.novoapp
version.name=0.1.0
version.code=1
name=Novo App
description.short=Descrição curta
description=Descrição longa.
app.0.id=flowlab.novoapp
app.0.name=Novo App
app.0.binary=novoapp
```

---

## Recomendações para o app CelulaCarga

1. **Seguir o esqueleto `Calculator` (C++) como base.** O `CelulaCarga` é um app com UI (célula de carga → medição e tela), então o modelo certo é um app C++ com `main/Source/main.cpp` + classes, `translations/` e os dois ícones — e **não** o modelo headless (`Neatvi`/`Rcc700`) nem o multi-projeto com módulo de kernel. Copie a estrutura de `Apps/Calculator` e troque `project(calculator)` → `project(celulacarga)`, `app.0.binary=celulacarga`.

2. **No `main/CMakeLists.txt`, adote a forma "corrigida" do Calculator.** Não coloque `$ENV{FLOWLAB_SDK_PATH}/...` dentro de `INCLUDE_DIRS` (evita o erro `Invalid character escape '\U'` documentado em `build-windows-troubleshooting.md` §1). Use apenas `INCLUDE_DIRS "${L10N_DIR}/Include"` + `REQUIRES localisation-module`. Se precisar de mais módulos (ex.: driver I2C/ADC para a célula de carga), acrescente ao `REQUIRES` — **nunca** como caminho absoluto no `INCLUDE_DIRS`.

3. **Declare `target.platforms=esp32p4` (não `all`).** A placa-alvo é a Guition JC8012P4A1C (ESP32-P4). Seguir `Calculator`/`Screensaver`/`EspNowBridge` (`esp32p4` apenas) mantém o `.app` enxuto e bate com o que o catálogo realmente contém (ver `publish-app.md` §1). Se precisar de PSRAM para buffers de leitura, use `requires.ram=2M` (como `TamaTac`/`Neatvi`).

4. **Gere os dois ícones conforme `.claude/rules/app-icons.md`.** `icon.svg` 96×96 com fundo full-bleed + glifo (sugestão de metáfora: uma célula de carga/ponte de Wheatstone ou um peso), sem `<text>`; `icon_mono.svg` 24×24 preto puro, glifo ~80/96px. Confira o render a 24px antes de commitar (o comando `magick` está na regra).

5. **Depois do build, valide a ISA na placa P4 eco2.** Rode `build.cmd CelulaCarga esp32p4` e confirme `Get-Content Apps\CelulaCarga\build\cmake-build-esp32p4\toolchain\cflags` sem `b` depois de `imafc` (e `Scripts\check-elf-isa.ps1` com `0` e `0`). Esse passo evitou o *Guru Meditation / Illegal instruction* do Calculator (bitmanip) e é mandatório aqui também.

6. **Se o app precisar de um componente de hardware isolado (driver da célula de carga como módulo de sistema), espelhe o padrão `WebServer`/`Screensaver`** — subpasta `<nome>-module/` com seu próprio `CMakeLists.txt` e `module.0.binary=<nome>-module` no manifesto. Caso contrário, mantenha um app único com as bibliotecas compartilhadas coladas por `file(GLOB_RECURSE ... Libraries/.../Source/*.c*)` no `main/CMakeLists.txt` (padrão de `TamaTac`/`M5UnitTest`).

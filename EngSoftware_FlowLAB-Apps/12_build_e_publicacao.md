# Build e publicação de apps do FlowAPP Hub

> Especialidade: **runbook de compilação e publicação**. Escrito para ser seguido em outra
> máquina sem depender da memória de quem montou o ambiente.
>
> Complementa `FlowAPP_Hub/Documentation/build-windows-troubleshooting.md`, que guarda o
> histórico dos erros de Windows (MinGW, `-L` sem quoting, bitmanip). Aqui o foco é o
> **processo**: o que instalar, o que trocar de uma máquina para outra, como compilar, como
> publicar e como saber que deu certo.

---

## 1. O que é fonte, o que é artefato e o que é catálogo

| Caminho | O que é | Vai para o git? |
|---|---|---|
| `FlowAPP_Hub/Apps/<App>/main/Source/` | código do app | sim |
| `FlowAPP_Hub/Apps/<App>/manifest.properties` | id, versão, plataformas, descrições | sim |
| `FlowAPP_Hub/Apps/<App>/{icon.svg,icon_mono.svg}` | ícones | sim |
| `FlowAPP_Hub/Apps/<App>/build/` | ELF, objetos, `flowlab.<app>.app` | **não** (`.gitignore`) |
| `FlowAPP_Hub/Apps/<App>/sdkconfig` | cópia gerada pelo `tt.py` a cada build | **não** (`.gitignore`) |
| `hub/apps/0.8.0/` | catálogo publicado: `.app`, ícones `-<code>`, JSONs | **sim** |
| `_sdk/` | cópia local do SDK (opcional, offline) | não (`.gitignore`) |
| `_backup/` | baseline e relatórios locais | não (`.gitignore`) |

Regra prática: **`build/` nunca é versionado e nunca é editado à mão**. Se o build quebrar de
forma estranha, apaga a pasta e recompila (ver §8).

---

## 2. Pré-requisitos

| Item | Versão | Observação |
|---|---|---|
| ESP-IDF | **6.1.x** | 6.0.3 e 5.5 não funcionam com o SDK 0.8.0-dev |
| Python | 3.11+ | o venv do próprio IDF serve |
| MinGW g++ | qualquer GCC recente | **obrigatório em caminho sem espaço** (ferramenta de fontes do SDK) |
| ccache | opcional | acelera muito o rebuild; o SDK já liga por padrão |

O g++ é usado por `Buildscripts/generate-fonts.py` (dentro do SDK). Se o MinGW estiver em
`C:\Users\Eduardo Ludgero\...`, o linker corta o caminho no primeiro espaço e falha com
`file format not recognized`. Por isso o toolchain fica em `C:\Users\Public\mingw64`.

---

## 3. Os três jeitos de compilar

### 3.1 Script de build + publicação (recomendado)

Roda da **raiz do workspace**:

```powershell
cd "C:\Users\Eduardo Ludgero\FlowLAB OS Configs\FlowLAB-OS"

python build_and_publish.py publish  <App> esp32p4   # build + checagem de símbolos + catálogo
python build_and_publish.py build    <App> esp32p4   # só compila
python build_and_publish.py check    <App> esp32p4   # só confere símbolos exportados
python build_and_publish.py populate <App>           # só copia para hub/apps
```

O `publish` faz três etapas, nesta ordem:

1. **build** — ativa o perfil do ESP-IDF numa sessão de PowerShell, põe o g++ do host no
   `PATH` e chama `python tt.py app build --path Apps\<App> -a esp32p4`;
2. **check** — roda `Scripts/check-app-symbols.py` contra o checkout do firmware;
3. **populate** — copia `.app` + ícones para `hub/apps/<sdk>/` e reescreve os JSONs.

Se a etapa 2 achar símbolo faltando, o catálogo **não** é atualizado (ver §8, linha "Can't find").

### 3.2 `build.cmd` (independente de execution policy)

```powershell
cd "C:\Users\Eduardo Ludgero\FlowLAB OS Configs\FlowLAB-OS\FlowAPP_Hub"
.\build.cmd <App> esp32p4
```

Ele ignora o script Python: exporta as variáveis do IDF, chama `export.bat` e executa o
`tt.py` direto. É o caminho mais próximo do que a Espressif documenta — útil quando o script
Python está com problema de ambiente.

### 3.3 `tt.py` direto

```powershell
cd "C:\Users\Eduardo Ludgero\FlowLAB OS Configs\FlowLAB-OS\FlowAPP_Hub"
python tt.py app build --path Apps\Calculator -a esp32p4
```

Exige o IDF já exportado no terminal (`export.bat`) e o `FLOWLAB_SDK_PATH` apontando para um
SDK válido (ou o SDK padrão em `~/.flowlab`).

---

## 4. Primeira vez em outra máquina: o que trocar

Este é o ponto que mais quebra ao migrar. São **cinco** lugares, e todos são caminho absoluto
de máquina.

### 4.1 Um único arquivo: `FlowAPP_Hub\env.local.cmd`

Toda a configuração de máquina vive em **um arquivo não versionado**, lido pelos três caminhos
de build (`build.cmd`, `build.ps1` e `build_and_publish.py`). Não se edita código para trocar
de máquina:

```powershell
cd "C:\Users\Eduardo Ludgero\FlowLAB OS Configs\FlowLAB-OS\FlowAPP_Hub"
Copy-Item env.local.example.cmd env.local.cmd   # só na primeira vez, em cada máquina
notepad env.local.cmd                           # ajuste os caminhos
```

O arquivo usa sintaxe de `cmd` (`set "NOME=VALOR"`), e é por isso que serve aos três:

| Variável | Para que serve | Valor nesta máquina |
|---|---|---|
| `IDF_PATH` | pasta do esp-idf (tem `export.bat`) | `C:\esp\v6.1.1\esp-idf` |
| `IDF_PROFILE` | perfil PowerShell do IDF | `C:\Espressif\tools\Microsoft.v6.1.1.PowerShell_profile.ps1` |
| `IDF_TOOLS_PATH` | pasta que **contém** `tools/` e `dist/` | `C:\Espressif` |
| `IDF_PYTHON_ENV_PATH` | venv Python do IDF | `C:\Espressif\tools\python\v6.1.1\venv` |
| `ESP_ROM_ELF_DIR` | ROM ELFs | `C:\Espressif\tools\esp-rom-elfs\20260528` |
| `OPENOCD_SCRIPTS` | scripts do OpenOCD | `C:\Espressif\tools\openocd-esp32\...\scripts` |
| `HOST_GCC_BIN` | g++ **sem espaço** no caminho | `C:\Users\Public\mingw64\bin` |
| `FLOWLAB_FIRMWARE_PATH` | checkout do firmware (checagem de símbolos) | `C:\Users\Eduardo Ludgero\FlowLAB OS\Tactility` |
| `FLOWLAB_SDK_PATH` | SDK local, opcional | *(comentado)* |
| `TT_CDN` | base do catálogo, opcional | *(comentado)* |

Como descobrir cada valor na máquina nova:

```powershell
Get-ChildItem C:\Espressif\tools -Filter '*PowerShell_profile*'   # IDF_PROFILE
(Get-Command g++).Source                                          # HOST_GCC_BIN
Get-ChildItem C:\esp -Directory                                   # IDF_PATH (v6.1.x)
Get-ChildItem C:\Espressif                                       # IDF_TOOLS_PATH
Test-Path "D:\FlowLAB-OS\FlowLABKernel\source\module.cpp"         # FLOWLAB_FIRMWARE_PATH
```

Sem o `env.local.cmd`, os scripts usam os padrões da máquina original e **avisam** no console.
Funciona aqui, mas não em outra instalação.

> `IDF_TOOLS_PATH` é a pasta que **contém** `tools/` e `dist/` (ou seja, `C:\Espressif`), não
> `C:\Espressif\tools`. Errado, toda ferramenta aparece como "not installed".

> O arquivo é `cmd`, então: **mantenha ASCII** e **não use `)` nos comentários** quando o
> conteúdo for chamado dentro de um bloco `( ... )` — o parêntese fecha o bloco e o cmd passa a
> executar o resto do arquivo como comando.

### 4.2 `build.ps1` e ativação do IDF

O `build.ps1` ativa o IDF quando `idf.py` **não responde** — não basta o `IDF_PATH` existir, ele
já vem do `env.local.cmd` e o `PATH` continuaria sem as ferramentas. Se aparecer
`'idf.py' não é reconhecido`, a ativação foi pulada por engano.

### 4.3 Caminho do projeto

Evite espaço no caminho do repositório. O ESP-IDF lida com isso por 8.3, mas MinGW e alguns
`-L` crus não. Se der para escolher, clone em `C:\FlowLAB-OS`.

### 4.4 SDK do app

Duas opções:

- **Padrão**: `~/.flowlab/sdk/<versão>/...`, baixado do CDN na primeira execução
  (~167 MB, uma vez por versão).
- **Local/offline**: aponte `FLOWLAB_SDK_PATH` para uma árvore com o mesmo layout:

```powershell
$env:FLOWLAB_SDK_PATH = "C:\...\FlowLAB-OS\_sdk"
# precisa existir: _sdk\sdk\0.8.0-dev\tools\  e  _sdk\sdk\0.8.0-dev\platform-esp32p4\FlowLABSDK\
```

O `_sdk/` pode ser montado a partir dos zips do próprio catálogo:

```powershell
Expand-Archive hub\sdk\0.8.0-dev\tools-*.zip          "$sdk\tools"
Expand-Archive hub\sdk\0.8.0-dev\FlowLABSDK-esp32p4.zip "$sdk\platform-esp32p4"
```

### 4.5 Verificação final do ambiente

```powershell
& "C:\Users\Eduardo Ludgero\FlowLAB OS Configs\FlowLAB-OS\FlowAPP_Hub\build.cmd" Calculator esp32p4
```

Compilou → ambiente novo está pronto. Falhou em `Activating ESP-IDF` → §4.1/§4.2.
Falhou no link → §8.

---

## 5. Ciclo completo de uma alteração

```powershell
cd "C:\Users\Eduardo Ludgero\FlowLAB OS Configs\FlowLAB-OS"

# 1. sobe a versão (o hub compara este número; sem bump o aparelho não vê novidade)
#    edite Apps\<App>\manifest.properties: version.name e version.code

# 2. compila, confere símbolos e publica no catálogo
python build_and_publish.py publish <App> esp32p4

# 3. commita (o catálogo é lido do GitHub; sem push o aparelho continua no antigo)
git add -A
git commit -m "<app>: <o que mudou> (v<code>)"
git push
```

No aparelho: **FlowAPP Hub → refresh** (reabrir a tela não baixa o catálogo de novo).

### Regra do `version.code`

- É inteiro e **precisa ser maior** que o publicado.
- `version.name` é só rótulo na interface; pode ser `0.34.0` com `code=37`.
- O `.app` carrega uma **cópia do manifesto**: mudou o manifesto, recompila antes de publicar.

### Regra do `target.platforms`

Liste **só o que o pacote contém**. Compilando `-a esp32p4`, o pacote tem apenas
`bin/esp32p4/` — declarar `esp32s3` ou `all` faz o hub oferecer um pacote quebrado para outra
placa. Evite também valor inválido (`esp32s31` já apareceu em três manifests).

---

## 6. O que o hub lê do catálogo

Pasta `hub/apps/<sdk>/`, onde `<sdk>` é o `target.sdk` **sem** o sufixo `-dev` (`0.8.0-dev` → `0.8.0`).

| Arquivo | Papel |
|---|---|
| `list-<arch>-1.json` | lista da arquitetura (até 20 apps; depois `-2.json`) |
| `<id>.json` | detalhes: versão, plataformas, nome do arquivo |
| `<id>-<code>.app` | o pacote |
| `<id>-<code>-icon.svg` / `-icon-mono.svg` | ícones, com a versão no nome (cache) |

O `populate` escreve os quatro. Não edite à mão: ele lê tudo do `manifest.properties`.

---

## 7. Validação — antes e depois de publicar

| # | O que | Comando |
|---|---|---|
| 1 | Símbolos exportados | `python build_and_publish.py check <App>` |
| 2 | ISA sem bitmanip | `pwsh -File FlowAPP_Hub\Scripts\check-elf-isa.ps1 -Elf <elf>` |
| 3 | `cflags` sem `b` em `-march` | `Get-Content Apps\<App>\build\cmake-build-esp32p4\toolchain\cflags` |
| 4 | Pacote no catálogo | `Get-ChildItem hub\apps\0.8.0 -Filter '<id>-*'` |
| 5 | JSON bate com o manifesto | `Get-Content hub\apps\0.8.0\<id>.json` |
| 6 | Aparelho | `apphub refresh` e `apphub info <id>` |

Esperado no item 2: `bitmanip (Zba) words : 0`. Se vier `> 0`, o app reinicia na placa com
*Illegal instruction* ao executar aquele trecho.

Esperado no item 1: `Missing : 0`. Se faltar símbolo, o app **não carrega** e o sintoma no
aparelho é `ELF: Can't find common <símbolo>` seguido de `Failed to load app: resource`.

---

## 8. Erros conhecidos

| Sintoma | Causa | Correção |
|---|---|---|
| `FLOWLAB_SDK_PATH environment variable is not set` | `tt.py` sem SDK | setar `FLOWLAB_SDK_PATH`, ou rodar um build (na primeira vez o SDK é baixado sozinho para `~/.flowlab`); `python tt.py update-sdk` reinstala a versão instalada |
| `CMake Error ... Invalid character escape '\U'` / `Argument not separated from preceding token` | caminho absoluto do SDK dentro de `INCLUDE_DIRS` | tirar o caminho do `INCLUDE_DIRS`: módulo em `Modules/` já vem por `REQUIRES`; o que está em `Libraries/` vai por `target_include_directories(... "${...}")` |
| `Failed to resolve component 'minmea'` | `Libraries/` **não** é diretório de componente | usar `target_include_directories`, não `REQUIRES` |
| `ninja: error: failed recompaction: Permission denied` | build interrompido deixou estado inconsistente | `Remove-Item Apps\<App>\build -Recurse -Force` e recompilar |
| `ELF: Can't find common <símbolo>` no aparelho | app usa API não exportada pelo firmware | `python build_and_publish.py check <App>`; corrigir o app para usar só API exportada (ou exportar no firmware) |
| app reinicia com *Illegal instruction* | bitmanip (placa rev < 3) | conferir item 2/3 de §7; o `publish` já aplica `CONFIG_ESP32P4_SELECTS_REV_LESS_V3` no sdkconfig do SDK |
| `... .ps1 não está assinado digitalmente` | execution policy | `pwsh -ExecutionPolicy Bypass -File ...` (no `pwsh`, não no `powershell.exe`) |
| app não aparece no hub | catálogo em cache no aparelho, ou `version.code` não subiu | `apphub refresh`, `apphub info <id>`; conferir `version.code` e o `file` do JSON |
| `Activating ESP-IDF` falha / tools "not installed" | `IDF_TOOLS_PATH` errado | deve ser `C:\Espressif` (contém `tools/`), não `C:\Espressif\tools` |
| `[build.cmd] env.local.cmd nao encontrado` | arquivo de configuração ausente | copiar `env.local.example.cmd` para `env.local.cmd` e ajustar |
| `'idf.py' não é reconhecido` no `build.ps1` | ativação do IDF pulada | o script ativa quando `idf.py` não responde; se persistir, conferir `IDF_PROFILE` no `env.local.cmd` |
| `tt: using SDK --help` ou versão estranha de SDK | `tt.py sdk <valor>` grava a versão em `.flowlab\sdk_version` | apagar `FlowAPP_Hub\.flowlab\sdk_version` (a versão volta a vir do `manifest.properties`) |
| build ok mas `populate` não acha o `.app` | build de outra arch, ou build não rodou | o pacote fica em `Apps\<App>\build\flowlab.<app>.app`; conferir |

---

## 9. Checklist de máquina nova

1. ESP-IDF 6.1.x instalado; `export.bat` funciona.
2. MinGW g++ em caminho **sem espaço** (`g++ --version` responde).
3. Python no `PATH` (`python --version`).
4. `Copy-Item FlowAPP_Hub\env.local.example.cmd FlowAPP_Hub\env.local.cmd` e ajustar os caminhos (§4.1).
5. `cd FlowAPP_Hub; .\build.cmd Calculator esp32p4` → `✅ Building package`.
6. `python build_and_publish.py check Calculator` → `Missing : 0`.
7. `pwsh -File FlowAPP_Hub\Scripts\check-elf-isa.ps1 -Elf <elf>` → `bitmanip (Zba) words : 0`.
8. Primeira publicação: `python build_and_publish.py publish Calculator esp32p4` e conferir o JSON no catálogo.

---

## 10. Variáveis de ambiente úteis

| Variável | Para que serve |
|---|---|
| `FLOWLAB_SDK_PATH` | usa um SDK local em vez de `~/.flowlab` |
| `FLOWLAB_FIRMWARE_PATH` | aponta o checkout do firmware para a checagem de símbolos |
| `TT_CDN` | troca a base do catálogo (padrão: `raw.githubusercontent.com/.../main/hub`) |
| `IDF_CCACHE_ENABLE` | liga/desliga ccache no build |

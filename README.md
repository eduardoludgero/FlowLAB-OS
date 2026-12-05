<h1 align="center">FlowLAB-OS</h1>

<p align="center">
  <b>Aplicativos como pacotes. O sistema como plataforma.</b><br>
  Ecossistema de software para o <b>ESP32-P4</b>: kernel modular, apps em ELF instalados em runtime<br>
  e um catálogo OTA servido diretamente pelo GitHub.
</p>

<p align="center">
  <img alt="Plataforma" src="https://img.shields.io/badge/platform-ESP32--P4-E7352C?style=flat-square">
  <img alt="UI" src="https://img.shields.io/badge/UI-LVGL%209.6-6C3FC5?style=flat-square">
  <img alt="SDK" src="https://img.shields.io/badge/SDK-0.8.0--dev-F59E0B?style=flat-square">
  <a href="FlowAPP_Hub/LICENSE.md"><img alt="Licença" src="https://img.shields.io/badge/license-GPL--3.0-2EA043?style=flat-square"></a>
  <img alt="Status" src="https://img.shields.io/badge/status-em%20desenvolvimento-FBBF24?style=flat-square">
</p>

> **FlowLAB-OS** é o ecossistema de software do dispositivo **Guition JC8012P4A1C** (ESP32-P4). O aparelho roda um firmware baseado em ESP-IDF e FreeRTOS com interface em **LVGL 9.6**, e cada aplicativo é um pacote independente — instalado e atualizado **sem regravar o firmware**.

Este repositório é o lado de aplicações do projeto: o **FlowAPP Hub** (código-fonte, bibliotecas e toolchain), o **catálogo OTA** consumido pelo aparelho, os **esquemáticos da placa** e a **documentação de engenharia de software** produzida sobre o código real.

---

## Visão geral

Em um firmware monolítico, cada app novo exige um novo flash. Aqui o firmware é a **plataforma**, e os apps são entregues como pacotes — o que permite iterar um app sem tocar no kernel e manter o aparelho atualizado pelo catálogo.

- **Apps são pacotes independentes.** Cada app é um `.app` (ELF) com manifesto, ícones e traduções, carregado pelo `elf_loader` e executado como uma task própria.
- **Atualização sem reflash.** O FlowAPP Hub consulta o catálogo, compara o `version.code` e instala a versão nova; o firmware só muda quando necessário.
- **Catálogo versionado no Git.** `hub/apps/<sdk>/` guarda os `.app`, ícones e JSONs lidos pelo aparelho via HTTPS.
- **Kernel modular.** Um app pode trazer um módulo de kernel que expõe hardware ou serviços a outros apps — é assim que funcionam o WebServer, o Screensaver e o painel SPI ILI9341.
- **Interface e i18n padronizadas.** LVGL 9.6 com `window_manager`, toolbar, abas, cards e navegação por teclado; textos via gettext em oito locales (`de-DE`, `es-ES`, `fr-FR`, `ja-JP`, `ko-KR`, `pt-BR`, `zh-CN`, `zh-TW`).
- **Um único esqueleto de app.** CMake + `manifest.properties` + `main/Source`; o SDK e o `tt.py` cuidam do resto.
- **Documentação de engenharia.** Doze documentos sobre build, estruturas de dados, LVGL, protocolos, i18n, ciclo de vida, drivers e catálogo de apps.

## Arquitetura

```mermaid
flowchart LR
    subgraph REPO["Repositório"]
        direction TB
        SRC["Apps/<br/>código + manifesto"] --> TOOL["tt.py + ESP-IDF 6.1<br/>compilação"]
        TOOL --> CAT["hub/<br/>catálogo OTA"]
    end

    subgraph DEV["Dispositivo (ESP32-P4)"]
        direction TB
        KERNEL["Kernel<br/>FreeRTOS + LVGL 9.6"]
        HUB["FlowAPP Hub"]
        APP["App (.app / ELF)"]
        KERNEL --> HUB
        HUB -->|instala e atualiza| APP
        APP -->|consome APIs| KERNEL
    end

    CAT -->|HTTPS| HUB
```

**Kernel e drivers.** Baseado em **ESP-IDF 6.1.x** e FreeRTOS. Periféricos são `Device`s em uma árvore de dispositivos, acessados por APIs de driver — GPIO, I2C, SPI, UART, display, touch e áudio. Módulos de kernel podem ser carregados junto de um pacote.

**Runtime de apps.** Cada app é um ELF carregado em runtime, com task, pilha e ciclo de vida próprios. O padrão é sempre o mesmo (esqueleto simplificado):

```c
app_l10n_open("flowlab.<id>");
WindowId window = window_manager_create(...);   // ou _ext, com Context persistente

while (!should_close) {
    task_event_group_wait_any(&events, NULL, portMAX_DELAY);
    while (app_event_poll(&subscription, &event) == ERROR_NONE)
        if (event.type == APP_EVENT_CLOSE) should_close = true;
}

window_manager_remove(window);
app_l10n_close();
```

**UI.** LVGL 9.6 por meio do `window_manager` e dos widgets do SDK: toolbar, abas, cards, navegação por grade e grupos de foco. Para gráficos e animações de alto desempenho, os apps podem desenhar fora do LVGL com a biblioteca **Gfx**.

**Distribuição.** O FlowAPP Hub baixa o catálogo, instala e atualiza apps; o firmware tem seu próprio manifesto OTA em `hub/firmware/`.

**Toolchain.** O `tt.py` (v1.4.0) baixa ou usa o SDK `0.8.0-dev`, delega a compilação ao ESP-IDF e empacota o `.app`. O `build_and_publish.py` orquestra build, checagem de símbolos e publicação no catálogo.

> **Regra de ouro:** a thread da LVGL roda com pilha em PSRAM e **não pode** tocar flash, SPI ou Bluetooth. Widgets apenas enfileiram intenções (tara, salvar, calibrar); a app task — ou uma task dedicada — executa o trabalho. O mesmo vale para sensores: amostragem em task própria, snapshot protegido e redraw limitado.

### Padrões que se repetem

Os apps do hub compartilham soluções que a documentação detalha:

- **`Context` + `createWidgets`/`destroyWidgets`** — o estado sobrevive ao enterramento da janela; só os widgets são reconstruídos.
- **Ações deferidas** — widgets enfileiram um bit no `TaskEventGroup`; a app task executa o I/O.
- **Produtor/consumidor** — uma task lê o sensor e publica um snapshot; a UI consome sem travar.
- **Persistência atômica** — gravação em `.tmp` + rename, com recuperação na inicialização.
- **Lógica pura separada da UI** — algoritmos em C/C++ testáveis, sem dependência de LVGL.

## Hardware

| Item | Detalhe |
|---|---|
| Placa | Guition **JC8012P4A1C** |
| SoC principal | **ESP32-P4** (RISC-V), com PSRAM e aceleração 2D (PPA) |
| Conectividade | **ESP32-C6** como coprocessador Wi-Fi/BLE; ponte ESP-NOW atualizada pelo app `EspNowBridge` |
| Tela | display colorido com toque, interface em LVGL 9.6 |
| Áudio | codec de áudio onboard, usado por `Tone`, `Doom` e pela biblioteca `Bleep` |
| Expansão | porta Grove (I2C/UART/GPIO), cartão SD e USB |
| Esquemáticos | [JC8012P4A1.pdf](FlowDevices/JC8012P4A1C_I_W_Y/Schematic/JC8012P4A1.pdf) — fonte, LCD, ESP32-P4, conectores, ESP32-C6, USB e codec |

## Aplicativos

O hub reúne **32 apps**. Todos seguem o mesmo contrato de pacote; os apps com UI aparecem no launcher, e os headless (`Neatvi`, `Rcc700`, `Xcc700`) rodam pelo Terminal.

| App | Categoria | O que faz |
|---|---|---|
| [AirMouse](FlowAPP_Hub/Apps/AirMouse) | HID | Mouse Bluetooth LE controlado por inclinação |
| [Calculator](FlowAPP_Hub/Apps/Calculator) | Utilidade | Calculadora com teclado virtual e teclado físico |
| [Calendar](FlowAPP_Hub/Apps/Calendar) | Rede | Calendário CalDAV com visão mensal e agenda |
| [CelulaCarga](FlowAPP_Hub/Apps/CelulaCarga) | Medição | Ensaio de tração/compressão com modos aluno e professor, gráfico em tempo real e exportação CSV |
| [Clock](FlowAPP_Hub/Apps/Clock) | Utilidade | Relógio digital e analógico, 12/24 h e data do sistema |
| [Diceware](FlowAPP_Hub/Apps/Diceware) | Segurança | Gerador de frases-senha Diceware |
| [Doom](FlowAPP_Hub/Apps/Doom) | Jogo | Port do `doomgeneric` com render próprio e áudio FM |
| [EspNowBridge](FlowAPP_Hub/Apps/EspNowBridge) | Firmware | Atualiza o firmware do ESP32-C6 para habilitar ESP-NOW |
| [GfxBenchmark](FlowAPP_Hub/Apps/GfxBenchmark) | Gráficos | Benchmark das primitivas da biblioteca Gfx |
| [GPIO](FlowAPP_Hub/Apps/GPIO) | Hardware | Estado ao vivo dos pinos GPIO com timeline |
| [GpsViewer](FlowAPP_Hub/Apps/GpsViewer) | GNSS | Status GNSS completo com gravação de log NMEA |
| [HelloWorld](FlowAPP_Hub/Apps/HelloWorld) | Exemplo | App mínimo — ponto de partida para novos apps |
| [M5UnitTest](FlowAPP_Hub/Apps/M5UnitTest) | Hardware | Testes de unidades M5Stack via Grove (I2C/UART/GPIO) |
| [Maps](FlowAPP_Hub/Apps/Maps) | Navegação | Mapas vetoriais offline, rotas e GPX (requer 8 MB de PSRAM) |
| [MediaKeys](FlowAPP_Hub/Apps/MediaKeys) | HID | Controle de mídia BLE com seis botões |
| [MidiController](FlowAPP_Hub/Apps/MidiController) | Áudio | Controlador MIDI BLE/USB com 15 modos |
| [MystifyDemo](FlowAPP_Hub/Apps/MystifyDemo) | Gráficos | Animação Mystify a 60 fps desenhada com Gfx |
| [MystifySpiDemo](FlowAPP_Hub/Apps/MystifySpiDemo) | Hardware | Segunda tela ILI9341 via SPI, exposta como módulo de kernel |
| [Neatvi](FlowAPP_Hub/Apps/Neatvi) | Terminal | Editor `vi` headless para o Terminal |
| [Rcc700](FlowAPP_Hub/Apps/Rcc700) | Terminal | Compilador C self-hosted para RISC-V |
| [SatelliteTracker](FlowAPP_Hub/Apps/SatelliteTracker) | Navegação | Satélites ao vivo (SGP4) e previsão de passagens |
| [Screensaver](FlowAPP_Hub/Apps/Screensaver) | Sistema | Protetor de tela com quatro animações e controle de backlight |
| [SerialConsole](FlowAPP_Hub/Apps/SerialConsole) | Hardware | Terminal serial sobre UART |
| [Snake](FlowAPP_Hub/Apps/Snake) | Jogo | Jogo da cobra com lógica em C separada da UI |
| [TamaTac](FlowAPP_Hub/Apps/TamaTac) | Jogo | Bichinho virtual com cinco atributos e envelhecimento |
| [TodoList](FlowAPP_Hub/Apps/TodoList) | Utilidade | Lista de tarefas persistente com gravação atômica |
| [Tone](FlowAPP_Hub/Apps/Tone) | Áudio | Gerador de tons com cinco formas de onda |
| [TwoEleven](FlowAPP_Hub/Apps/TwoEleven) | Jogo | Jogo 2048 |
| [UnitLcdGfxDemo](FlowAPP_Hub/Apps/UnitLcdGfxDemo) | Hardware | LCD Unit M5Stack via I2C renderizado com Gfx |
| [Voidskim](FlowAPP_Hub/Apps/Voidskim) | Jogo | Corrida 3D com pistas e naves editáveis em texto |
| [WebServer](FlowAPP_Hub/Apps/WebServer) | Rede | Painel web para arquivos, apps e configuração de Wi-Fi |
| [Xcc700](FlowAPP_Hub/Apps/Xcc700) | Terminal | Compilador C self-hosted para Xtensa |

Alguns apps exigem hardware específico (`MidiController`, `MystifySpiDemo`) ou mais memória (`Maps`, 8 MB de PSRAM). O manifesto de cada app declara esses requisitos.

## Estrutura do repositório

```
FlowLAB-OS/
├── FlowAPP_Hub/
│   ├── Apps/                    # 32 apps independentes
│   ├── Libraries/               # Gfx, Bleep, SfxEngine, AppLocalisation, Input, M5UnitModules...
│   ├── Scripts/                 # check-elf-isa, check-app-symbols, ferramentas de sprites
│   ├── Documentation/           # publicação, troubleshooting de Windows, licenças
│   ├── FlowAPP_Publisher/       # submódulo do publisher oficial
│   ├── tt.py                    # driver de build (v1.4.0)
│   ├── build.cmd / build.ps1    # wrappers de build para Windows
│   └── env.local.example.cmd    # modelo de configuração por máquina
├── hub/
│   ├── apps/0.8.0/              # catálogo: .app, ícones e JSONs
│   ├── sdk/0.8.0-dev/           # SDK e tools disponíveis para download
│   └── firmware/                # manifesto OTA do firmware
├── FlowDevices/                 # esquemáticos da placa
├── EngSoftware_FlowLAB-Apps/    # documentação de engenharia (12 volumes)
├── build_and_publish.py         # build + checagem + publicação
└── _sdk/ · _backup/             # locais, não versionados
```

- `FlowAPP_Hub/tt.py` — baixa o SDK, chama `tools/app.py` e empacota o app. Os wrappers `build.cmd`, `build.ps1` e `tt` apenas preparam o ambiente.
- `build_and_publish.py` — executa **build → check → populate** em um comando.
- `hub/` — é o que o aparelho lê. Não edite o catálogo à mão: o `populate` o reescreve a partir dos manifestos.
- `FlowDevices/` — esquemáticos e pinagem da placa de referência.
- `EngSoftware_FlowLAB-Apps/` — a documentação de engenharia, com referências a arquivos e trechos de código reais.

## Como compilar

### Pré-requisitos

| Requisito | Versão | Observação |
|---|---|---|
| ESP-IDF | **6.1.x** | 6.0 e 5.5 não funcionam com o SDK `0.8.0-dev` |
| Python | 3.11+ | o venv do próprio IDF serve |
| MinGW g++ (Windows) | GCC recente | precisa estar em caminho **sem espaços** |
| Git | — | clone com submódulos |
| ccache | opcional | acelera rebuilds; já habilitado no SDK |

### Primeiro build

```powershell
git clone --recurse-submodules https://github.com/eduardoludgero/FlowLAB-OS.git
cd FlowLAB-OS

Copy-Item FlowAPP_Hub\env.local.example.cmd FlowAPP_Hub\env.local.cmd
notepad FlowAPP_Hub\env.local.cmd   # ajuste IDF_PATH, IDF_TOOLS_PATH, HOST_GCC_BIN...

python build_and_publish.py build Calculator esp32p4
```

Na primeira compilação, o SDK `0.8.0-dev` (~167 MB) é baixado para `~/.flowlab`. Para compilar offline, aponte `FLOWLAB_SDK_PATH` para uma cópia local — os pacotes estão em `hub/sdk/0.8.0-dev/`.

Os comandos acima são para Windows (PowerShell), o ambiente documentado. O `tt.py` é Python e o wrapper `tt` atende Linux/macOS.

### Publicar no catálogo

```powershell
# 1) Suba a versão em FlowAPP_Hub/Apps/<App>/manifest.properties
#    version.name = 0.34.0  ·  version.code = 37 (sempre maior que o publicado)

# 2) Compile, confira os símbolos e atualize o catálogo
python build_and_publish.py publish <App> esp32p4

# 3) Publique
git add -A
git commit -m "<app>: <o que mudou> (v<code>)"
git push
```

O `publish` executa três etapas:

1. **build** — ativa o ESP-IDF, chama `tt.py app build --path Apps\<App> -a esp32p4`;
2. **check** — confere se o app usa apenas símbolos que o firmware exporta;
3. **populate** — copia `.app` e ícones para `hub/apps/0.8.0/` e reescreve os JSONs.

Se a checagem de símbolos falhar, o catálogo **não** é atualizado. Sem `git push`, o aparelho continua na versão antiga. No dispositivo: **FlowAPP Hub → refresh** (ou `apphub refresh`).

### Validar antes de publicar

```powershell
python build_and_publish.py check <App> esp32p4
pwsh -File FlowAPP_Hub\Scripts\check-elf-isa.ps1 -Elf <caminho-do-elf>
```

Esperado: `Missing : 0` e `bitmanip (Zba) words : 0`. Instruções bitmanip fazem o app morrer com *Illegal instruction* nas placas P4 mais antigas.

Erros conhecidos — caminho com espaço, `FLOWLAB_SDK_PATH`, MinGW e cache do Ninja — estão no [runbook de build e publicação](EngSoftware_FlowLAB-Apps/12_build_e_publicacao.md).

## Criando um app

Todo app nasce de uma cópia do `HelloWorld`:

```powershell
Copy-Item -Recurse FlowAPP_Hub\Apps\HelloWorld FlowAPP_Hub\Apps\MeuApp
```

```
Apps/MeuApp/
├── CMakeLists.txt          # tactility_project_pre/project/post
├── manifest.properties     # id, versão, plataforma e binário
├── icon.svg                # 96×96, colorido
├── icon_mono.svg           # 24×24, preto
├── translations/           # 8 arquivos .po
└── main/
    ├── CMakeLists.txt
    └── Source/main.c          # ou .cpp, para apps em C++
```

Regras que evitam dor de cabeça:

- `target.platforms=esp32p4` — declare só a plataforma que o pacote contém.
- `version.code` é inteiro e monotônico; é ele que dispara a atualização.
- `project(<binário>)` e `app.0.binary` precisam bater.
- Não versione `build/` nem `sdkconfig`.
- Não coloque caminhos absolutos do SDK em `INCLUDE_DIRS`; use `REQUIRES` — o erro `Invalid character escape '\U'` vem daí.
- Para UI, siga o ciclo de vida e o padrão `Context` + `createWidgets/destroyWidgets`; para I/O, use task dedicada e ações deferidas.

Passo a passo completo: [estrutura de pastas e build](EngSoftware_FlowLAB-Apps/01_estrutura_de_pastas_e_build.md) e [guia de desenvolvimento do CelulaCarga](EngSoftware_FlowLAB-Apps/11_guia_desenvolvimento_celulacarga.md).

## Documentação de engenharia

A pasta [`EngSoftware_FlowLAB-Apps/`](EngSoftware_FlowLAB-Apps/README.md) reúne doze documentos produzidos por um painel de dez especialistas em software embarcado, a partir do código-fonte real dos apps e das bibliotecas. É o melhor ponto de entrada para entender o ecossistema.

| # | Documento | Conteúdo |
|---|---|---|
| 01 | [Estrutura de pastas e build](EngSoftware_FlowLAB-Apps/01_estrutura_de_pastas_e_build.md) | Layout dos apps, CMake, manifestos, bibliotecas e scripts |
| 02 | [Estruturas de dados](EngSoftware_FlowLAB-Apps/02_estruturas_de_dados.md) | Contextos, modelos de domínio, buffers, enums e persistência |
| 03 | [LVGL e gerenciador de janelas](EngSoftware_FlowLAB-Apps/03_lvgl_e_gerenciador_de_janelas.md) | LVGL 9.6, widgets, layouts, eventos, grupos e foco |
| 04 | [Protocolos de comunicação](EngSoftware_FlowLAB-Apps/04_protocolos_de_comunicacao.md) | HTTP/HTTPS, UART, I2C, NMEA, ESP-NOW/OTA, MIDI e framing |
| 05 | [Interface do usuário](EngSoftware_FlowLAB-Apps/05_interface_do_usuario.md) | Toolbar, grades, abas, múltiplas telas e navegação |
| 06 | [Separação de código](EngSoftware_FlowLAB-Apps/06_separacao_de_codigo.md) | `.h/.cpp`, namespaces, `core/` vs `app/`, view por arquivo |
| 07 | [Localização (i18n)](EngSoftware_FlowLAB-Apps/07_localizacao_i18n.md) | `AppLocalisation`, `tr()`, arquivos `.po` e compilação |
| 08 | [Ciclo de vida e eventos](EngSoftware_FlowLAB-Apps/08_ciclo_de_vida_e_eventos.md) | `main()`, eventos, tasks, timers, concorrência e teardown |
| 09 | [Hardware, entrada e drivers](EngSoftware_FlowLAB-Apps/09_hardware_entrada_e_drivers.md) | GPIO, I2C, SPI, teclado, units M5 e padrões de driver |
| 10 | [Catálogo de aplicativos](EngSoftware_FlowLAB-Apps/10_catalogo_de_aplicativos.md) | Inventário dos apps e bibliotecas, com padrões de código |
| 11 | [Guia de desenvolvimento — CelulaCarga](EngSoftware_FlowLAB-Apps/11_guia_desenvolvimento_celulacarga.md) | Roteiro completo para construir o app de célula de carga |
| 12 | [Build e publicação](EngSoftware_FlowLAB-Apps/12_build_e_publicacao.md) | Runbook para compilar e publicar em outra máquina |

Para publicar de outra máquina, comece pelo runbook (12). Para criar um app de aquisição de dados, o guia do CelulaCarga (11) é o roteiro.

## Contribuindo

1. Faça um fork e crie uma branch para a sua mudança.
2. Mantenha o padrão de app: manifesto, ícones, traduções e `target.platforms` correto.
3. Rode o build e a checagem de símbolos antes de abrir o PR.
4. Descreva o app ou a mudança e a versão publicada.

## Licença

Os apps em `FlowAPP_Hub/Apps/` são distribuídos sob **GPL-3.0**, exceto quando o próprio app traz um `LICENSE` — o `Doom`, por exemplo, é GPL-2.0. As bibliotecas em `Libraries/` têm licenças próprias.

O SDK do FlowLAB **não** é GPL e permite aplicações de código fechado. Veja [FlowAPP_Hub/LICENSE.md](FlowAPP_Hub/LICENSE.md) e as [licenças dos apps](FlowAPP_Hub/Documentation/license-apps.md).

## Créditos

O FlowLAB-OS é um fork/rebrand do framework **FlowLAB**, construído sobre o **Tactility** e o **ESP-IDF**. Obrigado aos projetos que tornam o ecossistema possível:

- [LVGL](https://lvgl.io/) — interface gráfica
- [ESP-IDF](https://github.com/espressif/esp-idf) — framework e toolchain
- [Tactility](https://github.com/TactilityProject) — base do kernel e do publisher
- [M5Stack](https://github.com/m5stack) — units e referências de hardware
- `doomgeneric`, `Jet`, `neatvi`, `rcc700`/`xcc700`, `SGP4`, `minmea` — apps e bibliotecas de terceiros
- [OpenFreeMap](https://openfreemap.org/) e OpenStreetMap — dados do app Maps

Feito para o **Guition JC8012P4A1C**.

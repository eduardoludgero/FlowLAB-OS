# CelulaCarga

App da célula de carga do FlowLAB OS. Estado atual (em desenvolvimento):

- **Modo aluno**: pede o e-mail do aluno e depois abre a seleção de ensaio; o CSV herda o e-mail (sem `@`).
- **Modo professor**: controle total, sem e-mail; o CSV é nomeado `professor_<data>`.
- **Seleção de ensaio**: "Ensaio de Tração" e "Ensaio de Compressão".
- **Gráfico** Força (N) × Deformação (mm) desenhado com a lib `gfx` (fora do LVGL), atualizado a ~30 FPS.
- **Leitura do ADS1261 simulada** (pinos SPI reservados em `SensorAds1261.h`; driver real virá depois).
- **Combobox** com as taxas de aquisição do ADS (1–5000 S/s) e **gravação CSV** (`;`) iniciada pelo botão "Iniciar ensaio...".

## Estrutura

```
CelulaCarga/
├── CMakeLists.txt          # projeto IDF: tactility_project_pre/project/post(celulacarga)
├── manifest.properties     # metadados do pacote (id flowlab.celulacarga, versão, plataformas)
├── icon.svg                # ícone colorido
├── icon_mono.svg           # ícone monocromático
├── translations/           # 8 idiomas: de-DE, es-ES, fr-FR, ja-JP, ko-KR, pt-BR, zh-CN, zh-TW
└── main/
    ├── CMakeLists.txt      # fontes + Gfx + AppLocalisation; REQUIRES lvgl/localisation/graphics/esp_driver_ppa
    └── Source/
        ├── main.cpp        # ciclo de vida do app (loop de eventos + diretório de dados)
        ├── Types.h         # APP_ID, enums (modo/ensaio/tela), Sample, escalas
        ├── AppContext.h    # estado do app (Context) — tudo roda na thread LVGL
        ├── SensorAds1261.h/.cpp  # ADS1261 simulado + pinos SPI + taxas 1–5000 S/s
        ├── Plot.h/.cpp     # gráfico leve (lib gfx) Força×Deformação, bins de força
        ├── CsvWriter.h/.cpp # CSV ";" escrito na file_ops_task (nunca na thread LVGL)
        └── Ui.h/.cpp       # telas, navegação e timer de ~30 FPS
```

Segue o template `gui` do SDK (`~/.flowlab/sdk/0.8.0-dev/tools/NewProject/gui`), com as convenções deste
repositório: manifesto v0.3 (`app.0.*`), ícones, `tr()` para os textos e build por `build.cmd`.

O app é **multilíngue**: os textos usam `tr()` com **msgid em inglês**, e cada `translations/<locale>.po` traz a
tradução. O `tt app build` compila os `.po` para `assets/lang/<locale>.tlc`, e o `AppLocalisation` abre o catálogo
do idioma do sistema — sem `.po` para o idioma, o texto cai no msgid em inglês. Para um idioma novo, copie um
`.po` existente e traduza os `msgstr`.

## Build

```powershell
cd "C:\Users\Eduardo Ludgero\FlowLAB OS Configs\FlowLAB-OS\FlowAPP_Hub"
build.cmd CelulaCarga esp32p4
```

Pacote gerado em `Apps/CelulaCarga/build/flowlab.celulacarga.app`.

Antes de publicar, conferir a ISA (a placa é P4 eco2, rev < 3):

```powershell
Get-Content Apps\CelulaCarga\build\cmake-build-esp32p4\toolchain\cflags   # sem o "b" em rv32imafc
powershell -File Scripts\check-elf-isa.ps1 -Elf Apps\CelulaCarga\build\cmake-build-esp32p4\celulacarga.app.elf
```

## Versão

Regra combinada: **cada compilação bem-sucedida sobe a numeração** (`version.name` e `version.code`), então o
manifesto já fica preparado para o próximo build. Mudanças significativas podem pular mais de um número.

| build | version.name | version.code |
|---|---|---|
| 1ª (feita) | 0.01 | 1 |
| próxima | 0.02 | 2 |

## Publicação no FlowApp Hub

A instalação é sempre pelo **FlowApp Hub** (não por USB). Para publicar, seguir
[publish-app.md](../../Documentation/publish-app.md): copiar o `.app` como
`hub/apps/0.8.0/flowlab.celulacarga-<code>.app`, os dois ícones renomeados com a versão, criar o
`flowlab.celulacarga.json` e acrescentar a entrada em `list-esp32p4-1.json`.

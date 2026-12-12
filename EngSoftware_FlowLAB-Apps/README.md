# Engenharia de Software — Apps do FlowLAB-OS

Documentação produzida por um **painel de 10 especialistas em programação para sistemas
embarcados** (ESP32-P4 · FreeRTOS · LVGL · framework FlowLAB), com o objetivo de
analisar detalhadamente o ecossistema de aplicativos do **FlowLAB-OS** e fornecer as bases para a
criação do app **CelulaCarga** (célula de carga / balança).

> **Escopo**: a pasta `FlowAPP_Hub/Apps/CelulaCarga` **não** foi analisada (código), apenas citada
> como alvo. Todo o conteúdo foi levantado a partir do **código-fonte real** dos outros 30 apps e
> das bibliotecas em `FlowAPP_Hub/Libraries`.

> **Nota de atualização (pós-análise).** Este material é um *snapshot* da análise feita sobre os
> **30 apps do escopo original** (excluindo o CelulaCarga). Depois dela, **AirMouse, Diceware,
> M5UnitTest, MediaKeys, MidiController, MystifyDemo, MystifySpiDemo, TamaTac, Tone, TwoEleven e
> UnitLcdGfxDemo** foram removidos do hub. Suas seções, tabelas e exemplos foram **mantidos de
> propósito** como referência para implementações futuras. O hub atual tem **20 apps**; as menções
> a “30 apps” neste material referem-se ao escopo original da análise.

## Índice

| # | Documento | Especialista | O que cobre |
|---|---|---|---|
| 01 | [estrutura_de_pastas_e_build](01_estrutura_de_pastas_e_build.md) | Arquitetura de pastas e build | layout de cada app, CMakeLists, `manifest.properties`, bibliotecas, scripts `tt`/`build`, publicação |
| 02 | [estruturas_de_dados](02_estruturas_de_dados.md) | Estruturas de dados | structs de contexto, modelos de domínio, STL, buffers, enums, máquinas de estado, persistência |
| 03 | [lvgl_e_gerenciador_de_janelas](03_lvgl_e_gerenciador_de_janelas.md) | LVGL | LVGL 9.6, `window_manager`, widgets, layouts flex, eventos, grupos/foco |
| 04 | [protocolos_de_comunicacao](04_protocolos_de_comunicacao.md) | Protocolos de comunicação | HTTP/HTTPS, UART, I2C, NMEA/GPS, ESP-NOW/OTA, MIDI, parsing e framing |
| 05 | [interface_do_usuario](05_interface_do_usuario.md) | Interface do usuário | toolbar, grades de botões, abas, múltiplas telas, navegação e foco |
| 06 | [separacao_de_codigo](06_separacao_de_codigo.md) | Separação de código | `.h/.cpp`, namespaces, `static`, view por arquivo, `core/` vs `app/` |
| 07 | [localizacao_i18n](07_localizacao_i18n.md) | Localização (i18n) | AppLocalisation, `tr()`, arquivos `.po`, compilação de traduções |
| 08 | [ciclo_de_vida_e_eventos](08_ciclo_de_vida_e_eventos.md) | Ciclo de vida e eventos | `main()`, eventos do app, tasks/timers, concorrência e teardown |
| 09 | [hardware_entrada_e_drivers](09_hardware_entrada_e_drivers.md) | Hardware e drivers | GPIO, I2C, SPI, teclado, M5 units, padrões de driver |
| 10 | [catalogo_de_aplicativos](10_catalogo_de_aplicativos.md) | Catálogo de apps | inventário dos 30 apps + bibliotecas, com relevância para o CelulaCarga |
| 11 | [guia_desenvolvimento_celulacarga](11_guia_desenvolvimento_celulacarga.md) | **Síntese (roteiro)** | passo a passo para construir o app CelulaCarga |
| 12 | [build_e_publicacao](12_build_e_publicacao.md) | **Runbook de build** | compilar e publicar em outra máquina: o que trocar, validações, erros conhecidos |

## Sistemas externos analisados

| OS / plataforma | Documento | O que cobre |
|---|---|---|
| **NucleoOS-P4** | [NucleoOS-P4/](NucleoOS-P4/README.md) | Análise dos 289 apps do repositório (excluindo jogos), licenças e o que é portável para o FlowLAB-OS |

## Visão geral em 30 segundos

- O FlowLAB-OS é um fork/rebrand do **FlowLAB**, rodando em **ESP32-P4** (placa Guition
  JC8012P4A1C). Cada app é um pacote independente com `CMakeLists.txt`, `manifest.properties`,
  ícones SVG e `translations/` em 8 idiomas.
- O ciclo de vida de todo app segue o mesmo padrão (`app_scheduler` → `app_l10n` → eventos →
  `window_manager_create` → laço de eventos → teardown), e a UI é construída com **LVGL 9.6**.
- O app-alvo **CelulaCarga** deve ser um leitor de **célula de carga** com **dois modos**
  (aluno/professor). O caminho recomendado é: esqueleto do `Calculator`, duas telas no padrão
  `AirMouse`, leitura do sensor (HX711 por GPIO bit-bang) numa **task dedicada**, filtro/média
  numa camada `core/` sem LVGL, e persistência via `Preferences`.

## Como usar esta documentação

1. Comece pelo [guia de desenvolvimento do CelulaCarga](11_guia_desenvolvimento_celulacarga.md).
2. Consulte o [catálogo de apps](10_catalogo_de_aplicativos.md) para escolher o app de referência
   mais próximo de cada necessidade.
3. Aprofunde cada tema nos documentos `01`–`09`, todos com referências a arquivos e trechos de
   código reais, e uma seção final de **recomendações específicas para o CelulaCarga**.
4. Para **compilar e publicar** — inclusive ao trocar de máquina — use o
   [runbook de build e publicação](12_build_e_publicacao.md).

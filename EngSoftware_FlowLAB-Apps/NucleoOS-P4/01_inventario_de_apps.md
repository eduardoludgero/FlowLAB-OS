# Inventário dos apps não-jogos do NucleoOS-P4

> Base: [apps/](https://github.com/indecenti/NucleoOS-P4/tree/main/apps) em 2026-12-12. 289 diretórios no total; jogos, emuladores, WADs e interactive fiction foram excluídos. Formato e licença vêm do `manifest.json` de cada app; o tamanho é o do `main.c`/`main.lua` quando disponível.

## Como ler a coluna “Reuso”

- **Lógica** — o código pode ser estudado/transliterado para C++ do FlowLAB, mantendo a licença.
- **Biblioteca** — o projeto upstream pode virar um componente nativo (ex.: `libqrencode`).
- **Ideia** — o código é PolyForm ou muito acoplado ao NucleoOS; reimplementar do zero.
- **Evitar** — custo, licença ou arquitetura tornam o port desaconselhável agora.

---

## 1. Rede, IoT e casa

| App | Formato | Licença | O que faz | Reuso |
|---|---|---|---|---|
| [Devices](https://github.com/indecenti/NucleoOS-P4/tree/main/apps/devices) | WASM (11,2 KB) | **MIT** | Shelly Gen1/Gen2, WLED e Tasmota por mDNS/HTTP; liga/desliga sem cloud | **Lógica** — protocolos e descoberta |
| [MQTT Explorer](https://github.com/indecenti/NucleoOS-P4/tree/main/apps/mqttx) | Lua (6,7 KB) | **MIT** | Tópicos MQTT, JSON formatado, histórico por tópico, publish | **Lógica** — árvore de tópicos e parser |
| [Casa](https://github.com/indecenti/NucleoOS-P4/tree/main/apps/casa) | WASM (51,5 KB) | **MIT** | Dashboard Home Assistant por ambiente; REST/WebSocket; whitelist de serviços | **Lógica** — modelo de entidades e chamadas |
| [Zigbee](https://github.com/indecenti/NucleoOS-P4/tree/main/apps/zigbee) | WASM (9,9 KB) | **MIT** | Zigbee2MQTT: dispositivos, tomadas, luzes e sensores | **Lógica** — mapeamento de tópicos |
| [openHASP](https://github.com/indecenti/NucleoOS-P4/tree/main/apps/openhasp) | WASM | **MIT** | Painel openHASP via JSONL/MQTT para Home Assistant | **Lógica** — protocolo JSONL/MQTT |
| [Aria](https://github.com/indecenti/NucleoOS-P4/tree/main/apps/aria) | Lua (7,3 KB) | **MIT** | Qualidade do ar: AQI, PM2.5, PM10, NO₂, O₃, UV e pólen (Open-Meteo/CAMS) | **Lógica** — endpoints e escala AQI |
| [Meteo](https://github.com/indecenti/NucleoOS-P4/tree/main/apps/meteo) | WASM (38,9 KB) | PolyForm | Previsão do tempo com Open-Meteo, geolocalização e gráficos | **Ideia** — reimplementar |
| [Net Test](https://github.com/indecenti/NucleoOS-P4/tree/main/apps/nettest) | WASM | PolyForm | Diagnóstico de rede | **Ideia** — reimplementar |

> **Observação:** `Devices` usa `nv_mdns_browse` + `nv_http_req`; `MQTT Explorer` usa `nv.mqtt`; `Casa` usa `nv.ha_req`/`nv.ha_ws`. No FlowLAB, os equivalentes são mDNS do ESP-IDF, `esp_http_client`, `esp-mqtt` e `esp_websocket_client` — todos componentes a adicionar.

---

## 2. Utilidades de bancada e escritório

| App | Formato | Licença | O que faz | Reuso |
|---|---|---|---|---|
| [Converter](https://github.com/indecenti/NucleoOS-P4/tree/main/apps/converter) | Lua (6,9 KB) | **MIT** | 12 grandezas com todas as unidades visíveis ao mesmo tempo | **Lógica** — tabelas e formatação |
| [Timer](https://github.com/indecenti/NucleoOS-P4/tree/main/apps/timer) | WASM (4,5 KB) | PolyForm | Cronômetro + contagem regressiva com beep | **Ideia** |
| [Desk Hub](https://github.com/indecenti/NucleoOS-P4/tree/main/apps/deskhub) | WASM | PolyForm | Pomodoro/desk hub | **Ideia** |
| [qrencode](https://github.com/indecenti/NucleoOS-P4/tree/main/apps/qrencode) | CLI/WASM | **LGPL-2.1+** | QR de texto/URL/Wi-Fi no terminal ou SVG | **Biblioteca** — `libqrencode` |
| [dateutils](https://github.com/indecenti/NucleoOS-P4/tree/main/apps/dateutils) | CLI/WASM | **BSD-3** | Aritmética de datas, dias úteis, formatos | **Biblioteca** |
| [units](https://github.com/indecenti/NucleoOS-P4/tree/main/apps/units) | CLI/WASM | **GPL-3.0+** | Conversão de unidades do GNU units | **Biblioteca** (se o app for GPL) |
| [bc](https://github.com/indecenti/NucleoOS-P4/tree/main/apps/bc) | CLI/WASM | **BSD-2** | Calculadora de precisão arbitrária | **Biblioteca** |
| [eigenmath](https://github.com/indecenti/NucleoOS-P4/tree/main/apps/eigenmath) | CLI/WASM | **BSD-2** | Matemática simbólica | **Biblioteca** |
| [cjson](https://github.com/indecenti/NucleoOS-P4/tree/main/apps/cjson) | CLI/WASM | **MIT** | Validar/formatar/minificar/consultar JSON | **Biblioteca** |
| [jq](https://github.com/indecenti/NucleoOS-P4/tree/main/apps/jq) | CLI/WASM | **MIT** | Processador JSON | **Biblioteca** |
| [figlet](https://github.com/indecenti/NucleoOS-P4/tree/main/apps/figlet) | CLI/WASM | **BSD-3** | Arte ASCII | **Biblioteca** (baixa prioridade) |
| [md](https://github.com/indecenti/NucleoOS-P4/tree/main/apps/md) | CLI/WASM | **MIT** | Markdown → HTML (CommonMark/GFM) | **Biblioteca** |
| [lowdown](https://github.com/indecenti/NucleoOS-P4/tree/main/apps/lowdown) | CLI/WASM | **ISC** | Markdown → terminal/HTML/man/LaTeX/ODT | **Biblioteca** |
| [html2text](https://github.com/indecenti/NucleoOS-P4/tree/main/apps/html2text) | CLI/WASM | **GPL-2.0+** | HTML → texto legível | **Biblioteca** |
| [pdfio](https://github.com/indecenti/NucleoOS-P4/tree/main/apps/pdfio) | CLI/WASM | **Apache-2.0** | Extração/manipulação de PDF | **Biblioteca** (sem renderer) |
| [zip](https://github.com/indecenti/NucleoOS-P4/tree/main/apps/zip) | CLI/WASM | **MIT** | ZIP | **Biblioteca** |
| [zstd](https://github.com/indecenti/NucleoOS-P4/tree/main/apps/zstd) | CLI/WASM | **BSD-3** | Compressão Zstandard | **Biblioteca** |
| [sqlite3](https://github.com/indecenti/NucleoOS-P4/tree/main/apps/sqlite3) | CLI/WASM | **Domínio público** | Banco SQLite | **Biblioteca** |

---

## 3. Áudio e mídia

| App | Formato | Licença | O que faz | Reuso |
|---|---|---|---|---|
| [Synth](https://github.com/indecenti/NucleoOS-P4/tree/main/apps/synth) | WASM + AMY (4 MB) | **MIT** | Sintetizador polifônico com 128 patches Juno-106 + 128 DX7 | **Lógica/engine** — AMY |
| [Pianino](https://github.com/indecenti/NucleoOS-P4/tree/main/apps/pianino) | WASM (64 KB) | PolyForm | Piano simples multitoque | **Ideia** |

---

## 4. Leitura, escritório e conhecimento

| App | Formato | Licença | O que faz | Reuso |
|---|---|---|---|---|
| [Libri](https://github.com/indecenti/NucleoOS-P4/tree/main/apps/libri) | WASM (11 MB RAM) | PolyForm + libs BSD/MIT/zlib | Leitor EPUB/FB2/CBZ/TXT/HTML/Markdown | **Evitar** — engine própria, meses |
| [Biblioteca](https://github.com/indecenti/NucleoOS-P4/tree/main/apps/biblioteca) | WASM (12 MB RAM) | PolyForm + zstd/libwebp | Leitor de ZIM/Kiwix offline | **Evitar** — engine própria, meses |
| [WordGrinder](https://github.com/indecenti/NucleoOS-P4/tree/main/apps/wordgrinder) | TUI/WASM | **MIT** + BSD-2/Zlib/X11 | Processador de texto em terminal (ODT/MD/HTML) | **Evitar agora** — TUI/ncurses, grande |
| [sc-im](https://github.com/indecenti/NucleoOS-P4/tree/main/apps/sc-im) | TUI/WASM | **BSD-4-Clause** + X11/MIT/BSD-3 | Planilha de terminal (xlsx/ods/csv) | **Evitar** — licença incompatível com GPL-3.0 |

---

## 5. Runtimes e plataforma

| App | Formato | Licença | O que faz | Reuso |
|---|---|---|---|---|
| [Lua](https://github.com/indecenti/NucleoOS-P4/tree/main/apps/lua) | CLI/WASM | **MIT** | Lua 5.4 no terminal | **Plataforma** — só se houver shell |
| [Python](https://github.com/indecenti/NucleoOS-P4/tree/main/apps/python) | CLI/WASM | **MIT** | MicroPython no terminal | **Plataforma** — pesado |
| [JS](https://github.com/indecenti/NucleoOS-P4/tree/main/apps/js) | CLI/WASM | **MIT** | QuickJS-ng no terminal | **Plataforma** — pesado |
| [Berry](https://github.com/indecenti/NucleoOS-P4/tree/main/apps/berry) | CLI/WASM | **MIT** | Linguagem Berry para MCUs | **Plataforma** — baixa prioridade |
| [Lua App](https://github.com/indecenti/NucleoOS-P4/tree/main/apps/luaapp) | Engine | **MIT** | Engine dos apps Lua/LÖVE | **Plataforma** — não é app |
| [zim](https://github.com/indecenti/NucleoOS-P4/tree/main/apps/zim) | CLI/WASM | PolyForm | Leitor ZIM no terminal | **Evitar** — PolyForm + engine |

---

## 6. Jogos e conteúdo excluídos

Não entram no escopo, mas ficam registrados para não serem confundidos com utilitários:

- **Arduboy**: 83 apps `ab-*`.
- **Game Boy**: emulador `gameboy` + ~40 ROMs `gbh-*`/`gblibbet`/`gbtobu`.
- **LÖVE**: 16 apps `love-*`.
- **Doom/WADs**: `doom*`, `freedoom*`, `scummvm*`, `svm-*`, `plutonia2`, `rekkr`, `rowdyrudy2`, `sigil`, `scythe*`, `unholyrealms`, `zone300`, `d2*`, `dtwid*`, `darken2`, `bganymede`, `hr2`, `thousandlines*`, `tankrally`, `vsfly`, `vsng`, `vxgp`, `wedge`, `nova`, `lunar`, etc.
- **Interactive fiction**: 33 títulos `if-*` + `zork` + `glulxe`.
- **Outros jogos**: `chess`, `sudoku`, `tetronimo`, `puzzles`, `chip8`, `retrolove`, `sinseven`, `mementomori`, etc.

---

## 7. Dados dos candidatos principais

| App | ABI | RAM budget | Permissões | Tamanho do fonte |
|---|---:|---:|---|---:|
| Converter | 14 | 8 MB | `gfx`, `fs`, `log` | 6,9 KB (Lua) |
| Devices | 13 | 128 KB | `gfx`, `lan` | 11,2 KB (C) |
| MQTT Explorer | 14 | 8 MB | `gfx`, `fs`, `net`, `mqtt`, `log` | 6,7 KB (Lua) |
| Aria | 14 | 8 MB | `gfx`, `fs`, `net`, `log` | 7,3 KB (Lua) |
| Casa | 15 | 256 KB | `gfx`, `ha` | 51,5 KB (C) |
| Zigbee | 12 | 128 KB | `gfx`, `mqtt` | 9,9 KB (C) |
| Synth | 10 | 4 MB | `gfx`, `log` | WASM + AMY |
| Meteo | 7 | 512 KB | `gfx`, `net`, `ui`, `log` | 38,9 KB (C) |
| Timer | 4 | 256 KB | `gfx` | 4,5 KB (C) |
| qrencode | 8 | 4 MB | `home` | CLI (WASM) |

> Os “RAM budget” são limites do sandbox WASM do NucleoOS, não o consumo real. Servem como ordem de grandeza; o FlowLAB tem orçamento próprio de RAM interna/PSRAM.

---

## 8. Leitura recomendada

- [README desta pasta](README.md) — resumo e roadmap.
- [02_portabilidade_e_licencas.md](02_portabilidade_e_licencas.md) — mapeamento de APIs, licenças e checklist.
- [FlowLAB-OS — estrutura de pastas e build](../01_estrutura_de_pastas_e_build.md)
- [FlowLAB-OS — ciclo de vida e eventos](../08_ciclo_de_vida_e_eventos.md)
- [FlowLAB-OS — protocolos de comunicação](../04_protocolos_de_comunicacao.md)

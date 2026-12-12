# NucleoOS-P4 — análise de apps e portabilidade para o FlowLAB-OS

> **Data da análise:** 2026-12-12
> **Escopo:** apps do repositório [indecenti/NucleoOS-P4 · apps](https://github.com/indecenti/NucleoOS-P4/tree/main/apps), excluindo jogos, emuladores, WADs e interactive fiction.
> **Objetivo:** identificar o que pode ser reutilizado no FlowLAB-OS (ESP32-P4 · Guition JC8012P4A1C · LVGL 9.6 · ESP-IDF 6.1).
> **Natureza:** análise estática de manifests, código-fonte e documentação; nenhum app foi compilado ou executado no FlowLAB.

---

## 1. Resumo executivo

O catálogo do NucleoOS-P4 tem **289 diretórios de apps** no repositório (o store anuncia 400+ pacotes, incluindo ROMs, WADs e conteúdo). A grande maioria é jogo ou emulador: 83 apps Arduboy, ~40 Game Boy, 16 LÖVE, 8 aventuras ScummVM, 33 títulos de interactive fiction e dezenas de WADs de Doom. **Os utilitários reais são cerca de 35.**

**Nenhum app roda direto no FlowLAB-OS.** São pacotes WASM (ABI 2–18), apps Lua/LPK ou programas de console/TTY, escritos para outra placa e outro sistema:

| Dimensão | NucleoOS-P4 | FlowLAB-OS |
|---|---|---|
| Placa | Guition **JC1060P470C** (7", 1024×600, JD9165, GT911) | Guition **JC8012P4A1C** (10.1", 800×1280, JD9365, GSL3680) |
| Runtime de app | WASM (WAMR), Lua App, console/TTY | ELF nativo carregado pelo `elf_loader` |
| UI | `nv_gfx_*` / `ui.*` em modo imediato | LVGL 9.6 + `window_manager` |
| Base | ESP-IDF **5.5.2** | ESP-IDF **6.1.x** |
| Licença do sistema | PolyForm Noncommercial 1.0.0 | Apps GPL-3.0 (com exceções pontuais) |
| Board JC8012P4A1 | **não suportada** pelo NucleoOS | alvo principal |

O que se aproveita é **lógica, protocolo, tabelas, endpoints e ideias de UX**. A UI precisa ser reescrita em LVGL e o código só pode ser copiado quando a licença permite (ver [02_portabilidade_e_licencas.md](02_portabilidade_e_licencas.md)).

### Melhores candidatos imediatos

1. **Converter** (MIT) — conversor de 12 grandezas; lógica Lua pequena e sem rede.
2. **Timer / Desk Hub** (PolyForm; reimplementar) — cronômetro, contagem regressiva e Pomodoro.
3. **Devices** (MIT) — descoberta e controle de Shelly, WLED e Tasmota por mDNS/HTTP.
4. **MQTT Explorer** (MIT) — tópicos, JSON e publish; base para sensores/atuadores.
5. **Aria** (MIT) — qualidade do ar via Open-Meteo/CAMS.
6. **QR code** (`libqrencode`, LGPL) — biblioteca para QR de Wi-Fi/URL.

### Fase 2

- **Meteo** (PolyForm; reimplementar com Open-Meteo).
- **Casa** (MIT) — dashboard Home Assistant.
- **Zigbee** (MIT) — Zigbee2MQTT sobre MQTT, depois do MQTT Explorer.
- **Synth** (MIT) — engine AMY; projeto de áudio maior.

### O que não compensa agora

- **Office/ebook/library**: `sc-im`, `WordGrinder`, `Libri`, `Biblioteca` — TUI/ncurses, engines próprios, 11–12 MB de RAM, licenças problemáticas (BSD-4-Clause ou PolyForm).
- **Runtimes completos** (Python, JS, Lua): são plataforma, não app; aumentam muito o escopo e a superfície de segurança.
- **Jogos, emuladores, WADs e interactive fiction**: fora do escopo por decisão do usuário.

---

## 2. Por que não dá para instalar direto

1. **ABI diferente.** Os apps WASM do NucleoOS usam a ABI própria (`abi` 2–18) e o SDK `nucleo_sdk.h` (`nv_gfx_*`, `nv_http_req`, `nv_mdns_browse`, `nv.mqtt`, `nv.ha_req`). O FlowLAB não tem runtime WASM nem essa ABI.
2. **UI diferente.** O NucleoOS desenha em modo imediato num canvas fixo de 1024×600. O FlowLAB usa widgets LVGL, `window_manager`, grupos de foco e layouts responsivos em 800×1280.
3. **Placa diferente.** O próprio README do NucleoOS marca a **JC8012P4A1 como não suportada**. Display, touch, pinos e orientação mudam.
4. **IDF diferente.** NucleoOS em 5.5.2; FlowLAB em 6.1.x. Ports de terceiros podem exigir ajustes de API.
5. **Licença.** O código do NucleoOS é PolyForm Noncommercial; os apps do FlowLAB são GPL-3.0. Copiar código PolyForm para dentro de um app GPL não é permitido.

---

## 3. Top candidatos

| App | O que faz | Formato | Licença | O que aproveitar | Esforço |
|---|---|---|---|---|---|
| [Converter](https://github.com/indecenti/NucleoOS-P4/tree/main/apps/converter) | 12 grandezas: comprimento, massa, temperatura, volume, área, velocidade, pressão, energia, dados, tempo, ângulo e consumo | Lua (6,9 KB) | **MIT** | Tabelas de fatores, conversões não lineares (temperatura/consumo) e formatação | **Baixo** (1–2 dias) |
| [Timer](https://github.com/indecenti/NucleoOS-P4/tree/main/apps/timer) / [Desk Hub](https://github.com/indecenti/NucleoOS-P4/tree/main/apps/deskhub) | Cronômetro, contagem regressiva e Pomodoro | WASM (4,5 KB / 262 KB RAM) | PolyForm | Apenas a ideia/UX; reimplementar com `lv_timer`/`esp_timer` | **Baixo** (1 dia) |
| [Devices](https://github.com/indecenti/NucleoOS-P4/tree/main/apps/devices) | Shelly Gen1/Gen2, WLED e Tasmota por mDNS/HTTP, sem cloud | WASM (11,2 KB) | **MIT** | Protocolos, descoberta `_shelly._tcp`/`_wled._tcp`/`_http._tcp` e toggles | **Médio** (~1 semana) |
| [MQTT Explorer](https://github.com/indecenti/NucleoOS-P4/tree/main/apps/mqttx) | Tópicos MQTT, payload JSON formatado, histórico e publish | Lua (6,7 KB) | **MIT** | Modelo de árvore de tópicos, pretty-print e publish | **Médio** (~1 semana) |
| [Aria](https://github.com/indecenti/NucleoOS-P4/tree/main/apps/aria) | AQI europeu, PM2.5, PM10, NO₂, ozônio, UV e pólen (Open-Meteo/CAMS) | Lua (7,3 KB) | **MIT** | Endpoints, parsing e escala AQI | **Médio** (3–5 dias) |
| [Meteo](https://github.com/indecenti/NucleoOS-P4/tree/main/apps/meteo) | Previsão do tempo com Open-Meteo, geolocalização e gráficos | WASM (38,9 KB) | PolyForm | Apenas a ideia; reimplementar com Open-Meteo | **Médio** (3–5 dias) |
| [Casa](https://github.com/indecenti/NucleoOS-P4/tree/main/apps/casa) | Dashboard Home Assistant por ambiente, com luzes, tomadas, cortinas, fechaduras, mídia e sensores | WASM (51,5 KB) | **MIT** | Modelo de entidades, whitelist de serviços e WebSocket | **Alto** (2–3 semanas) |
| [Zigbee](https://github.com/indecenti/NucleoOS-P4/tree/main/apps/zigbee) | Rede Zigbee2MQTT: dispositivos, tomadas, luzes e sensores | WASM (9,9 KB) | **MIT** | Mapeamento `zigbee2mqtt/<nome>` e parsing | **Médio** (~1 semana após MQTT) |
| [Synth](https://github.com/indecenti/NucleoOS-P4/tree/main/apps/synth) | Sintetizador polifônico com engine **AMY** (Juno-106/DX7) | WASM + AMY (4 MB) | **MIT** | Engine AMY; ES8311/I2S do FlowLAB | **Alto** (2–4 semanas) |
| [Pianino](https://github.com/indecenti/NucleoOS-P4/tree/main/apps/pianino) | Piano simples multitoque | WASM (64 KB RAM) | PolyForm | Apenas a ideia; piano simples com áudio | **Médio** |
| [qrencode](https://github.com/indecenti/NucleoOS-P4/tree/main/apps/qrencode) | QR de texto/URL/Wi-Fi no terminal ou SVG | CLI (WASM) | **LGPL-2.1+** | `libqrencode` como biblioteca + canvas LVGL | **Baixo** (2–3 dias) |

### Por que esses e não outros

- **Converter, Devices, MQTT Explorer, Aria, Casa, Zigbee, Synth** têm licença **MIT**, compatível com o app GPL-3.0 do FlowLAB (mantendo o aviso de copyright).
- **Timer, Desk Hub, Meteo, Pianino, Bench, Gfx Bench, Net Test** são PolyForm: **não copiar código**; usar apenas a ideia e reimplementar.
- **qrencode** é LGPL: pode ser usado como biblioteca separada, com avisos e obrigações de fonte; não incorporar o código sem cumprir a licença.
- **sc-im** é BSD-4-Clause (cláusula de publicidade), incompatível com GPL-3.0; evitar.
- **Libri/Biblioteca** são PolyForm e carregam engines EPUB/ZIM/HTML próprios; portar seria um projeto de meses.

---

## 4. O que o FlowLAB ganha com cada grupo

| Grupo | Apps | Valor para o FlowLAB | Decisão |
|---|---|---|---|
| Utilidades de bancada | Converter, Timer/Pomodoro | Uso diário, sem rede, baixo risco | **Fazer primeiro** |
| IoT de laboratório | Devices, MQTT Explorer | Sensores/atuadores, bancada e casa | **Fazer depois** |
| Meio ambiente | Aria, Meteo | Temperatura/umidade/qualidade do ar | **Combinar em um app "Environment"** |
| Casa inteligente | Casa, Zigbee, openHASP | Home Assistant/Zigbee2MQTT | **Fase 2, após MQTT** |
| Áudio/educação | Synth, Pianino | Síntese, piano, experimentos | **Projeto maior** |
| Leitura/escritório | Libri, Biblioteca, WordGrinder, sc-im | PDF/EPUB/ZIM/planilha | **Não agora** |
| Plataforma/CLI | Lua, Python, JS, SQLite, jq, zstd, etc. | Ferramentas de terminal | **Não agora** |

### O que o FlowLAB já tem e não precisa duplicar

- Calculator (aritmética), Clock/Calendar, GfxBenchmark, GPIO, GpsViewer, SerialConsole, WebServer, TodoList.
- Falta: conversor de unidades, timer/Pomodoro, clima/qualidade do ar, MQTT, descoberta de dispositivos, Home Assistant, QR, synth/piano.

---

## 5. Roadmap recomendado

### Fase 1 — portas pequenos e seguros (1–2 semanas)

1. **Converter** — lógica pura em `core/`, UI LVGL, preferências para última grandeza/unidade.
2. **Timer/Pomodoro** — `esp_timer` para contar com a janela enterrada; UI LVGL; notificação sonora.
3. **QR code** — `libqrencode` como componente, tela com texto e canvas; útil para Wi-Fi/URL.

### Fase 2 — rede e laboratório (3–5 semanas)

4. **Environment** — Meteo + Aria em abas, HTTP/JSON compartilhado, cache em arquivo e estado offline.
5. **Devices** — mDNS + HTTP; grade de dispositivos; confirmação antes de acionar.
6. **MQTT Explorer** — `esp-mqtt`, árvore de tópicos, JSON, publish; configuração de broker.

### Fase 3 — casa e áudio (4–8 semanas)

7. **Casa** — Home Assistant REST/WebSocket; token em armazenamento protegido; whitelist de serviços.
8. **Zigbee** — Zigbee2MQTT sobre o cliente MQTT da fase 2.
9. **Synth/Pianino** — áudio ES8311/I2S; começar pelo piano, depois AMY.

### Critérios de aceitação de cada port

- Compila com `python build_and_publish.py build <App> esp32p4`.
- `check` com `Missing : 0`; `check-elf-isa.ps1` com `bitmanip (Zba) words : 0`.
- Layout funcional em **800×1280** (retrato) e **1280×800** (paisagem).
- Nenhum I/O de rede/arquivo na task do LVGL; usar task do app, fila/atômico e snapshot.
- Textos via `tr()`/`AppLocalisation`; ícones `icon.svg` + `icon_mono.svg`; README do app.
- Licença e atribuição no cabeçalho/README quando houver código de terceiros.

---

## 6. Documentos desta pasta

| Documento | Conteúdo |
|---|---|
| [01_inventario_de_apps.md](01_inventario_de_apps.md) | Inventário dos apps não-jogos, com formato, licença e veredito de reuso |
| [02_portabilidade_e_licencas.md](02_portabilidade_e_licencas.md) | Modelo de app, mapeamento de APIs, licenças, riscos e checklist de port |

## 7. Referências

- [NucleoOS-P4 — repositório](https://github.com/indecenti/NucleoOS-P4)
- [NucleoOS-P4 — apps](https://github.com/indecenti/NucleoOS-P4/tree/main/apps)
- [NucleoOS-P4 — README](https://github.com/indecenti/NucleoOS-P4/blob/main/README.md)
- [FlowLAB-OS — documentação de engenharia](../README.md)
- [FlowLAB-OS — estrutura de pastas e build](../01_estrutura_de_pastas_e_build.md)
- [FlowLAB-OS — ciclo de vida e eventos](../08_ciclo_de_vida_e_eventos.md)
- [FlowLAB-OS — protocolos de comunicação](../04_protocolos_de_comunicacao.md)

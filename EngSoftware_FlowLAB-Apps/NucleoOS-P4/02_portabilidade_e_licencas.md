# Portabilidade e licenças — NucleoOS-P4 → FlowLAB-OS

> Este documento explica **como** portar um app do NucleoOS-P4 para o FlowLAB-OS, o que **pode** ser copiado e o que precisa ser reescrito. Complementa o [inventário](01_inventario_de_apps.md) e a [visão geral](README.md).

---

## 1. O modelo de app do FlowLAB-OS

Todo app do FlowLAB é um **ELF nativo** com:

- `main(int argc, char* argv[])` como entrada, executado numa task própria;
- `app_scheduler_current_app_id()`, `app_event_subscribe()` e o laço `task_event_group_wait_any()` + `app_event_poll()`;
- `app_l10n_open("flowlab.<id>")` / `AppL10nScope` para i18n;
- `window_manager_create_ext()` com `createWidgets`/`destroyWidgets`;
- LVGL 9.6 para a UI (widgets, `lv_timer`, grupos/foco);
- `Context` + `createWidgets`/`destroyWidgets` para sobreviver ao enterramento da janela;
- task dedicada/fila/atômico para I/O de rede, arquivo e sensores — nunca na task do LVGL.

Referências internas: [01 — estrutura e build](../01_estrutura_de_pastas_e_build.md), [06 — separação de código](../06_separacao_de_codigo.md), [08 — ciclo de vida e eventos](../08_ciclo_de_vida_e_eventos.md).

## 2. O modelo de app do NucleoOS-P4

O NucleoOS não usa ELF + LVGL. Ele oferece três formatos:

| Formato | Como funciona | Exemplos |
|---|---|---|
| **WASM** | App C compilado para WebAssembly, ABI própria (`abi` 2–18), SDK `nucleo_sdk.h`, desenho em modo imediato (`nv_gfx_*`) num canvas fixo 1024×600 | Devices, Casa, Zigbee, Meteo, Timer, Synth |
| **Lua App** | Script Lua com módulos `ui`, `gfx`, `nv`; engine `luaapp`; arquivo `.lpk` | Converter, MQTT Explorer, Aria |
| **Console/TTY** | Programa de terminal compilado para WASM (ncurses ou stdio); sem UI gráfica própria | qrencode, lowdown, html2text, units, dateutils, sc-im, wordgrinder |

O NucleoOS também impõe **permissões** no sandbox (`gfx`, `ui`, `net`, `lan`, `mqtt`, `ha`, `fs`, `home`, `log`). No FlowLAB não existe esse sandbox: o app é nativo e tem acesso ao que o firmware exporta. **Segurança tem de ser implementada no app.**

---

## 3. Mapeamento de APIs

| NucleoOS | FlowLAB equivalente | Observações |
|---|---|---|
| `nv_gfx_*`, `ui.*` | LVGL 9.6 (`lv_obj_*`, widgets, `lv_canvas`) | Reescrita de UI; não há renderizador compatível |
| `nv_http_req` | `esp_http_client` | Timeouts, TLS, buffers; ver Maps/Downloader |
| `nv_mdns_browse` | componente `mdns` do ESP-IDF | Adicionar ao build; permissão de rede/consentimento |
| `nv.mqtt` | `esp-mqtt` | Broker, TLS, reconexão/backoff |
| `nv.ha_req` / `nv.ha_ws` | `esp_http_client` + `esp_websocket_client` | Token e whitelist de serviços no app |
| `nv.load/save` | `preferences_open/put_*` | Persistência simples; sem criptografia por padrão |
| `nv_millis` | `get_millis()` / `lv_tick_get()` / `esp_timer` | Para contagem com janela enterrada, usar `esp_timer` |
| `nv.tr` | `tr()` / `AppLocalisation` | Arquivos `.po` em `translations/` |
| `nv.exit` | `app_event_emit_close()` | Fechar pelo event group do app |
| `canvas_w/h` fixos | `lv_display_get_horizontal_resolution()` etc. | Layout responsivo 800×1280 / 1280×800 |
| `nv_gfx_text_width` | `lv_text_get_width` / layout LVGL | Evitar medidas fixas em pixels |

---

## 4. Padrão de port

### 4.1 Estrutura sugerida

```
Apps/NucleoPort/
├── CMakeLists.txt
├── manifest.properties
├── icon.svg
├── icon_mono.svg
├── translations/*.po
└── main/
    ├── CMakeLists.txt
    └── Source/
        ├── main.cpp          # ciclo de vida, event group, janela
        ├── AppContext.h      # estado + snapshot protegido
        ├── core/             # lógica portada, sem LVGL
        │   ├── Units.cpp/.h
        │   └── ...
        └── ui/               # views LVGL
            ├── MainView.cpp/.h
            └── ...
```

`core/` não inclui LVGL. Isso permite testar a lógica (tabelas, parsing, fórmulas) e reaproveitar o que veio do NucleoOS com o mínimo de alteração.

### 4.2 Regras de ouro

1. **Não copie a UI.** `nv_gfx_*` e `ui.*` não existem no FlowLAB; reescreva com widgets LVGL e layouts responsivos.
2. **Isole rede/arquivo em task própria.** Callbacks LVGL só sinalizam; a task do app faz HTTP/MQTT/arquivo.
3. **Use snapshot + mutex/atômico** para dados que a UI lê periodicamente (padrão do TempTest/CelulaCarga).
4. **Persistência atômica** quando houver arquivo de configuração (`.tmp` + rename), como WebServer/SatelliteTracker.
5. **i18n desde o início:** `tr()` e `.po` em 8 locales; não deixe strings soltas.
6. **Ícones no padrão FlowLAB:** `icon.svg` 96×96 e `icon_mono.svg` 24×24 (ver `.claude/rules/app-icons.md`).
7. **Licença e atribuição** no cabeçalho e no README do app.

### 4.3 O que aproveitar de cada tipo

| Origem | Aproveitar | Reescrever |
|---|---|---|
| App WASM (`main.c`) | Protocolos, parsers, tabelas, máquina de estados, textos | Toda a UI, timers/eventos do host, permissões |
| App Lua (`main.lua`) | Lógica, tabelas, formato, endpoints | UI `ui.*`/`gfx.*`, persistência `nv.load/save` |
| CLI/TUI (`ports/cli`, `ports/tui`) | Biblioteca upstream (C/C++) | Shell/TTY, ncurses, integração com o app |
| Assets (ícones, fontes, sons) | Só com licença compatível e atribuição | Gere ícones/recursos próprios quando possível |

---

## 5. Licenças

### 5.1 Regra geral

Os apps do FlowLAB são **GPL-3.0** (salvo exceções com `LICENSE` próprio). O código do NucleoOS é **PolyForm Noncommercial 1.0.0**, mas cada app tem sua licença no `manifest.json`.

| Licença | Compatível com GPL-3.0? | Como usar |
|---|---|---|
| MIT | **Sim** | Copiar/adaptar mantendo copyright e aviso |
| BSD-2-Clause | **Sim** | Idem |
| BSD-3-Clause | **Sim** | Idem; não usar nome dos autores para endosso |
| ISC | **Sim** | Idem |
| Apache-2.0 | **Sim** | Manter NOTICE/patentes; compatível com GPLv3 |
| GPL-2.0-or-later | **Sim** | Pode ser relicenciado como GPL-3.0 |
| GPL-3.0-or-later | **Sim** | Mesma licença do app |
| LGPL-2.1-or-later | **Sim, com cuidado** | Biblioteca separada, avisos e oferta de fonte; não incorporar sem cumprir |
| Domínio público | **Sim** | Sem restrição |
| CC BY 4.0 (dados) | **Sim** | Atribuição; vale para dados, não para código |
| **PolyForm Noncommercial** | **Não** | Copiar código para app GPL é violação; reimplementar |
| **BSD-4-Clause** | **Não** | Cláusula de publicidade incompatível com GPL |
| GPL-2.0-only | **Não** | Incompatível com GPLv3 |

> **Atenção:** licença do app ≠ licença dos assets. Ícones, fontes (OFL), screenshots e sons podem ter licenças próprias. Não copie assets do NucleoOS para o FlowLAB sem verificar.

### 5.2 Situação por app

| App | Licença | Pode copiar código? |
|---|---|---|
| Converter, Devices, MQTT Explorer, Aria, Casa, Zigbee, Synth, openHASP | **MIT** | **Sim**, com atribuição |
| md, cjson, jq, zip, Lua, Python, JS, Berry, Lua App | **MIT** | **Sim**, com atribuição |
| WordGrinder | MIT + BSD-2 + Zlib + X11 | **Sim** em teoria; TUI/ncurses e tamanho tornam o port caro |
| dateutils, figlet, zstd | BSD-3 | **Sim** |
| bc, eigenmath | BSD-2 | **Sim** |
| lowdown | ISC | **Sim** |
| pdfio | Apache-2.0 | **Sim** |
| html2text | GPL-2.0-or-later | **Sim** (relicenciar como GPL-3.0) |
| units | GPL-3.0-or-later | **Sim** |
| qrencode | LGPL-2.1-or-later | **Biblioteca separada**, com obrigações |
| sqlite3 | Domínio público | **Sim** |
| Meteo, Timer, Desk Hub, Pianino, Bench, Gfx Bench, Net Test, Libri, Biblioteca, zim | **PolyForm** | **Não** — reimplementar a ideia |
| sc-im | **BSD-4-Clause** | **Não** — licença incompatível |

---

## 6. Riscos e armadilhas

1. **Resolução/orientação.** O NucleoOS é 1024×600; o FlowLAB é 800×1280. Grades, fontes e margens precisam ser responsivas. Não replique coordenadas fixas.
2. **IDF 5.5.2 → 6.1.x.** Ports de terceiros podem usar APIs removidas/alteradas. Valide cedo com um build mínimo.
3. **Componentes que o FlowLAB ainda não tem.** mDNS, MQTT, WebSocket, cliente HTTP genérico e armazenamento seguro de token. Adicionar cada um é uma decisão de plataforma, não só de app.
4. **Segurança.** O sandbox de permissões do NucleoOS não existe no FlowLAB. Um app nativo pode falar com qualquer host; implemente allowlist, timeouts, validação de URL/JSON e limites de tamanho.
5. **Token do Home Assistant.** O NucleoOS esconde o token no proxy do OS; no FlowLAB, `preferences` não é criptografado. Evite logar o token; avalie NVS criptografado ou um proxy mínimo.
6. **RAM/PSRAM.** Synth (AMY) e apps de leitura são pesados; a UI do FlowLAB e o cache de rede competem por RAM. Meça com `esp_get_free_heap_size()`/PSRAM e defina orçamento.
7. **Licenças.** PolyForm e BSD-4-Clause são bloqueios reais. Não “só copie e troque o cabeçalho”.
8. **Assets.** Ícones/fontes do NucleoOS podem ter licenças separadas; prefira criar os seus.

---

## 7. Roadmap detalhado

### Fase 1 — validação do pipeline (1–2 semanas)

| App | Entregável | Critério |
|---|---|---|
| Converter | App nativo com `core/Units` + UI LVGL; preferências de última grandeza/unidade | 12 grandezas; valores conferidos; build/check/ISA limpos |
| Timer/Pomodoro | Cronômetro + countdown + Pomodoro; `esp_timer`; beep | Funciona com a janela enterrada; sem drift grosseiro |
| QR code | Campo de texto + canvas; `libqrencode`; QR de Wi-Fi/URL | QR legível por celular; licença LGPL cumprida |

### Fase 2 — rede e laboratório (3–5 semanas)

| App | Entregável | Critério |
|---|---|---|
| Environment | Abas Clima/Ar; Open-Meteo; cache offline; erro de rede | Funciona sem rede com último dado; timeouts |
| Devices | mDNS + HTTP; grade de Shelly/WLED/Tasmota; toggle com confirmação | Descobre e aciona; não bloqueia a UI |
| MQTT Explorer | `esp-mqtt`; árvore de tópicos; JSON; publish; config de broker | Reconexão/backoff; sem vazar credenciais em log |

### Fase 3 — casa e áudio (4–8 semanas)

| App | Entregável | Critério |
|---|---|---|
| Casa | HA REST/WebSocket; token protegido; whitelist de serviços; confirmação para fechaduras | Nenhuma ação fora da whitelist; token não aparece em log |
| Zigbee | Zigbee2MQTT sobre o cliente MQTT; sensores e atuadores | Tópicos e estados corretos; reconexão |
| Synth/Pianino | Áudio ES8311/I2S; piano primeiro, AMY depois | Sem estalo/underflow; latência aceitável |

### Fase 4 — opcional

- Markdown/Notes com `lowdown`/`md`.
- Calendar com `dateutils`.
- System monitor / Net Test (reimplementar).
- `qrencode` integrado ao WebServer para compartilhar URL/Wi-Fi.

---

## 8. Checklist de aceitação de um port

- [ ] `python build_and_publish.py build <App> esp32p4` sem erros.
- [ ] `python build_and_publish.py check <App> esp32p4` → `Missing : 0`.
- [ ] `check-elf-isa.ps1` → `bitmanip (Zba) words : 0` e palavra antiga `0`.
- [ ] Layout funcional em **800×1280** e **1280×800**.
- [ ] Nenhuma chamada de rede/arquivo na task do LVGL.
- [ ] Cancelamento/teardown sem vazar task, fila, mutex ou timer.
- [ ] Textos em `tr()`; `.po` dos 8 locales.
- [ ] `icon.svg` + `icon_mono.svg` no padrão do hub.
- [ ] README do app com fonte, licença e atribuição.
- [ ] Nenhum segredo/token em log ou em arquivo legível.
- [ ] Timeouts, erros de rede e estado offline tratados.

---

## 9. Referências

- [NucleoOS-P4 — apps](https://github.com/indecenti/NucleoOS-P4/tree/main/apps)
- [NucleoOS-P4 — README](https://github.com/indecenti/NucleoOS-P4/blob/main/README.md)
- [NucleoOS-P4 — STATUS](https://github.com/indecenti/NucleoOS-P4/blob/main/docs/STATUS.md)
- [FlowLAB-OS — estrutura de pastas e build](../01_estrutura_de_pastas_e_build.md)
- [FlowLAB-OS — estruturas de dados](../02_estruturas_de_dados.md)
- [FlowLAB-OS — LVGL e gerenciador de janelas](../03_lvgl_e_gerenciador_de_janelas.md)
- [FlowLAB-OS — protocolos de comunicação](../04_protocolos_de_comunicacao.md)
- [FlowLAB-OS — separação de código](../06_separacao_de_codigo.md)
- [FlowLAB-OS — ciclo de vida e eventos](../08_ciclo_de_vida_e_eventos.md)
- [FlowLAB-OS — hardware, entrada e drivers](../09_hardware_entrada_e_drivers.md)
- [FlowLAB-OS — build e publicação](../12_build_e_publicacao.md)

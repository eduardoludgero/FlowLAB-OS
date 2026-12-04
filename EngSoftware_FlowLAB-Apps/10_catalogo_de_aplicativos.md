# Catálogo de Aplicativos — FlowLAB-OS (Apps + Bibliotecas)

Este catálogo documenta a programação de **todos os 31 aplicativos** da pasta `FlowAPP_Hub/Apps` (com exceção do app-alvo **CelulaCarga**, citado apenas pelo nome), e das bibliotecas compartilhadas em `FlowAPP_Hub/Libraries`. Tudo foi levantado a partir do **código-fonte real** (`read`/`grep`/`glob`/`pwsh`) — nenhuma API ou nome de arquivo foi inventado.

> Convenção de caminhos: `Apps/<App>/...` e `Libraries/<Lib>/...` são relativos a `C:/Users/Eduardo/FlowLAB-OS/FlowAPP_Hub/`.

---

## Visão geral

O ecossistema segue o modelo de **pacotes de app do Tactility** (fork/rebrand FlowLAB-OS). Cada app é um diretório com `manifest.properties` (id, nome, binários, SDK alvo, plataformas) e uma árvore `main/Source` (ou `main/Include` + `main/Source`). Os apps são compilados como ELF carregados pelo `elf_loader` e conversam com o núcleo via APIs C (`<app/event.h>`, `<app/scheduler.h>`, `<app/manager.h>`, `<lvgl_window_manager/window_manager.h>`, `<tactility/*>`).

O **esqueleto de `main()` é padronizado** em todos os apps de UI (HelloWorld é o exemplo canônico):

```c
AppInstanceId app_instance_id = app_scheduler_current_app_id();
app_l10n_open("flowlab.<id>");
// TaskEventGroup + AppEventSubscription
WindowId window = window_manager_create(app_instance_id, create_widgets, &ctx);
while (!should_close) {
    task_event_group_wait_any(&event_group, NULL, portMAX_DELAY);
    while (app_event_poll(&sub, &event) == ERROR_NONE)
        if (event.type == APP_EVENT_CLOSE) should_close = true;
}
window_manager_remove(window);
// unsubscribe / destruct / app_l10n_close()
```

Padrões transversais que se repetem em praticamente todos os apps:

- **UI em LVGL** com `lvgl_toolbar_create`, flexbox (`LV_FLEX_FLOW_*`), `lvgl_icon_button_create`, `lvgl_tabs_create`, `lvgl_card_create`; navegação por teclado com `lvgl_grid_navigation_add`/`lv_group_*`.
- **Localização** via `AppLocalisation.h` → `tr()` / `tr_noop()` e `app_l10n_open()/app_l10n_close()` (ou RAII `AppL10nScope`).
- **Persistência** via `preferences_open`/`preferences_opt_*`/`preferences_put_*` em caminho de `app_paths_get_user_data_path("<id>", "arquivo.properties")`.
- **Modelo de `Context` + callbacks `createWidgets/destroyWidgets`** (`window_manager_create_ext`): o `Context` sobrevive à reconstrução de widgets quando a janela é soterrada/ressurge.
- **Ações deferidas**: widgets só enfileiram "ações" (ring buffer + bit de evento `actionBit`); a *app task* as executa — porque a task LVGL tem pilha em PSRAM e não pode tocar flash/SPI/BT.
- **Threads de fundo** com `tt::Thread` (kernel) + `tt::RecursiveMutex`, ou primitivas FreeRTOS (`xTaskCreate*`, `xSemaphore*`, `QueueHandle_t`) nos apps mais novos.
- **Lock da LVGL**: `lvgl_lock()/lvgl_unlock()` e `lvgl_try_lock(...)` ao atualizar widgets a partir de threads de fundo.

### Tabela-resumo

| # | App | id (manifest) | Categoria | Relevância p/ CelulaCarga |
|---|---|---|---|---|
| 1 | AirMouse | `flowlab.airmouse` | HID/IMU | Pipeline de sensor + filtragem de movimento |
| 2 | Calculator | `flowlab.calculator` | UI/Estado | Padrão de estado + botão-matrix + teclado |
| 3 | Calendar | `flowlab.calendar` | Rede/Dados | Parsing incremental + cache + sincronização |
| 4 | Clock | `flowlab.clock` | UI/Relógio | Timer LVGL + layout responsivo + menu diferido |
| 5 | Diceware | `flowlab.diceware` | Utilidade | Trabalho pesado em thread de fundo |
| 6 | Doom | `flowlab.doom` | Jogo/Audio | Render off-LVGL + task dedicada + mixer audio |
| 7 | EspNowBridge | `flowlab.espnowbridge` | Firmware OTA | OTA em task de fundo + firmware ops |
| 8 | GfxBenchmark | `flowlab.gfxbenchmark` | Gráfico/Bench | Medição de tempo + tabela via Gfx |
| 9 | GPIO | `flowlab.gpio` | Hardware/Aquisição | **Amostragem periódica + timeline + persistência** |
| 10 | GpsViewer | `flowlab.gpsviewer` | Aquisição/GNSS | **Produtor/consumidor + NMEA + logging** |
| 11 | HelloWorld | `flowlab.helloworld` | Exemplo | **Esqueleto mínimo para qualquer app novo** |
| 12 | M5UnitTest | `flowlab.m5unittest` | Hardware/Teste | **Descoberta de periféricos I2C/GPIO/UART** |
| 13 | Maps | `flowlab.maps` | Navegação | Renderização vetorial + cache em SD |
| 14 | MediaKeys | `flowlab.mediakeys` | HID/BT | Worker queue p/ tarefas de flash/BT |
| 15 | MidiController | `flowlab.midicontroller` | Audio/MIDI | Timers por modo + entradas múltiplas |
| 16 | MystifyDemo | `flowlab.mystifydemo` | Gráfico | **Loop de animação 60 fps via gfx::Target** |
| 17 | MystifySpiDemo | `flowlab.mystifyspidemo` | Hardware/Gráfico | **Módulo de kernel + driver SPI + segunda tela** |
| 18 | Neatvi | `flowlab.neatvi` | Editor/headless | App headless p/ Terminal |
| 19 | Rcc700 | `flowlab.rcc700` | Compilador/headless | Compilador C self-hosted (RISC-V) |
| 20 | SatelliteTracker | `flowlab.satellitetracker` | Cálculo/Mapa | Cálculo numérico pesado fora do lock LVGL |
| 21 | Screensaver | `flowlab.screensaver` | Módulo/UI | **Módulo de kernel + polimorfismo de telas** |
| 22 | SerialConsole | `flowlab.serialconsole` | Hardware/Serial | **UART produtor/consumidor + parse de entrada** |
| 23 | Snake | `flowlab.snake` | Jogo | Lógica pura em C + UI separada |
| 24 | TamaTac | `flowlab.tamatac` | Jogo/Estado | Máquina de estados persistida + envelhecimento |
| 25 | TodoList | `flowlab.todolist` | Dados/Persistência | **Persistência por arquivo + migração robusta** |
| 26 | Tone | `flowlab.tone` | Audio | **Síntese + playback em task + UI ao vivo** |
| 27 | TwoEleven | `flowlab.twoeleven` | Jogo | Lógica pura em C + grid |
| 28 | UnitLcdGfxDemo | `flowlab.unitlcdgfxdemo` | Hardware/Gráfico | **Sink Gfx p/ LCD I2C + fallback de memória** |
| 29 | Voidskim | `flowlab.voidskim` | Jogo 3D | Renderizador 3D + assets em texto |
| 30 | WebServer | `flowlab.webserver` | Rede/Módulo | **Módulo de kernel + servidor HTTP** |
| 31 | Xcc700 | `flowlab.xcc700` | Compilador/headless | Compilador C self-hosted (Xtensa) |

| Biblioteca | Função | Relevância p/ CelulaCarga |
|---|---|---|
| Gfx | Desenho direto na tela (fora do LVGL) | Gráficos/plotação de dados em tempo real |
| Bleep | Sintetizador chiptune + player | Feedback sonoro |
| SfxEngine | SFX leve (~1,5 KB) | Beeps/alertas de UI |
| AppLocalisation | Tradução `tr()` | Mensagens em pt-BR |
| Input | Detecção "qualquer input" | Sair de telas de medição |
| M5UnitModules | Drivers de unidades M5Stack | Drivers de sensores/expansão |
| UnitLcdGfx | Sink Gfx p/ LCD Unit | Segunda tela barata |

---

## Apps de aquisição de dados / UI / hardware (detalhados)

### 1. GPIO — `flowlab.gpio`

- **Propósito**: mostra o estado ao vivo de todos os pinos GPIO, com grade de tiles e uma "timeline" (osciloscópio de níveis) dos pinos fixados.
- **Arquivos**: `Apps/GPIO/main/Source/main.cpp`, `Gpio.h`, `Gpio.cpp`.
- **Padrões de código / estruturas**:
  - `struct Pin` guarda `bool high`, `uint32_t changes`, `changedAt`, e um **ring buffer** `uint8_t history[HISTORY_LENGTH]` (`HISTORY_LENGTH = 100`) — amostragem por nível.
  - `struct Context` mantém `Device* gpioController`, `pinCount`, e filas de ações `PendingAction actions[ACTION_QUEUE_LENGTH]` + bit `actionBit` no `TaskEventGroup`.
  - Aquisição via `gpio_controller_get_level(ctx->gpioController, pin, &high)` dentro do `lv_timer` `onTimer` → `samplePins()`:

    ```cpp
    if (gpio_controller_get_level(ctx->gpioController, static_cast<gpio_pin_t>(i), &high) != ERROR_NONE)
        high = false;
    if (high != pin.high) { pin.high = high; if (ctx->sampled) { pin.changes++; pin.changedAt = lv_tick_get(); } }
    ```

  - Descoberta do dispositivo por tipo: `device_get_first_active_by_type(&GPIO_CONTROLLER_TYPE, &ctx->gpioController)`.
  - **Persistência** de configuração (intervalo + pinos fixados) em `app_paths_get_user_data_path(APP_ID, "gpio.properties", ...)` com `preferences_*`, serializando pinos como `"4,7,21"`.
  - **Nota importante**: usa `new[]` em vez de `std::vector` porque o app linka com `-nostdlib` (elf_loader não linka libstdc++).
- **Relevância p/ CelulaCarga**: é o modelo canônico de **amostragem periódica + histórico em anel + redraw throttled**, exatamente o tipo de laço que um leitor de célula de carga precisa para plotar peso ao longo do tempo.

### 2. GpsViewer — `flowlab.gpsviewer`

- **Propósito**: status GNSS completo (fix, satélites, sinal, posição, velocidade, hora) + gravação de log NMEA.
- **Arquivos**: `Apps/GpsViewer/main/Source/app/Main.cpp`, `AppContext.h`, `Sources.h`, `Recorder.h`, `Ui.cpp`; `core/GnssModel.h`, `GnssTypes.h`, `SatelliteDb.h`, `NmeaWriter.h`.
- **Padrões de código / estruturas**:
  - **Produtor/consumidor** clássico: `GpsSource` roda uma *reader task* que assina o serviço de localização/GPS e copia eventos para uma `QueueHandle_t`; o laço principal (`run`) chama `gps.poll(context, POLL_MS, recorder)` para drenar a fila.
  - `struct AppContext` com `SemaphoreHandle_t mutex` + RAII `ContextLock` para partilhar o modelo entre a app task e a thread LVGL; `std::atomic<uint32_t> requests` (bits `REQUEST_SAVE_SETTINGS` etc.) para comandos da UI → app task.
  - `GnssModel` agrega sentenças NMEA (`onRmc/onGga/onGsa`, via `minmea`) e expõe um `GnssSnapshot` copiado de uma vez para a UI.
  - `Recorder` escreve log NMEA em `<dataDirectory>/logs/gps-*.nmea` com buffer de 4 KB + flush.
  - O `Context` (grande) é alocado em memória externa: `tt::newObject<AppContext>()`.
- **Relevância p/ CelulaCarga**: arquitetura de **sensor em thread separada + fila + mutex + snapshot atômico + gravação em arquivo** é diretamente reaproveitável para leitura contínua de peso/ADC com logging.

### 3. SerialConsole — `flowlab.serialconsole`

- **Propósito**: terminal serial sobre uma UART (escolha de UART + baudrate, enviar/receber texto).
- **Arquivos**: `Apps/SerialConsole/main/Source/main.cpp`, `SerialConsole.h/.cpp`, `ConnectView.h/.cpp`, `ConsoleView.h/.cpp`.
- **Padrões de código / estruturas**:
  - Duas threads de fundo (`tt::Thread`): `SerConsUart` (leitura de byte) e `SerConsView` (refresh da UI a cada ~500 ms). `ConsoleViewState` tem `tt::RecursiveMutex mutex`, `receiveBuffer[512]` e `renderBuffer[514]`.
  - Leitura byte a byte: `uart_controller_read_byte(state->uartDev, &byte, ...)`; gravação: `uart_controller_write_bytes(...)`.
  - Enumeração de UARTs: `device_for_each_of_type(&UART_CONTROLLER_TYPE, &state->uartDevices, ...)`; configuração via `UartConfig { baud, data8, parity, stop1 }` + `uart_controller_set_config/open`.
  - Persistência de `bus`/`speed` em `serial_console.properties`.
  - Tratamento cuidadoso de "window resurface": as threads de fundo continuam vivas quando a janela é soterrada; `consoleViewRebuildWidgets()` reconstrói apenas os widgets.
- **Relevância p/ CelulaCarga**: padrão **UART produtor/consumidor com duas threads + mutex** é o template direto para conversar com um módulo HX711/ADC serial ou um coprocessador de medição.

### 4. Calculator — `flowlab.calculator`

- **Propósito**: calculadora com teclado na tela (`lv_buttonmatrix`) e suporte a teclado físico.
- **Arquivos**: `Apps/Calculator/main/Source/main.cpp`, `Calculator.h`, `Calculator.cpp`.
- **Padrões de código / estruturas**:
  - `struct Context` guarda `formulaBuffer[128]`, `lastResult[32]`, `history`/`historyResult` (std::string) — estado puro separado dos widgets.
  - **Motor de expressões** com *shunting-yard*: `infixToRPN` (com `~` para menos unário) → `evaluateRPN` usando `std::deque<std::string>` e `std::stack<double>`.
  - `btn_map[]` do LVGL (`"(", ")", "C", "/", "\n", ...`) e tratamento de `LV_EVENT_VALUE_CHANGED` + `LV_EVENT_KEY`.
  - Foco por teclado: `device_has_active_by_type(&KEYBOARD_TYPE)` → `lv_group_focus_obj(buttonmatrix)` + `lv_group_set_editing`.
- **Relevância p/ CelulaCarga**: mostra **separação limpa estado↔UI** e como tratar **entrada por toque + teclado** — útil para uma tela de calibração/tara com campos numéricos.

### 5. HelloWorld — `flowlab.helloworld`

- **Propósito**: app mínimo com toolbar + saudação; ponto de partida para novos apps.
- **Arquivos**: `Apps/HelloWorld/main/Source/main.c` (um único arquivo C, 56 linhas).
- **Padrões**: toolbar `lvgl_toolbar_create(parent, tr("Hello World"))`, label centralizada, e o laço `main()` canônico descrito na Visão geral. Usa `window_manager_create` (sem `_ext`).
- **Relevância p/ CelulaCarga**: é o **esqueleto oficial**; qualquer novo app (inclusive CelulaCarga) começa copiando este `main()`.

### 6. M5UnitTest — `flowlab.m5unittest`

- **Propósito**: app de teste para unidades Grove M5Stack (8Encoder, ByteButton, CardKB2, LCD Color, PaHub, etc.), sondando a porta I2C Grove direta ou via PaHub.
- **Arquivos**: `Apps/M5UnitTest/main/Source/main.cpp`, `M5UnitTest.h`, `TestListView.cpp`, `TestViewBase.h`, `GroveLookup.h/.cpp`, e um par `TestUnit*.cpp/.h` por unidade.
- **Padrões de código / estruturas**:
  - Descoberta por tipo de controlador: `GroveLookup.h` expõe `findGroveI2cDevice()` / `findGroveUartDevice()` (procura a porta Grove em `GROVE_MODE_I2C` pelo *child device type*, não por nome).
  - Cada teste implementa `TestViewBase` com toolbar padrão + banner de identidade (`COLOR_I2C`/`COLOR_GPIO`/`COLOR_UART`).
  - `Context` usa `void* activeTest` + `activeTestStop` (tabela de função) para desmontar a view ativa.
- **Relevância p/ CelulaCarga**: ensina **descoberta de periféricos I2C/GPIO/UART pelo device tree** e a disciplina de parar/limpar views de hardware ao trocar de tela.

### 7. TodoList — `flowlab.todolist`

- **Propósito**: lista de tarefas em grupos, com persistência que sobrevive a reinícios.
- **Arquivos**: `Apps/TodoList/main/Source/main.cpp`, `TodoList.h`, `TodoStore.h/.cpp`.
- **Padrões de código / estruturas**:
  - **Persistência por arquivo por tarefa**: `<user data>/tasks/<group>/<id>.task`, cabeçalho `key: value`, linha em branco, detalhes em texto puro. `parseTask`/`formatTask` preservam campos desconhecidos (`unknownLines`) para compatibilidade futura.
  - **Escrita atômica**: `writeFile()` grava em `.tmp` e renomeia; `recoverTasks()` recupera `.tmp` de escritas interrompidas; `migrate()` migra o antigo `todos.txt` com arquivo de progresso.
  - `struct Task { uint32_t id; std::string title; details; bool done; long long created/completed; }`.
  - `MAX_FILE_SIZE = 32 * 1024` limita cada arquivo.
- **Relevância p/ CelulaCarga**: o **padrão de gravação robusta (tmp+rename) e recuperação de falhas** é o que um logger de medições (e a calibração persistida) deve copiar.

### 8. Clock — `flowlab.clock`

- **Propósito**: relógio digital e analógico, seguindo formato 12/24 h e data do sistema.
- **Arquivos**: `Apps/Clock/main/Source/Clock.cpp`, `ClockUi.h/.cpp`, `ClockSettings.h/.cpp`.
- **Padrões de código / estruturas**:
  - `namespace clockapp::Context` guarda `analog/fullscreen/format24h/dateFormat` + ponteiros de widgets e pontos `lv_point_precise_t` para ponteiros e ticks.
  - `lv_timer_create(onRefresh, REFRESH_PERIOD_MS=1000, ...)` → `refreshClock()` lê `time(nullptr)`/`localtime_r`.
  - **Menu diferido**: `onMenuClosed` grava `context->menuChoice` e sinaliza `menuBit`; a app task executa `applyMenuChoice` (a dialog task tem pilha pequena).
  - **Layout responsivo**: `getContentMetrics()` decide compacto vs. expandido; ponteiros analógicos desenhados com `lv_line_set_points` + `lv_trigo_sin/cos`.
  - Abertura de outro app: `app_start_context_from_id(WIFI_MANAGER_APP_ID, ...)` + `app_start_with_context`.
- **Relevância p/ CelulaCarga**: referência de **UI responsiva com timer LVGL** e de **ações de menu executadas fora da thread LVGL** — útil para botões "tara/zerar/calibrar" num leitor de carga.

---

## Showcases gráficos e de áudio (detalhados)

### 9. Doom — `flowlab.doom`

- **Propósito**: o motor DOOM 1993 (port `doomgeneric`) com síntese de som FM, WAD shareware ou do SD.
- **Arquivos**: `Apps/Doom/main/Source/main.cpp`, `Application.cpp`, `DoomMain.cpp`, `DoomRenderer.cpp/.h`, `DoomAudio.cpp/.h`, `DoomPlatform.h`, `TouchOverlay.h` + árvore `main/doomgeneric/doomgeneric/*.c`.
- **Padrões de código / estruturas**:
  - `main()` **para a LVGL** (`module_stop(&lvgl_module)`) para tomar controle exclusivo do display, e a reinicia ao sair (`module_start`).
  - Task dedicada com pilha grande (`DOOM_TASK_STACK_SIZE = 48*1024`) criada com `xTaskCreatePinnedToCoreWithCaps(..., MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT)` com fallback para `MALLOC_CAP_SPIRAM`.
  - `DoomRenderer` desenha os frames 320×200 (8-bit, indexado) convertendo para o display e mapeia toque (`doomRenderer_MapTouch`).
  - `DoomAudio` implementa um mixer de 16 canais abrindo o stream de áudio de dentro da própria task de alta prioridade.
- **Relevância p/ CelulaCarga**: demonstra **renderização off-LVGL + task com afinidade de núcleo + pilha em PSRAM/IRAM** — referência quando o app precisar de uma tela gráfica dedicada ou de uma task de aquisição com prioridade.

### 10. MystifyDemo — `flowlab.mystifydemo`

- **Propósito**: demo gráfica estilo screensaver Mystify (polígonos quicando com rastro), desenhada direto na tela com a biblioteca Gfx.
- **Arquivos**: `Apps/MystifyDemo/main/Include/MystifyDemo.h`, `Application.cpp`, `Main.cpp`.
- **Padrões de código / estruturas**:
  - `class MystifyDemo` (header-only) com `gfx::Target*`, `Polygon polygons_[NUM_POLYGONS]` e **histórico em anel** `historyX/HISTORY_LENGTH`/`historyY` para o rastro.
  - Loop de animação com **orçamento de frame** (`TARGET_FPS = 60` → `frameBudgetUs`), chamando `target->render([...](gfx::Surface& s){ draw(s); }, gfx::Prepare::Overwrite)`.
  - Erase de rastro sem limpar a tela: apaga só os snapshots que saíram do rastro (`drawSnapshot(..., 0x0000)`), tirando proveito de `Prepare::Overwrite`.
  - `mystify_random()` usa `esp_random()` no ESP32.
- **Relevância p/ CelulaCarga**: mostra **como fazer uma animação de plottagem suave e eficiente** com a Gfx — ideal para um gráfico de peso em tempo real.

### 11. MystifySpiDemo — `flowlab.mystifyspidemo`

- **Propósito**: exemplo de pacote que **adiciona hardware**: um painel SPI ILI9341 de 2,8" como segunda tela, espelhando a cena Mystify na tela principal.
- **Arquivos**: módulo `ili9341-panel-module/main/Source/{module.cpp, Ili9341Spi.cpp/.h, Panel.cpp, Settings.cpp}`; apps `mystifyspidemo/main/Source/Application.cpp`, `ili9341-panel-settings`, `paneldashboard`, `ili9341panel` (CLI headless); headers comuns `common/{ili9341panel.h, panel_display.h}`.
- **Padrões de código / estruturas**:
  - **Módulo de kernel** com `Module* module_main(...)` retornando `struct Module { .name, .start, .stop, .symbols }`; exporta símbolos via `DEFINE_MODULE_SYMBOL(ili9341panel_get_device)` etc.
  - Driver SPI **síncrono** (sem callback ISR), config `Ili9341SpiConfig` (pinout, `swap_xy`, `invert_color`, `bgr_order`, `pixel_clock_hz`).
  - `Application.cpp` resolve o módulo em runtime (`module_resolve_symbol_global_get("ili9341panel_get_device", ...)`), cria um `gfx::SinkTarget` para o painel e um `gfx::Target` para a tela principal, e roda a simulação com uma **task de espelhamento** separada (`primaryRenderTask`).
  - `ExternalFirstDisplaySink` (subclasse de `gfx::DisplaySink`) prefere PSRAM para o frame buffer.
- **Relevância p/ CelulaCarga**: é o blueprint de **"app + módulo de kernel que expõe hardware novo"** — útil se o CelulaCarga precisar registrar um driver (ex.: HX711) visível a outros apps, ou uma segunda tela.

### 12. GfxBenchmark — `flowlab.gfxbenchmark`

- **Propósito**: benchmark PDQ-style da biblioteca Gfx (17 fases de primitivas), com tabela de resultados.
- **Arquivos**: `Apps/GfxBenchmark/main/Source/Application.cpp`, `Main.cpp`, `Include/Application.h`.
- **Padrões de código / estruturas**:
  - Tabela de funções `PHASE_DRAWERS[PHASE_COUNT]` (`phaseFillScreen`, `phaseText`, `phasePixels`, ...) executadas dentro de `target->render(...)`.
  - Medição por `const gfx::Stats& stats = target->stats();` (`drawUs`, `presentUs`, `dirtyPixels`, `dirtyRects`).
  - Resultados desenhados com a API de texto da Gfx (`gfx::TextStyle`, `drawText(rect, ..., style)`), com escalas adaptadas à tela.
- **Relevância p/ CelulaCarga**: catálogo completo das **primitivas e da medição de custo** da Gfx — útil para escolher a primitiva certa ao desenhar gráficos de dados.

### 13. UnitLcdGfxDemo — `flowlab.unitlcdgfxdemo`

- **Propósito**: teste de hardware que controla um LCD Unit da M5Stack pela Gfx, encontrando a porta I2C Grove (PaHub ou direta).
- **Arquivos**: `Apps/UnitLcdGfxDemo/main/Source/Application.cpp`, `GroveLookup.cpp`, `Include/Application.h`.
- **Padrões de código / estruturas**:
  - `findGroveI2cDevice()` → `UnitPaHub hub; hub.begin(i2c)` + varredura de canais, fallback `lcd.begin(i2c)` direto.
  - **Área de jogo parcial** via `UnitLcdSink sink(lcd, LCD_PLAY_LEFT, LCD_PLAY_TOP)` + `gfx::SinkTarget`, com `LCD_PLAY_HEIGHT_FALLBACKS[] = {56,40,24}` para caber em placas sem PSRAM; o "chrome" estático é desenhado uma vez com as primitivas do próprio LCD.
  - Rotação lógica da tela principal via `primary.set_transform({w,h,90})`.
- **Relevância p/ CelulaCarga**: padrão de **segunda tela I2C com buffer mínimo e fallback de memória** — relevante se o alvo quiser exibir medições num display auxiliar econômico.

### 14. Tone — `flowlab.tone`

- **Propósito**: gerador de tons que toca direto no codec de áudio (5 formas de onda, presets, varredura, volume).
- **Arquivos**: `Apps/Tone/main/Source/main.cpp`, `Tone.h`, `ToneSynth.h/.cpp`, `TonePlayback.h/.cpp`, `ToneUi.cpp`.
- **Padrões de código / estruturas**:
  - Síntese pura (`tone_synth::next_sample`) com `SynthState` (fase, semente de ruído LFSR, estado de varredura) e `frequency_at()` para varredura triangular.
  - `TonePlayback` compartilha estado UI↔task com `std::atomic` (`fixedHz`, `sweepMinHz`, `waveform`, `currentHz`), `AudioStreamHandle`, e mutex de ciclo de vida.
  - A UI mostra uma **prévia da forma de onda** com `lv_line` (`previewPoints[TONE_PREVIEW_POINTS=101]`).
- **Relevância p/ CelulaCarga**: padrão de **parâmetros `std::atomic` + task de playback + prévia gráfica ao vivo** — útil para indicadores sonoros e para uma prévia de leitura em tempo real.

---

## Bibliotecas compartilhadas (detalhadas)

### Gfx — `Libraries/Gfx`

- **Função**: desenho direto no display fora do LVGL. `gfx::Target` escolhe o modo mais barato (`Flip`/`FullFrame`/`Banded`/`Transform`) conforme o painel e a RAM; apps desenham num `gfx::Surface`.
- **Arquivos**: `Include/gfx/{Gfx.h, Target.h, Surface.h, Canvas.h, Font.h, Text.h, Sink.h, DisplaySink.h, Rect.h, DirtyRegions.h}` e `Source/*.cpp` (`Surface.cpp`, `Target.cpp`, `Text.cpp`, `Shapes.cpp`, `Polygon.cpp`, `Images.cpp`, `Fonts.cpp`, `FontTerminus16.cpp`, `DisplaySink.cpp`, `SinkTarget.cpp`).
- **API chave** (trecho real do `README.md`/`Surface.h`):

  ```cpp
  target.render([this](gfx::Surface& surface) {
      surface.fillRect(x, y, w, h, 0x0000);
      surface.line(x0, y0, x1, y1, 0xF800);
  }, gfx::Prepare::Overwrite);
  ```

  Primitivas: `clear/pixel/hline/vline/line/fillRect/drawRect/fillCircle/drawCircle/fillEllipse/drawEllipse/fillRoundRect/drawRoundRect/fillTriangle/drawTriangle/fillArc/drawArc/gradient`, texto (`drawText` com `TextStyle`), `blit`/`blitTransparent`/`drawMask`/`drawAlphaMask`/`blendPixel`, `fillPolygon`/`drawPolygon` (máx. 32 vértices). Fontes bitmap: `FONT_5X7`, `FONT_5X7_PROPORTIONAL`, `FONT_8X8`, `FONT_8X16`.
- **Relevância p/ CelulaCarga**: a forma recomendada de desenhar **gráficos/curvas de medição** fora do LVGL, com contabilização de `dirtyPixels`/`dirtyRects` para baixo custo de atualização.

### Bleep — `Libraries/Bleep`

- **Função**: pequeno formato/player chiptune (`.bleep`) + sintetizador de 8 vozes (pulse/triangle/saw/noise), sequenciador de 4 vozes e player thread-safe.
- **Arquivos**: `Include/Bleep/{Song.h, Synth.h, Sequencer.h, Player.h, AudioSource.h, AudioOutput.h}` e `Source/*.cpp`.
- **API chave**: `Synth::note(voice, wave, midiNote, volume, lengthSamples, decaySamples)` e `int mix()` (mono 22050 Hz, só inteiros); `Sequencer` toca lead/harmony/bass/drums; `Player::play(&song)` + `AudioOutput audio; audio.start(&player)`. Formato textual: `bpm 120` + linhas `bar`/`lead`/`bass`/`drums`.
- **Relevância p/ CelulaCarga**: música/feedback sonoro de fundo, caso o app queira um tom de alerta ou jingle simples sem peso.

### SfxEngine — `Libraries/SfxEngine`

- **Função**: motor de efeitos sonoros leve (~1,5 KB RAM) com 4 vozes, 9 formas de onda, ADSR + envelopes especiais, e 52 SFX curados.
- **Arquivos**: `Include/{SfxEngine.h, SfxDefinitions.h}`, `Source/SfxEngine.cpp`.
- **API chave**: `SfxEngine* engine = new SfxEngine(); engine->start(); engine->play(SfxId::Coin); engine->playNote(0, 60, 200); engine->stop();`. Usa `QueueHandle_t` (thread-safe) e task de áudio persistente; o volume segue o volume de sistema do `audio_stream`.
- **Relevância p/ CelulaCarga**: a opção mais leve para **beeps/confirmações de UI** (ex.: "leitura estável", "calibração concluída").

### Demais bibliotecas (breve)

- **AppLocalisation** (`Libraries/AppLocalisation`): `app_l10n_open/close` + `AppL10nScope` + macro `tr()`; usado por todos os apps.
- **Input** (`Libraries/Input`): `class AnyInput` com `activity()`/`wait()` para "qualquer input fecha" (toque/teclado/mouse/trackball).
- **M5UnitModules** (`Libraries/M5UnitModules`): drivers de unidades M5Stack (8Encoder, ByteButton, CardKB2, PaHub, LCD, RFID2, etc.) com endereços I2C fixos.
- **UnitLcdGfx** (`Libraries/UnitLcdGfx`): `class UnitLcdSink : public gfx::Sink` que apresenta um `SinkTarget` num LCD Unit via I2C, com origem de sub-frame.

---

## Demais aplicativos (entradas concisas)

### AirMouse — `flowlab.airmouse`
- **Propósito**: mouse Bluetooth LE por inclinação (giroscópio), com calibração e sensibilidade.
- **Arquivos**: `main/Source/{main.cpp, AirMouse.h/.cpp, MainView.cpp, SettingsView.cpp, Motion.h}`.
- **Padrões**: `MotionProcessor` (bias, orientação, filtro, carry sub-pixel), `std::atomic` para estado BT, HID via `bluetooth_hid_device`, `sendMouseReport(ctx, dx, dy)`, trabalho de flash/BT fora da thread LVGL.
- **Relevância**: pipeline de **filtragem de sensor + persistência de calibração** é análogo ao tratamento de sinal da célula de carga.

### Calendar — `flowlab.calendar`
- **Propósito**: calendário CalDAV (leitura) com visão mensal/agenda e cache.
- **Arquivos**: `main/Source/{CalendarApp.h/.cpp, CalendarData.h, CalendarIcs.cpp, CalendarSync.cpp, MonthGrid.cpp, EventList.cpp, ...}`.
- **Padrões**: `CalendarResponseParser` faz **parsing incremental** do XML multistatus (buffer só da entrada atual), `CalendarEvent` com recorrência/timezones, expansão de eventos por mês/intervalo, `std::mutex` + `std::atomic<uint32_t> requests`.
- **Relevância**: parsing incremental de fluxo + cache persistido — útil se o alvo consumir dados de um serviço.

### Diceware — `flowlab.diceware`
- **Propósito**: gerador de frases-senha (Diceware).
- **Arquivos**: `main/Source/{main.cpp, Diceware.h/.cpp}`.
- **Padrões**: leitura da lista de palavras em **thread própria** (`std::unique_ptr<tt::Thread> jobThread` + `std::atomic<bool> busy`), aleatoriedade via RNG de hardware.
- **Relevância**: padrão de **trabalho pesado fora da thread de UI**.

### EspNowBridge — `flowlab.espnowbridge`
- **Propósito**: atualiza o firmware do coprocessador ESP32-C6 para habilitar ponte ESP-NOW.
- **Arquivos**: `main/Source/{main.cpp, EspNowBridge.h/.cpp}`.
- **Padrões**: OTA em task de fundo via interface genérica `FirmwareOps` (`wifi_get_firmware_ops()`), `AutoScanPauseGuard` (pausa auto-scan WiFi), `std::atomic<int> outstandingTasks` para evitar use-after-free no teardown.
- **Relevância**: disciplina de **task de OTA + sincronização de fim-de-tarefa** para atualização de firmware.

### Maps — `flowlab.maps`
- **Propósito**: mapas vetoriais offline (OpenFreeMap/OSM), navegação a pé/bike/carro, GPX.
- **Arquivos**: grande árvore `main/Source/{app, mvt, render, route, search, tiles, ui, gpx}/**` (ex.: `MapApp.cpp`, `MapView.cpp`, `TileWorker.cpp`, `RouteSearch.cpp`, `MvtDecoder.cpp`, `Raster.cpp`).
- **Padrões**: renderização vetorial própria + cache de tiles em SD (`TileStore`), busca offline com índice externo (`ExternalSort`), workers por tile; requer 8 MB PSRAM (`requires.ram=8M`).
- **Relevância**: exemplo máximo de **engenharia de memória/PSRAM e workers em paralelo**.

### MediaKeys — `flowlab.mediakeys`
- **Propósito**: controle de mídia BLE com 6 botões.
- **Arquivos**: `main/Source/{main.cpp, MediaKeys.h/.cpp}`.
- **Padrões**: HID BLE, `QueueHandle_t workerQueue` + `SemaphoreHandle_t workerDone` para chamadas BT (flash) fora da thread LVGL, navegação por teclado (B/P/N/M/D/U).
- **Relevância**: o padrão **worker queue** para operações que tocam flash é exatamente o que uma calibração/gravação em flash deve usar.

### MidiController — `flowlab.midicontroller`
- **Propósito**: controlador MIDI BLE/USB com 15 modos (teclas, beats, arp, euclid, raga, ...).
- **Arquivos**: `main/Source/{main.cpp, MidiController.h/.cpp, ViewKeys.cpp, ViewBeats.cpp, ... (15 View*.cpp), Sequencer.cpp, EncoderInput.cpp, LcdDisplay.cpp, MidiScales.h, UiKit.h}`.
- **Padrões**: `class MidiController` com `struct XxxState` por modo e `lv_timer_t*` por modo, `switchToMode()` que para timers e envia All-Notes-Off, `sendMidi(cmd,d1,d2)`, múltiplos toques por slot (`LVGL_POINTER_MAX_SLOTS`), suporte opcional 8Encoder/LCD.
- **Relevância**: máquina de **múltiplos modos com timers independentes e troca limpa**.

### Neatvi — `flowlab.neatvi`
- **Propósito**: editor de texto `vi` para o app Terminal (headless).
- **Arquivos**: `main/Source/{vi.c, ex.c, regex.c, syn.c, mot.c, term.c, tactility.c, ...}`.
- **Padrões**: headless (`app.0.headless=true`, `app.0.binary=vi`); `tactility.c` neutraliza `cmd_exec/lsp_*` (sem fork/exec no Tactility); suporta `:w/:q/:wq/:e/:r/:s/antigo/novo/`.
- **Relevância**: mostra **apps headless** (sem janela) invocados pelo Terminal — útil se o CelulaCarga tiver um modo CLI.

### Rcc700 — `flowlab.rcc700` / Xcc700 — `flowlab.xcc700`
- **Propósito**: mini-compiladores C self-hosted para ESP32 RISC-V / Xtensa, para o Terminal.
- **Arquivos**: `main/Source/{rcc700.c| xcc700.c, tactility.c}`.
- **Padrões**: headless + `app.0.stack.depth=16384` + `app.0.cleanup=true`; `tactility.c` renomeia `main()`/`open()` e traduz flags do Linux; saída ELF RV32/Xtensa carregável pelo `elf_loader`.
- **Relevância**: exemplo de **app que reescreve `main()`/`open()` do código original** para a plataforma.

### SatelliteTracker — `flowlab.satellitetracker`
- **Propósito**: mapa-múndi com satélites ao vivo (SGP4) e previsão de passagens.
- **Arquivos**: `main/Source/{SatelliteTracker.cpp, TrackerModel.cpp/.h, Orbit.cpp/.h, MapRenderer.cpp, WorldMap.c, sgp4/SGP4.c, ...}`.
- **Padrões**: `orbit::Satellite` (SGP4) + `TrackerModel` com `PassJob` executados **fora do lock LVGL** (`runPassJobs`), `std::array<std::unique_ptr<TrackedSatellite>, MAX_TRACKED>`.
- **Relevância**: **cálculo numérico pesado fora da thread de UI** com snapshot para a UI.

### Screensaver — `flowlab.screensaver`
- **Propósito**: protetor de tela (Bouncing Balls, Mystify, Matrix Rain, StackChan) + desligamento de backlight.
- **Arquivos**: módulo `screensaver-module/main/Source/{module.cpp, Idle.h/.cpp, Settings.cpp, BouncingBallsScreensaver.cpp, MystifyScreensaver.cpp, MatrixRainScreensaver.cpp, StackChanScreensaver.cpp}` + app `screensaver/main/Source/main.cpp`.
- **Padrões**: `class Screensaver` (virtual `start/stop/update`) + `Module` que inicia `idleStart()` no boot; `module.cpp` exporta `screensaver_settings_load/save/preview`.
- **Relevância**: **polimorfismo de telas + módulo sempre ativo** — padrão para um modo "idle/tela de medição contínua".

### Snake — `flowlab.snake` / TwoEleven — `flowlab.twoeleven`
- **Propósito**: jogos Snake e 2048.
- **Arquivos**: Snake: `main/Source/{main.cpp, Snake.h/.cpp, SnakeLogic.c/.h, SnakeUi.c/.h, SnakeHelpers.h}`; TwoEleven: `main/Source/{main.cpp, TwoEleven.cpp/.h, TwoElevenLogic.c/.h, TwoElevenUi.c/.h, TwoElevenHelpers.h}`.
- **Padrões**: **lógica pura em C** (`snake_move`, `snake_grow`, `snake_spawn_food`; `twoeleven_*`), UI separada, corpo da cobra como lista ligada, recordes por dificuldade em preferences.
- **Relevância**: separação **lógica em C ↔ UI** é um bom modelo para manter o algoritmo de medição testável.

### TamaTac — `flowlab.tamatac`
- **Propósito**: bichinho virtual (Tamagotchi) com 5 atributos e envelhecimento.
- **Arquivos**: `main/Source/{main.cpp, TamaTac.h/.cpp, PetLogic.h/.cpp, PetStats.h, MainView.cpp, MenuView.cpp, ...}`.
- **Padrões**: `PetStats` (enums `LifeStage/Personality/RandomEvent`, `uint8_t` 0–100, `ageSeconds`), `PetLogic::update()` a cada 30 s com `DecayRates`, `saveState()/loadState()` persistentes, envelhecimento fora do app.
- **Relevância**: **máquina de estados persistida + tick periódico** — análogo a manter calibração/histórico entre sessões.

### Voidskim — `flowlab.voidskim`
- **Propósito**: corrida 3D de hover com pistas/naves/músicas editáveis em arquivos de texto.
- **Arquivos**: `main/Source/{main.cpp, JetConfig.hpp, JetPlatform.h, core/{Game,Race,Track,Vehicle,Sound,AIController}.cpp, render/{WorldRenderer,Draw2D}.cpp, platform/{CxxRuntime,DisplayOutput,PlatformInput}.cpp, net/Protocol.cpp}` + `JetWrappers/JetScene.cpp`.
- **Padrões**: renderizador "Jet" configurável por `#define` (`JET32_WORLD_SCALE`, `FAST_Z`, `RENDER_TILE_BUFFER`), runtime C++ próprio (`CxxRuntime`), música via Bleep.
- **Relevância**: caso extremo de **renderização 3D customizada + assets textuais** fora do LVGL.

### WebServer — `flowlab.webserver`
- **Propósito**: painel web (arquivos, apps, Wi-Fi/sistema), servindo na rede ou como AP em `http://192.168.4.1`.
- **Arquivos**: módulo `webserver-module/main/Source/{module.cpp, WebServer.cpp, Handlers.cpp, Settings.cpp, Util.cpp}` + app `webserver/main/Source/main.cpp` + `common/webserver.h`.
- **Padrões**: `Module` com símbolos `webserver_settings_load/save`, `webserver_is_enabled/set_enabled`; servidor HTTP com handlers; settings de autenticação.
- **Relevância**: modelo de **módulo + app de configuração** e de **serviço de rede com settings**.

---

## Recomendações para o app CelulaCarga

Com base nos padrões reais acima, estas são recomendações concretas e acionáveis para construir o **CelulaCarga** (leitor de célula de carga / aquisição de peso):

1. **Parta do esqueleto do HelloWorld + o modelo `Context`/`create_ext` do GPIO.** Use `app_scheduler_current_app_id()` → `app_l10n_open("flowlab.celulacarga")` → `TaskEventGroup`/`app_event_subscribe` → `window_manager_create_ext(...)` com um `Context` persistente (para sobreviver a enterramento de janela), e os callbacks `createWidgets/destroyWidgets` exatamente como em `Apps/GPIO/main/Source/main.cpp`.

2. **Amostragem periódica com histórico em anel (GPIO) + redraw throttled.** Leia o sensor num `lv_timer` (ou numa task dedicada, ver item 3), guarde as últimas N leituras num buffer circular (`Pin::history[]` em `Gpio.h`) e redesenhe o gráfico no máximo a cada ~100 ms (`MIN_DRAW_PERIOD_MS` em `Gpio.cpp`). Se o valor vir de ADC, acesse o controlador por tipo via `device_get_first_active_by_type(...)` como `gpioInit()` faz.

3. **Para leitura contínua (ex.: HX711 ou módulo serial), use o padrão produtor/consumidor do SerialConsole/GpsViewer.** Uma `tt::Thread` (ou FreeRTOS task) de leitura empurra amostras numa fila/buffer protegido por `tt::RecursiveMutex` (ou `SemaphoreHandle_t` + `ContextLock` RAII como em `AppContext.h` do GpsViewer); a UI consome via snapshot. Exponha parâmetros à task com `std::atomic` como em `TonePlayback.h`.

4. **Persistência robusta de calibração/configuração e de logs (TodoStore).** Salve calibração (fator de escala, offset/tara, unidade) via `preferences_*` em `app_paths_get_user_data_path("flowlab.celulacarga", "settings.properties", ...)` (padrão de `Gpio.cpp`/`ConnectView.cpp`), e grave logs de medição com escrita atômica `tmp + rename` e recuperação de `.tmp` (`writeFile`/`recoverTasks` em `TodoStore.cpp`). Lembre-se do limite de tamanho por arquivo.

5. **Desenhe o gráfico de peso em tempo real com a biblioteca Gfx (fora do LVGL), copiando o loop do MystifyDemo/GfxBenchmark.** Use `gfx::Target(display)` + `target.render([...](gfx::Surface& s){ ... }, gfx::Prepare::Overwrite)` e `gfx::Stats`/`dirtyPixels` para manter baixo custo. Para telas grandes, aplique `set_transform`/rotação lógica como em `UnitLcdGfxDemo`/`MystifySpiDemo`.

6. **Separe a lógica de medição da UI (Snake/TwoEleven) e use ações deferidas para operações que tocam flash/BT (MediaKeys/Clock).** Mantenha o cálculo de peso/calibração em C/C++ puro testável; widgets apenas enfileiram ações (tara/zerar/calibrar/exportar) num bit de `TaskEventGroup`, e a app task as executa — nunca faça escrita em flash/NVS na thread LVGL (pilha em PSRAM). Para feedback sonoro, use `SfxEngine` (mais leve) ou `Bleep` (música).

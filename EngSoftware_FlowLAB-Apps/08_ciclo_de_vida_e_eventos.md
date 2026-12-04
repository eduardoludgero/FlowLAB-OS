# Ciclo de Vida, Eventos e Concorrência no FlowLAB-OS

> Especialidade: ciclo de vida dos apps, modelo de eventos e concorrência.
> Fonte: código real dos apps (`FlowAPP_Hub/Apps`) e das bibliotecas (`FlowAPP_Hub/Libraries`), além dos headers do SDK FlowLAB/Tactility (extraídos de `hub/sdk/0.8.0-dev/FlowLABSDK-esp32p4.zip` para conferir as assinaturas reais).
> O app **CelulaCarga** é citado apenas como alvo (não foi lido).

---

## Visão geral

O FlowLAB-OS (rebrand do framework **Tactility**) roda cada app em uma **tarefa FreeRTOS própria**. O ponto de entrada é uma função `main(int argc, char* argv[])` (C ou C++), e o tempo de vida do app coincide com o tempo de vida dessa tarefa.

O modelo de concorrência é baseado em três pilares:

1. **Um `TaskEventGroup` por app** — um *event group* FreeRTOS em que cada fonte de eventos (fechamento do app, diálogos, eventos de driver como WiFi/GPS) "reivindica" um bit e o sinaliza para acordar a tarefa do app.
2. **UI separada da lógica** — o LVGL roda em uma tarefa própria. Os *callbacks* de widgets (que rodam na tarefa do LVGL, com o lock do LVGL já tomado) **nunca fazem trabalho pesado**: eles apenas setam um flag atômico e sinalizam um bit no `TaskEventGroup`, e a tarefa do app aplica a ação.
3. **Trabalho pesado fora da tarefa do LVGL** — leitura de sensores, I/O de arquivo, OTA, downloads e rede rodam em *tasks* dedicadas (`xTaskCreate`) ou na própria tarefa do app, trocando dados com a UI por meio de *mutex*, *filas*, *semáforos* e *atomics*.

A regra de ouro para não travar a UI, repetida em vários apps, é: **a tarefa do app bloqueia em `task_event_group_wait_any(..., portMAX_DELAY)`; os callbacks da UI nunca bloqueiam; qualquer atualização de widget fora da tarefa do LVGL passa por `lvgl_lock()`/`lv_async_call()`**.

---

## 1. O padrão de `main()` em todos os apps

O esqueleto canônico (aqui no app HelloWorld, em C) é:

```c
// FlowAPP_Hub/Apps/HelloWorld/main/Source/main.c
int main(int argc, char* argv[]) {
    AppInstanceId app_instance_id = app_scheduler_current_app_id();
    app_l10n_open("flowlab.helloworld");

    struct TaskEventGroup event_group = {0};
    task_event_group_construct(&event_group);

    struct AppEventSubscription sub = {0};
    check(app_event_subscribe(&sub, &event_group) == ERROR_NONE);

    WindowId window = window_manager_create(app_instance_id, create_widgets, NULL);

    bool should_close = false;
    while (!should_close) {
        task_event_group_wait_any(&event_group, NULL, portMAX_DELAY);

        struct AppEvent event;
        while (app_event_poll(&sub, &event) == ERROR_NONE) {
            if (event.type == APP_EVENT_CLOSE) {
                should_close = true;
            }
            if (should_close) break;
        }
    }

    window_manager_remove(window);
    check(app_event_unsubscribe(&sub) == ERROR_NONE);
    task_event_group_destruct(&event_group);

    app_l10n_close();
    return 0;
}
```

Os passos, na ordem, são sempre os mesmos:

| Ordem | Chamada | O que faz |
|---|---|---|
| 1 | `app_scheduler_current_app_id()` | Obtém o id da instância do app (necessário para janela/eventos). |
| 2 | `app_l10n_open(app_id)` (C) ou `AppL10nScope l10n(app_id)` (C++/RAII) | Abre as traduções do app. |
| 3 | `task_event_group_construct(&group)` | Inicializa o *event group* (storage do chamador, sem alocação de heap). |
| 4 | `task_event_group_claim_bit(&group, &bit)` (opcional) | Reserva um bit próprio (menu, requisição, diálogo, arquivo). |
| 5 | `app_event_subscribe(&sub, &group)` | Registra a assinatura de eventos de ciclo de vida do app no *group*. |
| 6 | `window_manager_create(...)` / `window_manager_create_ext(...)` | Cria a janela (e registra um *destroy callback*, no caso de `_ext`). |
| 7 | `while (!should_close) { task_event_group_wait_any(...); while (app_event_poll(...)) {...} }` | Laço de eventos: bloqueia até algum bit; trata `APP_EVENT_CLOSE` e bits próprios. |
| 8 | `window_manager_remove(window)` | Remove a janela. |
| 9 | `app_event_unsubscribe(&sub)` | Cancela a assinatura de eventos. |
| 10 | `task_event_group_release_bit(...)` / `task_event_group_destruct(&group)` | Libera bits reservados e destrói o *group*. |
| 11 | `app_l10n_close()` (ou o destrutor do `AppL10nScope`) | Fecha as traduções. |

### Variações reais entre apps

**C vs C++ e RAII para traduções.** O HelloWorld é o único em C (`main.c`); os demais usam `main.cpp`. O C++ prefere `AppL10nScope` (RAII), declarado como primeira linha de `main()` — ver `FlowAPP_Hub/Libraries/AppLocalisation/Include/AppLocalisation.h`:

```cpp
struct AppL10nScope {
    explicit AppL10nScope(const char* app_id) { app_l10n_open(app_id); }
    ~AppL10nScope() { app_l10n_close(); }
    // ... sem cópia
};
```

O `AppL10nScope` é usado em GpsViewer (`Main.cpp:149`), WebServer (`main.cpp:450`) e GfxBenchmark (`Main.cpp:64`); o Clock usa `app_l10n_open()`/`app_l10n_close()` explícitos (`Clock.cpp:48` e `:93`).

**Bits próprios via `task_event_group_claim_bit`.** Apps que precisam de mais de uma fonte de acordar reivindicam bits extras:

```cpp
// Clock.cpp:58
check(task_event_group_claim_bit(&eventGroup, &context.menuBit) == ERROR_NONE);
```

E, no laço, inspecionam `flags` retornado por `wait_any`:

```cpp
// Clock.cpp:72-77
uint32_t flags = 0;
task_event_group_wait_any(&eventGroup, &flags, portMAX_DELAY);
if ((flags & context.menuBit) != 0) {
    clockapp::applyMenuChoice(&context);
}
```

O WebServer reivindica **dois** bits (`requestBit` e `dialogBit`, `main.cpp:457-459`); o EspNowBridge reivindica `fileBit` dentro de `espNowBridgeInit()` (`EspNowBridge.cpp:660`).

**`window_manager_create_ext` com callback de destruição.** Apps cujo estado de UI precisa de limpeza (timers, ponteiros `lv_obj_t*`) usam a variante `_ext`:

```cpp
// Clock.cpp:63-68
WindowId window = window_manager_create_ext(
    appInstanceId, clockCreateWidgets, clockDestroyWidgets, &context);
```

`clockDestroyWidgets` apaga o `lv_timer_t*` e destrói a UI (`Clock.cpp:32-39`). O GpsViewer usa `uiCreateWidgets`/`uiDestroyWidgets` (`Main.cpp:81`); o EspNowBridge usa `espNowBridgeCreateWidgets`/`espNowBridgeDestroyWidgets` (`main.cpp:34`); o WebServer escolhe entre `createWidgets`/`createEmptyWidgets` conforme o módulo esteja disponível (`main.cpp:472`).

**Contexto alocado no heap.** Apps com estado grande o alocam fora da pilha da tarefa:

```cpp
// GpsViewer Main.cpp:151-153
// The app state is large, so it goes to external memory when there is some
auto* context = tt::newObject<AppContext>();
```

O EspNowBridge justifica o `std::make_unique<Context>()` porque *"várias tarefas de fundo (OTA, espera de transporte, callback WiFi) mantêm um `Context*` bruto durante toda a vida da instância"* (`EspNowBridge/main.cpp:20-23`).

**Laço que faz trabalho útil a cada acordar.** O GpsViewer não fica apenas esperando eventos: ele faz *poll* do GPS com timeout curto, depois drena eventos:

```cpp
// GpsViewer Main.cpp:83-132
bool close = false;
while (!close) {
    gps.poll(context, POLL_MS, recorder);   // POLL_MS = 50

    struct AppEvent event;
    while (app_event_poll(&appEvents, &event) == ERROR_NONE) {
        if (event.type == APP_EVENT_CLOSE) close = true;
    }
    // ... aplica requests atômicas vindas da UI (gravar settings, iniciar/parar gravação)
}
```

### Padrão reutilizável: "esperar diálogo fechar" (GfxBenchmark)

O GfxBenchmark mostra um padrão completo de diálogo bloqueante usando bits próprios, presente também em Doom, Voidskim, MystifyDemo, MystifySpiDemo e UnitLcdGfxDemo:

```cpp
// GfxBenchmark Main.cpp:25-59
struct DialogState {
    TaskEventGroup eventGroup {};
    uint32_t closedBit = 0;
} state;
task_event_group_construct(&state.eventGroup);
check(task_event_group_claim_bit(&state.eventGroup, &state.closedBit) == ERROR_NONE);
AppEventSubscription subscription {};
check(app_event_subscribe(&subscription, &state.eventGroup) == ERROR_NONE);
const WindowId window = window_manager_create(appInstanceId, [](lv_obj_t*, void*) {}, nullptr);

window_manager_alert_dialog(appInstanceId, tr("Error"), message, buttons, 1,
    [](int32_t, void* userData) {
        auto* s = static_cast<DialogState*>(userData);
        task_event_group_signal(&s->eventGroup, s->closedBit);
    }, &state);

bool done = false;
while (!done) {
    uint32_t flags = 0;
    task_event_group_wait_any(&state.eventGroup, &flags, portMAX_DELAY);
    done = (flags & state.closedBit) != 0;
    AppEvent event {};
    while (app_event_poll(&subscription, &event) == ERROR_NONE) {
        if (event.type == APP_EVENT_CLOSE) done = true;
    }
}
window_manager_remove(window);
```

O botão do diálogo sinaliza `closedBit`; o laço também trata `APP_EVENT_CLOSE` para o caso de o app ser fechado enquanto o diálogo está aberto.

---

## 2. APIs do framework usadas

Os apps incluem os headers abaixo. As descrições combinam os headers reais do SDK (em `Modules/app-module/include`, `Libraries/FlowLABKernel/include`, `Modules/lvgl-window-manager-module/include`, `Modules/lvgl-module/include`) com o uso observado nos apps.

### `app/event.h` — eventos de ciclo de vida

```c
enum AppEventType {
    APP_EVENT_RESULT, // struct AppResultEventData (resultado de app filho)
    APP_EVENT_CLOSE,  // sem dados - encerrar agora, permanentemente
    APP_EVENT_SIGNAL, // struct AppSignalEventData (número de sinal POSIX)
};

struct AppEvent {
    enum AppEventType type;
    uint64_t timestamp;                 // carimbado por app_event_emit()
    union { struct AppResultEventData result; struct AppSignalEventData signal; };
};
```

- `app_event_subscribe(sub, event_group)` — registra a assinatura para a instância atual; guarda o bit a ser OR-ado no `wait`. A fila interna é FIFO com capacidade `APP_EVENT_QUEUE_CAPACITY = 4` (o header explica que o *scheduler* é o único emissor e serializa as transições, então não há estouro realista).
- `app_event_poll(sub, &event)` — **não bloqueia**; retorna `ERROR_NONE` com um evento ou `ERROR_TIMEOUT` se nada estiver enfileirado. É sempre usado **depois** de `task_event_group_wait_any()` acordar.
- `app_event_unsubscribe(sub)` — remove a assinatura.
- `app_event_emit_close(instance_id)` — emite `APP_EVENT_CLOSE`. **É assim que o botão "voltar/fechar" de um app se encerra**, em vez de chamar `window_manager_remove` diretamente do callback:

```cpp
// Clock/ClockUi.cpp:109-112
void onClose(lv_event_t* event) {
    auto* context = static_cast<Context*>(lv_event_get_user_data(event));
    app_event_emit_close(context->appInstanceId);
}
```

O mesmo padrão aparece em Calendar (`CalendarApp.cpp:189`), GPIO (`Gpio.cpp:415`), WebServer (`main.cpp:136`), GpsViewer (`Ui.cpp:375` e `:651`), Tone (`ToneUi.cpp:273`), TodoList, Screensaver e SatelliteTracker.

### `app/instance.h` — tipos básicos

```c
typedef uint32_t AppInstanceId;   // 0 nunca é um id válido
typedef enum {
    APP_INSTANCE_STATE_STARTING, APP_INSTANCE_STATE_ACTIVE,
    APP_INSTANCE_STATE_STOPPING, APP_INSTANCE_STATE_STOPPED,
} AppInstanceState;
```

### `app/scheduler.h` — agendamento de instâncias

- `app_scheduler_current_app_id()` — retorna o id da instância cuja tarefa está chamando (armazenado em *thread-local storage*); é a primeira chamada de todo `main()`.
- `app_scheduler_exit_current(status)` — encerra a instância como se `main()` tivesse retornado `status`.
- `app_scheduler_set_task_hook(hook)` — registra um gancho chamado no início/fim da tarefa de cada instância.

### `app/manager.h` — registro de manifests/pacotes

Gerencia o catálogo de apps: `app_manager_add/remove/find_manifest`, `app_manager_add_package`, `app_manager_for_each_manifest`, `app_manager_stop(instance_id)` (emite `APP_EVENT_CLOSE` e aguarda a tarefa sair), `app_manager_get_state`, `app_manager_is_running`.

Nos apps em si o `app/manager.h` costuma ser apenas incluído (ex.: `HelloWorld/main.c:4`) sem chamadas diretas; o uso real de `app_manager_for_each_manifest`/`app_manager_find_manifest` está no **módulo do WebServer**, para listar e abrir apps via HTTP:

```cpp
// WebServer/webserver-module/main/Source/Handlers.cpp:479, 535
app_manager_for_each_manifest([](const AppManifest* manifest, void* context) { ... });
if (app_manager_find_manifest(appId.c_str(), &manifest) != ERROR_NONE) { ... }
```

### `app/start.h` — iniciar outros apps

`app_start_context_from_id(id, &ctx)` + `app_start_with_context(&ctx, &instance_id)` é a forma atual de abrir outro app (ex.: abrir o gerenciador de Wi-Fi a partir do Clock, `ClockUi.cpp:137-143`, e abrir as configurações de localização a partir do GpsViewer, `Main.cpp:121-127`). As funções `app_start()`, `app_start_for_result()` e `app_start_with_streams()` estão marcadas `[[deprecated]]` no header. `app_start_for_result()` descreve o contrato de resultado: quando a tarefa do app filho sai, um `APP_EVENT_RESULT` é entregue ao app pai.

### `app/paths.h` — caminhos do app

- `app_paths_get_user_data_directory(app_id, out, size)` — diretório de dados que sobrevive a upgrades de SO (usado pelo GpsViewer para settings e logs, `Main.cpp:159`).
- `app_paths_get_assets_path(app_id, child, out, size)` — caminho de um asset do pacote (usado pelo EspNowBridge para o firmware "bundled", `EspNowBridge.cpp:585`, e pelo AppLocalisation para a pasta `lang`).
- `app_paths_get_assets_directory`, `app_paths_get_install_directory`, `app_paths_get_user_data_path`.

### `tactility/check.h` — asserção fatal

```c
#define CHECK_NO_MSG(condition) \
    do { if (!(condition)) { LOG_E("Error", "Check failed: %s\n\tat %s:%d", #condition, __FILE__, __LINE__); __crash(); } } while (0)
```

`check(expr)` (e `check(expr, msg)`) **derruba o processo** (`__crash()`) se a condição falhar. Nos apps é usado para condições "sem as quais não dá para continuar" — por exemplo, `check(app_event_subscribe(...) == ERROR_NONE)` (HelloWorld, Clock, EspNowBridge, WebServer). **Não** é um retorno de erro gracioso.

### `tactility/concurrent/task_event_group.h` — o coração da espera de eventos

`TaskEventGroup` é um *event group* FreeRTOS com uma camada de "reivindicação de bit" para que fontes de eventos de camadas diferentes (kernel, firmware, app) compartilhem um grupo sem conhecer os bits umas das outras:

```c
struct TaskEventGroup {
    uint32_t claimed_bits;
    struct { EventGroupHandle_t handle; struct Mutex bit_mutex; } internal;
};

void     task_event_group_construct(struct TaskEventGroup* group);   // sem alocação de heap
void     task_event_group_destruct(struct TaskEventGroup* group);
error_t  task_event_group_claim_bit(struct TaskEventGroup* group, uint32_t* out_bit); // retorna máscara de 1 bit
void     task_event_group_release_bit(struct TaskEventGroup* group, uint32_t bit);
error_t  task_event_group_signal(struct TaskEventGroup* group, uint32_t bit);          // ISR-safe
error_t  task_event_group_wait(struct TaskEventGroup* group, uint32_t mask, bool await_all, uint32_t* out_flags, TickType_t timeout);
error_t  task_event_group_wait_any(struct TaskEventGroup* group, uint32_t* out_flags, TickType_t timeout);
```

Pontos importantes observados no código real:
- `wait_any` espera **todos os bits atualmente reivindicados** (snapshot no momento da chamada) — por isso os apps não precisam montar a máscara manualmente.
- `claim_bit` **sempre começa com o bit limpo** (não sinalizado), e `release_bit` limpa o bit antes de devolvê-lo, para um sinal não drenado não acordar o próximo reclamante.
- `signal` é **ISR-safe**, então pode ser chamado de callbacks e (potencialmente) de ISRs.

### `lvgl_window_manager/window_manager.h` — pilha de janelas

- `window_manager_create(app_instance_id, create_widgets, user_data)` e `window_manager_create_ext(..., destroy_widgets, user_data)` — criam a janela no topo da pilha. **Só a janela do topo tem widgets vivos**; uma janela enterrada por outra (ex.: um diálogo/modal) tem seus widgets destruídos e é reconstruída (`create_widgets` é chamado de novo) quando volta ao topo.
- `window_manager_remove(id)` — remove a janela (não necessariamente a do topo) e reconstrói a que ficou por cima.
- `WindowCreateWidgetsFn`/`WindowDestroyWidgetsFn` — **rodam na tarefa do LVGL, com o lock do LVGL já tomado**. Os headers advertem explicitamente: **não** chamar nenhuma API do window-manager nem adquirir outros locks dentro desses callbacks (deadlock). É por isso que `espNowBridgeDestroyWidgets` só faz `ctx->isShown = false` (`EspNowBridge.cpp:739-745`):

```cpp
void espNowBridgeDestroyWidgets(void* userData) {
    auto* ctx = static_cast<Context*>(userData);
    // Só toca memória que não precisa de outra sincronização
    ctx->isShown = false;
}
```

- Estados `WINDOW_STATE_GRANTED` (topo, widgets vivos) e `WINDOW_STATE_REVOKED` (enterrada ou removida).

### `lvgl_window_manager/dialog.h` — diálogos modais

`window_manager_alert_dialog`, `window_manager_input_dialog`, `window_manager_selection_dialog`, `window_manager_file_dialog`, `window_manager_progress_dialog`, etc. Todos são **não bloqueantes** (podem ser chamados de callbacks LVGL) e **rodam em uma tarefa própria**; o *result callback* é chamado nessa tarefa **sem o lock do LVGL tomado**, podendo fazer trabalho lento. Isso motiva o padrão do Clock:

```cpp
// Clock/ClockUi.cpp:116-121
void onMenuClosed(int32_t item, void* userData) {
    // Tratado na tarefa do app, porque a pilha da tarefa do diálogo é pequena
    auto* context = static_cast<Context*>(userData);
    context->menuChoice = item;
    task_event_group_signal(context->eventGroup, context->menuBit);
}
```

O diálogo de **progresso** (`window_manager_progress_dialog` + `_set_progress`/`_set_title`/`_close`) é a ferramenta oficial para "operação longa com cancelamento", e as variantes `_set_*`/`_close` usam só o lock do LVGL (podem ser chamadas de qualquer tarefa).

### `lvgl/lvgl.h` (módulo LVGL) e `lv_async_call`

```c
void lvgl_lock(void);                    // lock recursivo do LVGL
bool lvgl_try_lock(uint32_t timeout);    // tenta por `timeout` ticks
void lvgl_unlock(void);
void lvgl_run_on_task(void (*fn)(void*), void* arg);
```

Qualquer chamada a API LVGL fora da tarefa do LVGL deve estar sob `lvgl_lock()`/`lvgl_unlock()` (ou `lvgl_try_lock`). Para "empurrar" trabalho para a tarefa do LVGL sem segurar o lock, os apps usam `lv_async_call` (API do LVGL puro), como o EspNowBridge faz em `dispatchToUi()` (ver §3.3).

---

## 3. Timers, threads/tasks em segundo plano e troca de dados com a UI

### 3.1 Timers de UI (`lv_timer_create`)

Para atualização periódica **na própria tarefa do LVGL** (sem tarefas extras), os apps criam um `lv_timer_t` no `create_widgets` e o apagam no `destroy_widgets`:

```cpp
// Clock.cpp:21-39
void onRefresh(lv_timer_t* timer) {
    auto* context = static_cast<clockapp::Context*>(lv_timer_get_user_data(timer));
    clockapp::refreshClock(context);
}
void clockCreateWidgets(lv_obj_t* parent, void* userData) {
    clockapp::buildUi(context, parent);
    context->timer = lv_timer_create(onRefresh, REFRESH_PERIOD_MS, context); // 1000 ms
}
void clockDestroyWidgets(void* userData) {
    if (context->timer != nullptr) { lv_timer_delete(context->timer); context->timer = nullptr; }
    clockapp::destroyUi(context);
}
```

O GpsViewer faz o mesmo para redesenhar as abas (`Ui.cpp:788`: `ui.timer = lv_timer_create(onTimer, REFRESH_MS, &ui)`). Outros exemplos: `ToneUi.cpp:801`, `MediaKeys.cpp:520`, `Calendar/CalendarApp.cpp:611`, `SatelliteTracker.cpp:614`, `GPIO/Gpio.cpp:614`, `AirMouse.cpp:576/677`. É a forma **recomendada** de atualizar a UI a uma taxa fixa, pois o timer roda com o lock do LVGL já tomado.

### 3.2 GpsViewer — fila + mutex + task leitora (o modelo de referência para leitura contínua)

O GpsViewer é o exemplo mais completo de "sensor contínuo sem travar a UI". A arquitetura tem três atores:

**a) Task leitora dedicada** que drena o driver GPS e publica em uma fila:

```cpp
// GpsViewer/Sources.cpp:13-18, 161-190
constexpr int QUEUE_LENGTH = 48;
constexpr uint32_t READER_IDLE_MS = 100;
constexpr uint32_t READER_STACK_SIZE = 3072;
// Acima da thread do driver GPS (THREAD_PRIORITY_HIGH=5) p/ nenhum evento ser sobrescrito
constexpr UBaseType_t READER_PRIORITY = 6;

void GpsSource::start(AppContext& appContext, TaskEventGroup* eventGroup) {
    context = &appContext;
    locationSubscribed = location_subscribe(&location, eventGroup, "GPS Viewer") == ERROR_NONE;
    if (queue == nullptr) queue = xQueueCreate(QUEUE_LENGTH, sizeof(QueuedEvent));
    stopRequested.store(false);
    xTaskCreate(readerMain, "gpsviewer_rx", READER_STACK_SIZE, this, READER_PRIORITY, &reader);
}

void GpsSource::readerLoop() {
    while (!stopRequested.load()) {
        // tenta conectar, depois:
        gps_event_await(device, &subscription, pdMS_TO_TICKS(READER_IDLE_MS));
        QueuedEvent queued;
        if (toGnssEvent(event, queued.event)) {
            queued.atMs = get_millis();
            queued.session = session;
            xQueueSend(queue, &queued, 0); // fila cheia => descarta o evento
        }
    }
}
```

**b) Tarefa do app** consome a fila no laço principal com *timeout* curto (o `POLL_MS = 50` que já vimos):

```cpp
// GpsViewer/Sources.cpp:192-216
void GpsSource::poll(AppContext& appContext, uint32_t timeoutMs, Recorder& recorder) {
    QueuedEvent queued;
    if (xQueueReceive(queue, &queued, pdMS_TO_TICKS(timeoutMs)) != pdTRUE) return;
    int handled = 0;
    do {
        {
            ContextLock lock(appContext);
            if (queued.session == appContext.session) appContext.model.onEvent(queued.event, queued.atMs);
        }
        recorder.write(queued.event, queued.atMs);
        handled++;
    } while (handled < QUEUE_LENGTH && xQueueReceive(queue, &queued, 0) == pdTRUE);
}
```

**c) Estado compartilhado protegido por mutex + atomics para comandos UI→app.** O `AppContext` separa claramente o que é protegido por mutex do que é atômico:

```cpp
// GpsViewer/AppContext.h:40-62
struct AppContext {
    AppInstanceId appInstanceId = 0;
    char dataDirectory[PATH_LENGTH] = "";
    SemaphoreHandle_t mutex = nullptr;   // protege tudo até o fim deste bloco
    GnssModel model; Settings settings; SourceStatus status; uint32_t session;
    char receiverName[32]; bool recording; char recordingName[40]; uint32_t recordedLines;

    std::atomic<uint32_t> requests {0};        // bits REQUEST_* setados pela UI
    std::atomic<uint32_t> recordingToggles {0}; // cada press alterna gravação
    UiState* ui = nullptr;                      // apenas thread LVGL
};

class ContextLock {
public:
    explicit ContextLock(AppContext& context) : context(context) { xSemaphoreTake(context.mutex, portMAX_DELAY); }
    ~ContextLock() { xSemaphoreGive(context.mutex); }
    // sem cópia
};
```

- A **UI** escreve comandos com `fetch_or` atômico (sem lock) e lê o estado com `ContextLock` (`Ui.cpp:792-806`).
- A **tarefa do app** coleta os comandos com `exchange(0)` e os aplica (`Main.cpp:100-120`), e grava o estado de volta sob `ContextLock`.

**O Recorder roda na tarefa do app** (não numa task própria) e faz I/O **em lote**, para manter o barramento SD/SPI quieto:

```cpp
// GpsViewer/Recorder.cpp:17-18, 74-90
constexpr uint32_t FLUSH_INTERVAL_MS = 2000; // poucos writes maiores mantêm SD/SPI quietos
constexpr size_t MAX_LINE = 128;

void Recorder::write(const GnssEvent& event, uint32_t nowMs) {
    if (sizeof(buffer) - used < MAX_LINE) flush();
    const size_t length = formatNmeaLine(event, buffer + used, sizeof(buffer) - used);
    if (length > 0) { used += length; lines++; }
    if (nowMs - flushedAtMs >= FLUSH_INTERVAL_MS) { flush(); flushedAtMs = nowMs; }
}
void Recorder::flush() {
    fwrite(buffer, 1, used, file); fflush(file);
    fsync(fileno(file)); // FAT só consolida no sync => log sobrevive a crash/power loss
    used = 0;
}
```

### 3.3 EspNowBridge — tasks de trabalho + atomics + semáforo + `lv_async_call`

O EspNowBridge é o exemplo mais sofisticado de **tarefa de longa duração** (OTA do coprocessador) com UI responsiva. O `Context` é alocado no heap e tem:

```cpp
// EspNowBridge.h:51-64
std::atomic<bool> isShown{false};            // widgets existem?
TaskHandle_t updateTask = nullptr;
std::atomic<int> outstandingTasks{0};         // tarefas de fundo vivas
SemaphoreHandle_t taskDoneSemaphore = nullptr; // binário, p/ teardown esperar
std::optional<AutoScanPauseGuard> heldAutoScanPauseGuard;
```

E um ponteiro estático `std::atomic<Context*> liveInstance{nullptr}` para saber se a instância ainda é a atual (`EspNowBridge.cpp:209`).

**a) Lançar a task de OTA e esperar a conclusão:**

```cpp
// EspNowBridge.cpp:534-553
static void updateTaskEntry(void* arg) {
    auto* ctx = static_cast<Context*>(arg);
    performUpdate(ctx, ctx->pendingUpdateFilePath);
    ctx->updateTask = nullptr;
    if (ctx->outstandingTasks.fetch_sub(1) == 1 && ctx->taskDoneSemaphore != nullptr)
        xSemaphoreGive(ctx->taskDoneSemaphore);
    vTaskDelete(nullptr);
}
static void startUpdateTask(Context* ctx, const std::string& filePath) {
    ctx->outstandingTasks.fetch_add(1);
    if (xTaskCreate(updateTaskEntry, "espnow_bridge_ota", UPDATE_TASK_STACK_SIZE / sizeof(StackType_t),
                    ctx, tskIDLE_PRIORITY + 1, &ctx->updateTask) != pdPASS)
        ctx->outstandingTasks.fetch_sub(1);
}
```

**b) Publicar progresso na UI sem segurar o lock do LVGL por muito tempo.** `dispatchToUi()` encapsula o `lv_async_call`, protegendo-o com `lvgl_try_lock` (porque `lv_async_call` em si é uma operação LVGL):

```cpp
// EspNowBridge.cpp:273-311
static void dispatchToUi(Context* ctx, void (*work)(Context&, void*), void* context, void (*freeContext)(void*)) {
    auto* payload = new UiDispatchPayload{ctx, work, context, freeContext};
    bool locked = lvgl_try_lock(LVGL_DEFAULT_LOCK_TIME); // 500 ticks
    if (!locked) { if (freeContext) freeContext(context); delete payload; return; }
    lv_result_t result = lv_async_call([](void* userData) {
        auto* p = static_cast<UiDispatchPayload*>(userData);
        if (liveInstance.load() == p->instance && p->instance->isShown.load())
            p->work(*p->instance, p->context);
        if (p->freeContext) p->freeContext(p->context);
        delete p;
    }, payload);
    lvgl_unlock();
    ...
}
```

O comentário do código explica que **sem esse lock, a maioria das chamadas a `lv_async_call` se perdia** numa corrida com a tarefa do LVGL. O `isShown` é checado **duas vezes** (no despacho e de novo na tarefa do LVGL) para não tocar `lv_obj_t*` já destruídos.

**c) Ritmo do loop de OTA** (evita saturar o barramento e a UI):

```cpp
// EspNowBridge.cpp:459-474
vTaskDelay(pdMS_TO_TICKS(5));           // ritmo: SDIO só retenta 2x sem backoff
// só toca o LVGL a cada 1% (não a cada chunk de 1500 bytes)
int percent = (int)((sent * 100) / firmwareSize);
if (percent != lastReportedPercent) {
    dispatchToUi(ctx, workSetProgress, new int(percent), freeInt);
    lastReportedPercent = percent;
}
```

**d) Eventos de driver (WiFi) integrados ao mesmo `TaskEventGroup`.** A assinatura de eventos WiFi entra no *group* do app; a tarefa do app drena os eventos no laço:

```cpp
// EspNowBridge.cpp:657-671, 621-629
void espNowBridgeInit(Context* ctx, TaskEventGroup* eventGroup) {
    ctx->taskDoneSemaphore = xSemaphoreCreateBinary();
    ctx->eventGroup = eventGroup;
    check(task_event_group_claim_bit(eventGroup, &ctx->fileBit) == ERROR_NONE);
    liveInstance = ctx;
    Device* wifiDevice = nullptr;
    if (device_get_first_by_type(&WIFI_TYPE, &wifiDevice) == ERROR_NONE) {
        if (wifi_event_subscribe(wifiDevice, &ctx->wifiEventSub, eventGroup) == ERROR_NONE) {
            ctx->wifiDevice = wifiDevice;
        } ...
    }
}
void espNowBridgeProcessWifiEvents(Context* ctx) {
    while (wifi_event_poll(&ctx->wifiEventSub, &event) == ERROR_NONE) handleWifiEvent(ctx, event);
}
```

**e) Teardown ordenado para evitar *use-after-free*.** O `main()` deixa claro que é preciso cancelar a assinatura WiFi antes de destruir o *group*, e `espNowBridgeTeardown()` espera as tarefas de fundo terminarem:

```cpp
// EspNowBridge/main.cpp:62-67
window_manager_remove(window);
check(app_event_unsubscribe(&sub) == ERROR_NONE);
espNowBridgeTeardown(ctx.get());   // desinscreve WiFi ANTES de destruir o group
task_event_group_destruct(&event_group);

// EspNowBridge.cpp:756-781
void espNowBridgeTeardown(Context* ctx) {
    ctx->isShown = false;
    task_event_group_release_bit(ctx->eventGroup, ctx->fileBit);
    if (ctx->wifiDevice != nullptr) { wifi_event_unsubscribe(...); device_put(...); }
    liveInstance = nullptr;        // tarefas ainda rodando saem no próximo check
    while (ctx->outstandingTasks.load() > 0) {          // espera tarefas de fundo
        if (ctx->taskDoneSemaphore != nullptr) xSemaphoreTake(ctx->taskDoneSemaphore, pdMS_TO_TICKS(1000));
    }
    if (ctx->taskDoneSemaphore != nullptr) vSemaphoreDelete(ctx->taskDoneSemaphore);
}
```

### 3.4 WebServer — módulo com servidor em segundo plano + atomics + lock do LVGL

O WebServer é dividido em **dois pacotes**: o módulo (`webserver-module`) e o app (`webserver`). O app resolve as funções do módulo **em tempo de execução** (não linkadas), para poder abrir mesmo sem o módulo e avisar o usuário:

```cpp
// WebServer/webserver/main/Source/main.cpp:44-51, 89-117
struct ModuleApi {
    decltype(&webserver_settings_load) loadSettings = nullptr;
    ...
    Module* module = nullptr;
};
bool acquireModule(ModuleApi& api) {
    // resolve cada símbolo global via module_resolve_symbol_global_get(...)
}
```

O módulo expõe os símbolos e gerencia o `HttpServer` (que roda em uma thread própria, `stack_size = 8192`):

```cpp
// WebServer/webserver-module/main/Source/module.cpp:41-56, 13-20
static const ModuleSymbol symbols[] = {
    DEFINE_MODULE_SYMBOL(webserver_settings_load),
    DEFINE_MODULE_SYMBOL(webserver_settings_save),
    DEFINE_MODULE_SYMBOL(webserver_is_enabled),
    DEFINE_MODULE_SYMBOL(webserver_set_enabled),
    MODULE_SYMBOL_TERMINATOR
};
static Module module = { .name = "webserver", .start = start, .stop = stop, .symbols = symbols, ... };

// WebServer.cpp:106-124
HttpServerConfig config { .port = settings.port, .address = "0.0.0.0",
                          .stack_size = 8192, .handlers = handlers, ... };
state->server = http_server_alloc(&config);
http_server_start(state->server);
```

O app troca comandos com a UI via **atomics** e aplica o trabalho lento na tarefa do app, **sem o lock do LVGL**:

```cpp
// WebServer/main/Source/main.cpp:60-71
struct Context {
    ...
    std::atomic<int32_t> enableRequest { REQUEST_NONE }; // ligar o servidor demora
    WebServerSettings settings {}; bool changed = false; // escritos pela task do app E por callbacks LVGL, sob lock LVGL
    std::atomic<bool> refreshAddress { false };          // chips de modo => aplicado pela task do app
    uint32_t requestBit = 0; uint32_t dialogBit = 0;
};
```

O callback do switch **não liga o servidor**; ele apenas seta o atômico e sinaliza:

```cpp
// WebServer/main/Source/main.cpp:139-145
void onEnableSwitch(lv_event_t* event) {
    auto* ctx = static_cast<Context*>(lv_event_get_user_data(event));
    const bool enabled = lv_obj_has_state(ctx->enableSwitch, LV_STATE_CHECKED);
    setHidden(ctx->urlCard, !enabled);
    ctx->enableRequest = enabled ? REQUEST_ENABLE : REQUEST_DISABLE;
    task_event_group_signal(ctx->eventGroup, ctx->requestBit);
}
```

A tarefa do app aplica depois de acordar:

```cpp
// WebServer/main/Source/main.cpp:488-494
const int32_t request = ctx.enableRequest.exchange(REQUEST_NONE);
if (request != REQUEST_NONE && moduleAvailable) applyEnableRequest(&ctx, request == REQUEST_ENABLE);
if (ctx.refreshAddress.exchange(false) && moduleAvailable) refreshAddress(&ctx);
```

E `applyEnableRequest` mostra o padrão de "copiar sob lock, fazer o lento sem lock, reaplicar sob lock":

```cpp
// WebServer/main/Source/main.cpp:416-445
void applyEnableRequest(Context* ctx, bool enabled) {
    WebServerSettings settings;
    lvgl_lock();
    ctx->settings.enabled = enabled; ctx->accessPointChanged = false;
    settings = ctx->settings;
    lvgl_unlock();

    ctx->api.saveSettings(&settings);   // pode falhar, sem lock
    ctx->api.setEnabled(enabled);        // "leva um tempo" => fora do lock LVGL
    const bool running = ctx->api.isEnabled();
    const std::string address = running ? getAddress(settings) : "Disabled";

    lvgl_lock();
    ctx->address = address;
    if (ctx->urlLabel != nullptr) lv_label_set_text(ctx->urlLabel, ctx->address.c_str());
    ...
    lvgl_unlock();
}
```

O `refreshAddress` também toma/release o lock do LVGL em torno das leituras de widgets, mas consulta o dispositivo Wi-Fi (`getAddress`) **fora** do lock (`main.cpp:401-414`).

### 3.5 Outros exemplos do mesmo padrão (resumo)

- **SatelliteTracker** — `Downloads.cpp` implementa um `Downloader` com `std::deque` protegido por `xSemaphoreCreateMutex()` e um `wakeBit` no *group*; a task do app faz `http_download_poll` e sinaliza o bit quando o download termina. O `SatelliteTracker.cpp` agrupa "trabalhos pesados" (busca de passagens, salvamento em disco, download de TLE) em bits `taskWork`, aplicados pela task do app **fora do lock LVGL** (`satelliteTrackerDoTaskWork`, linhas 364-380), com `lvgl_lock()`/`lvgl_unlock()` só nos trechos que tocam o modelo/UI.
- **Doom** — fila `xQueueCreate(32, sizeof(DoomKeyEvent))` para teclado; task de áudio pinada por núcleo com semáforos binários de parada; a task principal do jogo usa `xTaskCreatePinnedToCoreWithCaps` com fallback de RAM interna→SPIRAM→`xTaskCreate` (`Application.cpp:49-61`).
- **Maps** — dezenas de tasks (`IoTask`, `TileWorker`, `Downloader`, `SearchTask`, `Navigator`, `ElevationJob`, `GpxImport`...) com `xSemaphoreCreateCounting`, pinagem por núcleo e `MALLOC_CAP_SPIRAM`; é o app mais "multi-thread" do hub.
- **Tone** — `xSemaphoreCreateMutex()` para `playbackGate`/`lifecycleMutex` e uma task de reprodução (`TonePlayback.cpp:169`).
- **MediaKeys** — fila `xQueueCreate` + `xSemaphoreCreateBinary` (`workerDone`) + task `mediakeys_bt` para comandos Bluetooth (`MediaKeys.cpp:452-455`).
- **Voidskim/MystifySpiDemo/Doom** — o mesmo "task de render + semáforos de conclusão" com pinagem por núcleo.

**Padrão comum de troca de dados UI↔task** (síntese):

| Direção | Mecanismo observado |
|---|---|
| UI → task do app | `std::atomic` setado no callback + `task_event_group_signal(bit)` |
| Task do app → UI | `lvgl_lock()`/`lvgl_unlock()` (direto) ou `lv_async_call` (empurra para a tarefa LVGL) |
| Driver/sensor → task do app | `xQueue` + assinatura de eventos do driver no `TaskEventGroup` |
| Estado compartilhado | `xSemaphoreCreateMutex` (RAII `ContextLock`) para structs; atomics para flags |
| Encerramento de task | flag atômica `stopRequested` + espera (`readerDone`, `outstandingTasks` + semáforo) |

---

## 4. Como evitar travar a UI durante operações longas

As lições extraídas do código real:

1. **Callbacks de LVGL nunca bloqueiam.** Um `onClick`/`onSwitch` apenas lê o estado do widget, seta um `std::atomic` e faz `task_event_group_signal(...)`. Ex.: `onEnableSwitch` do WebServer, `onMenuClosed` do Clock.

2. **Trabalho lento fica na tarefa do app ou em task dedicada, fora do lock do LVGL.** O `applyEnableRequest` do WebServer copia o estado sob lock, faz `setEnabled()`/`saveSettings()` sem lock e reaplica. O `performUpdate` do EspNowBridge roda inteiro numa task de OTA. O `searchPasses` do SatelliteTracker roda "sem o lock LVGL" por levar segundos (`SatelliteTracker.cpp:344`).

3. **Atualizações de widget vindas de outras tasks usam `lv_async_call`/`lvgl_lock`.** O `dispatchToUi` do EspNowBridge protege `lv_async_call` com `lvgl_try_lock`; o `refreshAddress` do WebServer usa `lvgl_lock()`/`lvgl_unlock()` em volta das mudanças de widget.

4. **I/O em lote e com ritmo.** O `Recorder` do GpsViewer acumula em buffer e faz `flush`+`fsync` a cada 2 s (ou quando o buffer enche), mantendo o SD/SPI quieto. O OTA do EspNowBridge faz `vTaskDelay(5ms)` entre chunks e só reporta progresso a cada 1%.

5. **Estado grande vai para o heap (RAM externa).** GpsViewer usa `tt::newObject<AppContext>()`; EspNowBridge usa `std::make_unique<Context>()`; tasks pesadas usam `xTaskCreatePinnedToCoreWithCaps` com `MALLOC_CAP_SPIRAM`.

6. **Diálogo de progresso para operações longas com cancelamento.** `window_manager_progress_dialog` + `window_manager_progress_dialog_set_progress/set_title/close` (essas chamadas usam só o lock LVGL, seguras de qualquer tarefa).

7. **`check()` derruba o app.** É reservado para condições "sem as quais não dá para continuar"; erros recuperáveis devem usar os retornos `error_t` (ex.: `window_manager_alert_dialog` retorna `ERROR_RESOURCE_BUSY` se já houver diálogo — o GfxBenchmark trata isso com `result != ERROR_NONE`).

8. **Sempre encerrar em ordem:** sinalizar parada → esperar a task de fundo terminar → liberar fila/semáforo → `app_event_unsubscribe` → cancelar assinaturas de driver **antes** de `task_event_group_destruct` → `window_manager_remove` → `app_l10n_close`.

---

## Recomendações para o app CelulaCarga

Com base nos padrões acima, para a leitura contínua da célula de carga sem bloquear a UI:

1. **Siga o esqueleto canônico de `main()`.** Copie o formato de `HelloWorld/main.c` (versão C) ou `Clock.cpp` (C++): `app_scheduler_current_app_id()` → `app_l10n_open`/`AppL10nScope` → `task_event_group_construct` → `app_event_subscribe` → `window_manager_create_ext` (com *destroy callback*) → `while(!should_close){ task_event_group_wait_any(...); while(app_event_poll(...)){ ...APP_EVENT_CLOSE... } }` → `window_manager_remove` → `app_event_unsubscribe` → `task_event_group_destruct` → `app_l10n_close`.

2. **Amostre a célula de carga em uma task dedicada (ou timer), nunca na thread LVGL nem no laço de espera.** Replique o `GpsSource` do GpsViewer: uma task `xTaskCreate` (ex.: `"celulacarga_rx"`) com `stopRequested` atômico que lê o sensor (HX711/SPI/ADC) em intervalos fixos e publica cada leitura em uma `xQueueCreate`. Um `lv_timer_create` na UI (como o `onRefresh` do Clock, 1000 ms) lê o último valor e atualiza o rótulo — a UI nunca toca o hardware diretamente.

3. **Separe estado compartilhado com mutex + atomics, no padrão `AppContext`/`ContextLock` do GpsViewer.** Crie um `Context` com `SemaphoreHandle_t mutex` protegendo o "valor filtrado/tara/calibração/unidade" e `std::atomic<uint32_t> requests` para comandos vindos da UI (tara, zerar, calibrar, iniciar/parar). Callbacks da UI fazem `fetch_or` no atômico + `task_event_group_signal(requestBit)`; a task do app aplica com `exchange(0)`.

4. **Mantenha a leitura em ritmo constante e filtre na task, não na UI.** Use um timer periódico (software timer FreeRTOS ou `vTaskDelay` com período fixo) para a taxa de amostragem, e aplique média móvel/descartes na própria task amostradora. Publique na fila/estado só quando o valor mudar acima de um *threshold*, para reduzir *redraws* do LVGL (espelho do `Recorder::flush` a cada 2 s e do reporte de progresso a cada 1% do EspNowBridge).

5. **Não bloqueie em I/O ou em leituras lentas do sensor dentro de callbacks ou sob `lvgl_lock`.** Se a leitura exigir N amostras para média (dezenas de ms), faça isso na task amostradora e exponha apenas o resultado via fila/snapshot. Se precisar calibrar com várias leituras, use `window_manager_progress_dialog` (como documentado) e atualize via `_set_progress`/`_set_title` a partir da task.

6. **Faça teardown ordenado para evitar *use-after-free*.** Sinalize `stopRequested = true`, espere a task amostradora confirmar (`readerDone`/semáforo binário como em `GpsSource::stop` e `EspNowBridge::outstandingTasks`), então apague a fila/mutex, `app_event_unsubscribe`, `window_manager_remove`, libere bits próprios (`task_event_group_release_bit`) e `task_event_group_destruct`, por fim `app_l10n_close` — exatamente a ordem usada pelo EspNowBridge (`main.cpp:62-69`) e pelo GpsViewer (`Main.cpp:134-138`).

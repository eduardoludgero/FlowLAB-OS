# LVGL e Gerenciador de Janelas (window_manager) no FlowLAB-OS

## Visão geral

O FlowLAB-OS (fork/rebrand do framework **FlowLAB**, rodando em ESP32-P4 na placa Guition JC8012P4A1C) expõe aos apps **duas camadas de API** sobre o LVGL:

1. **LVGL base (v9.6.0)** — as funções `lv_*` padrão (`lv_obj_create`, `lv_label_create`, `lv_obj_set_flex_flow`, etc.). A versão foi confirmada em `C:\Users\Eduardo Ludgero\FlowLAB OS\Tactility\Libraries\lvgl\include\lvgl\lv_version.h` (`LVGL_VERSION_MAJOR 9 / MINOR 6 / PATCH 0`). O FlowLAB empacota o LVGL 9 e ainda mantém mapas de compatibilidade com a v8 (ex.: `lv_obj_set_floating()` usado em `ClockUi.cpp` vem de `lv_api_map_v8.h`).
2. **Widgets e serviços do framework (FlowLAB)** — funções com prefixo `lvgl_*` (toolbar, tabs, list, card, chip, etc.) e o gerenciador de janelas `window_manager_*`. Os headers são incluídos pelos apps assim:

   ```c
   #include <lvgl_window_manager/window_manager.h>
   #include <lvgl_window_manager/dialog.h>
   #include <lvgl/widgets/toolbar.h>
   #include <lvgl.h>
   ```

Os headers do framework **não estão extraídos dentro do repositório FlowLAB-OS** (ficam no SDK zipado em `hub/sdk/0.8.0-dev/FlowLABSDK-esp32p4.zip`). As assinaturas exatas citadas neste documento foram conferidas no checkout do firmware em `C:\Users\Eduardo Ludgero\FlowLAB OS\Tactility` (mesmos paths de include usados pelos apps), notadamente:

- `C:\Users\Eduardo Ludgero\FlowLAB OS\Tactility\Modules\lvgl-window-manager-module\include\lvgl_window_manager\window_manager.h`
- `C:\Users\Eduardo Ludgero\FlowLAB OS\Tactility\Modules\lvgl-window-manager-module\include\lvgl_window_manager\dialog.h`
- `C:\Users\Eduardo Ludgero\FlowLAB OS\Tactility\Modules\lvgl-window-manager-module\include\lvgl_window_manager\system_bars.h`
- `C:\Users\Eduardo Ludgero\FlowLAB OS\Tactility\Modules\lvgl-module\include\lvgl\widgets\*.h` (toolbar, tabs, list, card, chip, icon_button, sliderbox, focus_container, text_button, etc.)
- `C:\Users\Eduardo Ludgero\FlowLAB OS\Tactility\Modules\lvgl-module\include\lvgl\theme.h`, `fonts.h`, `insets.h`, `grid_navigation.h`, `devices/keyboard.h`

### Anatomia típica de um `main()`

Praticamente todos os apps seguem o mesmo esqueleto (exemplo mínimo em `FlowAPP_Hub/Apps/HelloWorld/main/Source/main.c`):

```c
int main(int argc, char* argv[]) {
    AppInstanceId app_instance_id = app_scheduler_current_app_id();
    app_l10n_open("flowlab.helloworld");                 // localização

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
            if (event.type == APP_EVENT_CLOSE) should_close = true;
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

Os apps em C++ usam o mesmo fluxo, guardando o estado num `struct Context` alocado na pilha do `main()` e passado como `userData` (ver `FlowAPP_Hub/Apps/Calculator/main/Source/main.cpp` e `Calculator.h`).

---

## 1. Ciclo de vida da janela: `window_manager_create` / `window_manager_remove`

A assinatura real (conferida no header do framework) é:

```c
typedef void (*WindowCreateWidgetsFn)(lv_obj_t* root, void* user_data);
typedef void (*WindowDestroyWidgetsFn)(void* user_data);

WindowId window_manager_create(AppInstanceId app_instance_id,
                               WindowCreateWidgetsFn create_widgets,
                               void* user_data);

WindowId window_manager_create_ext(AppInstanceId app_instance_id,
                                   WindowCreateWidgetsFn create_widgets,
                                   WindowDestroyWidgetsFn destroy_widgets, /* pode ser NULL */
                                   void* user_data);

void window_manager_remove(WindowId id);
enum WindowState window_manager_get_state(WindowId id);
```

Pontos importantes do comportamento (extraídos dos comentários do próprio header `window_manager.h`):

- **Só a janela do topo tem widgets vivos.** `create_widgets` é chamado na criação e **de novo** quando a janela "ressurge" como topo depois de remover o que estava por cima. Portanto `create_widgets` deve ser **idempotente/reconstruível** e não pode assumir que os widgets anteriores ainda existem.
- **Não chamar APIs do window_manager de dentro dos callbacks** (`create_widgets`/`destroy_widgets`) — o header avisa explicitamente que isso causa *deadlock* (o `lifecycle_mutex` está preso durante o callback).
- `destroy_widgets` roda quando os widgets vivos serão apagados mas o registro da janela sobrevive (a app ainda está rodando). O uso canônico é **anular os ponteiros `lv_obj_t*` cacheados** no `Context` (ver exemplos abaixo).
- `WindowCreateWidgetsFn` recebe `root` = um container limpo, em tela cheia, que será apagado automaticamente quando a janela deixar de ser topo.

### Uso real da variante simples (`create`)

`FlowAPP_Hub/Apps/HelloWorld/main/Source/main.c#L16-L23` e `#L35`:

```c
static void create_widgets(lv_obj_t* parent, void* userData) {
    lv_obj_t* toolbar = lvgl_toolbar_create(parent, tr("Hello World"));
    lv_obj_align(toolbar, LV_ALIGN_TOP_MID, 0, 0);

    lv_obj_t* label = lv_label_create(parent);
    lv_label_set_text(label, tr("Hello, world!"));
    lv_obj_align(label, LV_ALIGN_CENTER, 0, 0);
}
...
WindowId window = window_manager_create(app_instance_id, create_widgets, NULL);
```

### Uso real da variante `_ext` (com destroy)

`FlowAPP_Hub/Apps/Clock/main/Source/Clock.cpp#L26-L39` e `#L63-L68`:

```cpp
void clockCreateWidgets(lv_obj_t* parent, void* userData) {
    auto* context = static_cast<clockapp::Context*>(userData);
    clockapp::buildUi(context, parent);
    context->timer = lv_timer_create(onRefresh, REFRESH_PERIOD_MS, context);
}

void clockDestroyWidgets(void* userData) {
    auto* context = static_cast<clockapp::Context*>(userData);
    if (context->timer != nullptr) {
        lv_timer_delete(context->timer);
        context->timer = nullptr;
    }
    clockapp::destroyUi(context);   // zera todos os lv_obj_t* do Context
}
...
WindowId window = window_manager_create_ext(appInstanceId, clockCreateWidgets, clockDestroyWidgets, &context);
```

O mesmo padrão "anular ponteiros no destroy" aparece em `TodoList.cpp#L598-L608` (`todoListDestroyWidgets` zera `toolbar/wrapper/tabs/list/input/...`), `Diceware.cpp`, `GPIO`, `EspNowBridge`, `WebServer`, `GpsViewer` (via `uiDestroyWidgets`).

### Consultando o estado da janela

`FlowAPP_Hub/Apps/SerialConsole/main/Source/SerialConsole.cpp#L25` usa `window_manager_get_state()` para decidir se ainda pode mexer nos widgets:

```cpp
if (window_manager_get_state(ctx->window) == WINDOW_STATE_GRANTED) {
    lv_obj_clean(ctx->wrapperWidget);
}
```

---

## 2. Widgets usados (identificados no código real)

### Widgets do framework (`lvgl_*`)

| Widget / função | Onde é usado de fato |
|---|---|
| `lvgl_toolbar_create(parent, title)` | Praticamente todos os apps (HelloWorld, Calculator, Clock, TodoList, Snake, GPS, …) |
| `lvgl_toolbar_set_title` | `TodoList.cpp#L272`, `#L328` |
| `lvgl_toolbar_set_nav_action(obj, icon, cb, userData)` | `ClockUi.cpp#L614`, `TodoList.cpp#L273`, `#L329`, `GpsViewer/Ui.cpp#L673` |
| `lvgl_toolbar_add_text_button_action(obj, text, cb, userData)` | `ClockUi.cpp#L616`, `TodoList.cpp#L274`, `GpsViewer/Ui.cpp#L675` |
| `lvgl_toolbar_add_image_button_action(obj, imagePath, cb, userData)` | `SerialConsole.cpp#L65` (`LV_SYMBOL_POWER`) |
| `lvgl_toolbar_clear_actions(obj)` | `TodoList.cpp#L364`, `Snake.cpp#L256` |
| `lvgl_tabs_create(parent)` + `add_tab` / `set_mode` / `set_selected` / `get_selected` | `TodoList.cpp#L278-L287` |
| `lvgl_list_create(parent)` + `add_text` / `add_button` / `hide_last_divider` | `TodoList.cpp#L289-L305` |
| `lvgl_card_create(parent)` | `ClockUi.cpp#L198`, `#L494`; `ToneUi.cpp#L436`; `WebServer/main.cpp#L201`; `Screensaver/main.cpp#L191` |
| `lvgl_chip_create(parent)` | `WebServer/main.cpp#L247`; `TamaTac/SettingsView.cpp#L148`; `ToneUi.cpp#L451` |
| `lvgl_sliderbox_create(parent, min, max, step, value)` | `ToneUi.cpp#L606`; `AirMouse/SettingsView.cpp#L108` |
| `lvgl_icon_button_create(parent)` | `GPIO/main/Source/Gpio.cpp#L428` |
| `lvgl_focus_container_create(parent)` | `SatelliteTracker/MapView.cpp#L282`, `#L384` |

Header de referência com as assinaturas: `toolbar.h` (define `TOOLBAR_ACTION_LIMIT 5`), `tabs.h`, `list.h`, `card.h`, `chip.h`, `icon_button.h` (variantes `LVGL_ICON_BUTTON_STANDARD/FILLED/TONAL`), `sliderbox.h`, `focus_container.h`, `text_button.h` (`lvgl_text_button_create`).

**Nota:** `lvgl_text_button_create`, `lvgl_badge_*`, `lvgl_statusbar_*`, `lvgl_statusline_*`, `lvgl_page_indicator_*`, `lvgl_step_indicator_*`, `lvgl_pathbar_*`, `lvgl_qr_*`, `lvgl_tile_grid_*` e `lvgl_spinner_*` **existem no framework mas não são usados em nenhum app atual** do FlowAPP_Hub (verificado por grep). O spinner do framework aparece apenas indiretamente via `lvgl_toolbar_add_spinner_action()`.

### Widgets LVGL base (`lv_*`) — os que realmente existem nos apps

Confirmados por grep em `FlowAPP_Hub/Apps`:

- `lv_obj_create` — contêiner universal (todos os apps).
- `lv_label_create` — texto (todos os apps).
- `lv_button_create` — botão (Calculator, TodoList, Clock, Snake, Diceware, WebServer, Tone, SerialConsole, etc.).
- `lv_buttonmatrix_create` — teclado/grade de botões (só `Calculator.cpp#L341`).
- `lv_textarea_create` — entrada de texto (TodoList, SerialConsole, WebServer, Calendar, SatelliteTracker).
- `lv_switch_create` — interruptor (WebServer, AirMouse, TamaTac).
- `lv_dropdown_create` — seletor suspenso (SerialConsole `ConnectView.cpp#L132` e `ConsoleView.cpp#L210`).
- `lv_slider_create` — deslizante (Tone `ToneUi.cpp#L506`).
- `lv_bar_create` — barra de progresso (EspNowBridge `#L712`; TamaTac `MainView.cpp#L869`).
- `lv_line_create` — linha/desenho vetorial (Clock `ClockUi.cpp#L511-L518`; Tone `ToneUi.cpp#L530`).
- `lv_canvas_create` — canvas de pixels (TamaTac; MidiController `ViewDrop.cpp#L59`).
- `lv_image_create` — imagem (TamaTac `MainView.cpp#L1080`).
- `lv_list_create` / `lv_list_add_text` / `lv_list_add_button` — **lista base do LVGL 9**, usada diretamente em `GpsViewer/Ui.cpp#L308-L335` e `TamaTac/MenuView.cpp#L62`.

**Não usados em nenhum app:** `lv_arc`, `lv_led`, `lv_table`, `lv_spinbox`, `lv_checkbox`, `lv_chart`, `lv_spinner`, `lv_keyboard`, `lv_msgbox`, `lv_roller`, `lv_calendar`, `lv_meter`, `lv_scale`, `lv_animimg`, `lv_span`, `lv_qrcode`, `lv_menu`, `lv_tabview`, `lv_tileview`, `lv_win`. (Existem no LVGL 9, mas nenhum app do Hub os instancia.)

Exemplo real de construção de botão com label (`Diceware.cpp#L221-L228`):

```cpp
static lv_obj_t* createButton(lv_obj_t* parent, const char* text, lv_event_cb_t cb, Context* ctx) {
    auto* button = lv_button_create(parent);
    auto* label = lv_label_create(button);
    lv_label_set_text(label, text);
    lv_obj_center(label);
    lv_obj_add_event_cb(button, cb, LV_EVENT_SHORT_CLICKED, ctx);
    return button;
}
```

---

## 3. Layouts

### Container raiz como coluna flex + `flex_grow` no conteúdo

Padrão dominante: o `parent` (root da janela) vira `LV_FLEX_FLOW_COLUMN`, a toolbar fica no topo e um `lv_obj_create` intermediário com `flex_grow: 1` ocupa o resto. Exemplo `TodoList.cpp#L582-L596`:

```cpp
lv_obj_set_scrollable(parent, false);
lv_obj_set_flex_flow(parent, LV_FLEX_FLOW_COLUMN);
lv_obj_set_style_pad_row(parent, 0, 0);

ctx->toolbar = lvgl_toolbar_create(parent, tr("To-do"));

ctx->wrapper = createPlain(parent, LV_FLEX_FLOW_COLUMN);
lv_obj_set_flex_grow(ctx->wrapper, 1);
```

O mesmo esqueleto está em `ClockUi.cpp#L602-L639`, `Snake.cpp#L187-L205`, `Calculator.cpp#L300-L305`, `Diceware.cpp#L233-L235` e `SerialConsole.cpp#L60-L73`.

### Helpers de linha/coluna "limpa"

`ClockUi.cpp#L84-L107` define wrappers reutilizáveis com `lv_obj_remove_style_all` e `flex_align`:

```cpp
lv_obj_t* createWrapper(lv_obj_t* parent, int32_t width, lv_coord_t gap, lv_flex_flow_t flow) {
    lv_obj_t* wrapper = lv_obj_create(parent);
    lv_obj_remove_style_all(wrapper);
    lv_obj_set_size(wrapper, width, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(wrapper, flow);
    lv_obj_set_flex_align(wrapper, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_all(wrapper, 0, 0);
    lv_obj_set_style_pad_gap(wrapper, gap, 0);
    lv_obj_set_scrollable(wrapper, false);
    return wrapper;
}
lv_obj_t* createColumn(lv_obj_t* parent, int32_t width, lv_coord_t gap) {
    return createWrapper(parent, width, gap, LV_FLEX_FLOW_COLUMN);
}
lv_obj_t* createRow(lv_obj_t* parent, int32_t width, lv_coord_t gap) {
    return createWrapper(parent, width, gap, LV_FLEX_FLOW_ROW);
}
```

Variação equivalente em `Diceware.cpp#L210-L219` (`createRow`) e `TodoList.cpp#L216-L222` (`createPlain`).

### Tamanhos: `LV_PCT`, `LV_SIZE_CONTENT` e `lv_obj_set_flex_grow`

`Calculator.cpp#L307-L331` mostra a composição típica (largura percentual, altura de conteúdo, `flex_grow` para ocupar espaço restante):

```cpp
lv_obj_t* wrapper = lv_obj_create(parent);
lv_obj_set_flex_flow(wrapper, LV_FLEX_FLOW_COLUMN);
lv_obj_set_size(wrapper, LV_PCT(100), LV_SIZE_CONTENT);
...
ctx->historyLabel = createOneLineLabel(history);
lv_obj_set_width(ctx->historyLabel, 0);
lv_obj_set_flex_grow(ctx->historyLabel, 1);   // rótulo cresce, resultado fica à direita
```

### Alinhamento e posicionamento

- `lv_obj_align(obj, LV_ALIGN_TOP_MID/CENTER/BOTTOM_MID, x, y)` — HelloWorld `#L18`, ClockUi `#L450`, Snake `#L195`.
- `lv_obj_center(obj)` — centraliza filho dentro do pai (`Diceware.cpp#L225`, `ClockUi.cpp#L445`).
- `lv_obj_update_layout(parent)` forçado antes de medir/desenhar conteúdo dinâmico — `ClockUi.cpp#L641`, `GpsViewer/Ui.cpp#L768-L774`, `Snake.cpp#L216`.

### Padding via `lv_obj_set_style_pad_*`

Muitos exemplos reais:

```cpp
lv_obj_set_style_pad_all(wrapper, 0, 0);              // ClockUi.cpp#L95
lv_obj_set_style_pad_ver(wrapper, 4, LV_PART_MAIN);   // Calculator.cpp#L310
lv_obj_set_style_pad_hor(wrapper, 10, LV_PART_MAIN);  // Calculator.cpp#L311
lv_obj_set_style_pad_row(wrapper, 2, LV_PART_MAIN);   // Calculator.cpp#L312
lv_obj_set_style_pad_column(history, 10, LV_PART_MAIN); // Calculator.cpp#L321
lv_obj_set_style_pad_gap(wrapper, gap, 0);            // ClockUi.cpp#L96
lv_obj_set_style_pad_top/bottom/left/right(...);       // Snake.cpp#L155-L158
```

O `Clock` ainda usa `lvgl_obj_add_edge_padding(context->content)` (`ClockUi.cpp#L638`, do header `insets.h`) para respeitar bordas curvas de displays redondos.

---

## 4. Estilos e temas

### Reset e estilos locais

`lv_obj_remove_style_all(obj)` é usado para criar contêineres "invisíveis" (sem fundo/borda do tema). Exemplos: `Calculator.cpp#L318`, `ClockUi.cpp#L86`, `TodoList.cpp#L218`, `Diceware.cpp#L212` e `#L261`.

`lv_obj_set_style_*` é a ferramenta universal. Padrões recorrentes:

```cpp
lv_obj_set_style_border_width(wrapper, 0, 0);                  // remove borda
lv_obj_set_style_bg_opa(content, LV_OPA_TRANSP, 0);            // fundo transparente
lv_obj_set_style_radius(face, LV_RADIUS_CIRCLE, 0);            // círculo (ClockUi.cpp#L497)
lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);   // ClockUi.cpp#L221
lv_obj_set_style_text_opa(label, LV_OPA_70, 0);                // texto atenuado
lv_obj_set_style_text_color(label, lv_palette_main(LV_PALETTE_GREEN), LV_PART_MAIN); // Snake.cpp#L172
lv_obj_set_style_text_decor(title, LV_TEXT_DECOR_STRIKETHROUGH, 0); // TodoList.cpp#L262
lv_obj_set_style_outline_width(button, 2, LV_STATE_FOCUS_KEY); // GpsViewer/Ui.cpp#L708
```

O último argumento `0`/`LV_PART_MAIN`/`LV_STATE_*`/seletor composto é o `lv_style_selector_t`. O `GpsViewer` usa até estado de usuário para tema noturno (`GpsViewer/Ui.cpp#L32-L33`):

```cpp
constexpr lv_state_t NIGHT_STATE = LV_STATE_USER_4;
constexpr lv_style_selector_t NIGHT_SELECTOR =
    static_cast<lv_style_selector_t>(LV_PART_MAIN) | static_cast<lv_style_selector_t>(NIGHT_STATE);
```

### Tema do framework

Em vez de hardcodar pixels, o `Clock` interpola a partir das configurações de tema (`theme.h`):

```cpp
lv_coord_t themePadding() {
    return static_cast<lv_coord_t>(lvgl_theme_lerp(8, 20, lvgl_theme_get_spacing()));
}
lv_coord_t themeGap() {
    return static_cast<lv_coord_t>(lvgl_theme_lerp(4, 10, lvgl_theme_get_spacing()));
}
lv_color_t accentColor(lv_obj_t* reference) {
    if (!lvgl_theme_is_mono()) {
        LvglThemeSettings settings {};
        lvgl_theme_get_settings(&settings);
        return settings.color_primary;
    }
    return lv_obj_get_style_text_color(reference, LV_PART_MAIN);
}
```

Fontes também vêm de helpers (`fonts.h`), não de ponteiros `lv_font_t` fixos:

```cpp
lvgl_get_text_font(FONT_SIZE_SMALL/DEFAULT/LARGE)
lvgl_get_shared_icon_default_font()
lvgl_get_shared_icon_large_font()
lvgl_get_text_font_height(FONT_SIZE_DEFAULT)
```

Exemplos: `ClockUi.cpp#L214-L220`, `Diceware.cpp#L255`, `GpsViewer/Ui.cpp#L681-L684`.

---

## 5. Eventos

A API de eventos usada é a do LVGL 9: `lv_obj_add_event_cb(obj, cb, code, userData)` e as funções `lv_event_get_user_data / get_current_target_obj / get_target_obj / get_code / get_key`.

### Códigos de evento encontrados nos apps

| Código | Apps |
|---|---|
| `LV_EVENT_VALUE_CHANGED` | Calculator (`buttonmatrix`), Snake (`snakeEventCb`), TodoList (`lvgl_tabs`), Tone |
| `LV_EVENT_KEY` | Calculator, Snake, TodoList, GpsViewer, SerialConsole |
| `LV_EVENT_CLICKED` | Clock (botão "Connect to Wi-Fi"), GpsViewer (overlay/backdrop, tab buttons) |
| `LV_EVENT_SHORT_CLICKED` | Diceware, TodoList (linhas da lista), AirMouse |
| `LV_EVENT_LONG_PRESSED` | TodoList (abas e linhas) |
| `LV_EVENT_FOCUSED` | TodoList (`onTaskFocused`), SatelliteTracker |
| `LV_EVENT_DEFOCUSED` | GpsViewer (`onContentDefocused`) |
| `LV_EVENT_GESTURE` | GpsViewer (`onContentGesture`, swipe para trocar aba) |
| `LV_EVENT_READY` | TodoList (`lv_textarea` "Enter" dispara `onAdd`) |
| `LV_EVENT_PRESSED` | (referenciado em `paintOverlayButton` do GpsViewer via `LV_STATE_PRESSED`) |

### Exemplo canônico: extrair dados, alvo e código

`Calculator.cpp#L244-L253`:

```cpp
static void onButtonPressed(lv_event_t* e) {
    auto* ctx = static_cast<Context*>(lv_event_get_user_data(e));
    lv_obj_t* buttonmatrix = lv_event_get_current_target_obj(e);
    lv_event_code_t event_code = lv_event_get_code(e);
    uint32_t button_id = lv_buttonmatrix_get_selected_button(buttonmatrix);
    const char* button_text = lv_buttonmatrix_get_button_text(buttonmatrix, button_id);
    if (event_code == LV_EVENT_VALUE_CHANGED) {
        handleInput(ctx, button_text);
    }
}
```

Diferença entre alvo e alvo-atual: `GpsViewer/Ui.cpp#L286` usa `lv_event_get_target_obj` para distinguir o backdrop do conteúdo do overlay; o restante usa `lv_event_get_current_target_obj` (o widget que registrou o callback).

### Eventos de teclado (`LV_EVENT_KEY` + `lv_event_get_key`)

`Calculator.cpp#L256-L288` trata teclas tipadas e mapeia para o `buttonmatrix`:

```cpp
static void onKey(lv_event_t* e) {
    auto* ctx = static_cast<Context*>(lv_event_get_user_data(e));
    lv_obj_t* buttonmatrix = lv_event_get_current_target_obj(e);
    const uint32_t key = lv_event_get_key(e);

    if (key == LV_KEY_ESC) {
        lv_group_t* group = lv_obj_get_group(buttonmatrix);
        if (group) lv_group_set_editing(group, false);
        return;
    }
    if (key == LV_KEY_BACKSPACE) { deleteLast(ctx); }
    else if (key == LV_KEY_DEL || key == 'c' || key == 'C') { resetCalculator(ctx); }
    else if (key == '=') { evaluateExpression(ctx); }
    else if (key > ' ' && key < 127) { /* filtra "0123456789.()+-*" e chama handleInput */ }
    ...
}
```

`GpsViewer/Ui.cpp#L505-L553` (`onContentKey`) mostra atalhos por letra (`'1'..'4'`, `'n'`, `'r'`, `'s'`, `'m'`) além das setas.

---

## 6. Grupos e navegação por teclado

O framework gerencia um **grupo padrão de entrada** para teclado/encoder. Os apps usam:

### Foco inicial num widget

`Calculator.cpp#L355-L361` (só em dispositivo com teclado físico):

```cpp
lv_group_t* group = lv_group_get_default();
if (group != nullptr && device_has_active_by_type(&KEYBOARD_TYPE)) {
    lv_group_add_obj(group, buttonmatrix);
    lv_group_focus_obj(buttonmatrix);
    lv_group_set_editing(group, true);
    lv_buttonmatrix_set_selected_button(buttonmatrix, EQUALS_BUTTON);
}
```

`GpsViewer/Ui.cpp#L781-L785` foca o painel de conteúdo:

```cpp
lv_group_t* group = lv_group_get_default();
if (group != nullptr) {
    lv_group_add_obj(group, ui.content);
    lv_group_focus_obj(ui.content);
}
```

### Grupo próprio para overlay/modal

`GpsViewer/Ui.cpp#L303-L306` cria um grupo isolado e o torna ativo para que as teclas não escapem do overlay:

```cpp
ui.overlayGroup = lv_group_create();
if (ui.overlayGroup != nullptr) {
    lvgl_keyboard_set_active_group(ui.overlayGroup);
}
```

e o libera ao fechar (`#L235-L241`) com `lvgl_keyboard_set_active_group(nullptr)` + `lv_group_delete`.

### Navegação em grade (setas movem foco por posição)

`lvgl_grid_navigation_add(container)` (do header `grid_navigation.h`) transforma uma linha/grade de filhos focáveis num grupo navegável por setas. Usado em: `Diceware.cpp#L283` (footer de botões), `TodoList.cpp#L307` (lista), `Tone/ToneUi.cpp#L502` (linhas), `WebServer/main.cpp#L299` (chips), `Calendar/MonthGrid.cpp#L51`, `Calendar/WeekStrip.cpp#L30`, `GpsViewer/Ui.cpp#L725` (strip de abas), `GPIO/Gpio.cpp#L595`, e em quase todos os `View*.cpp` do MidiController.

Outras funções disponíveis (declaradas em `grid_navigation.h`, usadas pontualmente): `lvgl_grid_navigation_focus_without_touch`, `lvgl_grid_navigation_step`, `lvgl_focus_hide_key_selection`.

### Teclado virtual (on-screen)

O header `devices/keyboard.h` expõe `lvgl_keyboard_add_textarea`, `lvgl_software_keyboard_*` e `lvgl_hardware_keyboard_is_available`. O `SatelliteTracker.cpp#L193-L201` mostra o cuidado de **desvincular a textarea do teclado antes de apagar os widgets** (para não deixar o teclado apontando para objeto deletado):

```cpp
void releaseKeyboard(Context* ctx) {
    if (!ctx->keyboardBound) return;
    ctx->keyboardBound = false;
    LvglSoftwareKeyboard* keyboard = lvgl_software_keyboard_get_last();
    if (keyboard != nullptr && keyboard->object != nullptr) {
        lv_keyboard_set_textarea(keyboard->object, nullptr);
        lvgl_software_keyboard_hide(keyboard);
    }
}
```

---

## 7. Múltiplas páginas/telas e troca de tela

Existem **três estratégias** no código real:

### (a) Abas do framework — `lvgl_tabs_create` (TodoList)

`TodoList.cpp#L277-L287` cria uma aba por grupo + uma aba "+", e reage a `LV_EVENT_VALUE_CHANGED`:

```cpp
ctx->tabs = lvgl_tabs_create(ctx->wrapper);
lvgl_tabs_set_mode(ctx->tabs, LVGL_TABS_MODE_SCROLLABLE);
for (size_t i = 0; i < ctx->groups.size(); i++) {
    auto* tab = lvgl_tabs_add_tab(ctx->tabs, ctx->groups[i].c_str());
    lv_obj_set_user_data(tab, reinterpret_cast<void*>(static_cast<uintptr_t>(i)));
    lv_obj_add_event_cb(tab, onTabLongPressed, LV_EVENT_LONG_PRESSED, ctx);
}
lvgl_tabs_add_tab(ctx->tabs, "+");
lvgl_tabs_set_selected(ctx->tabs, static_cast<uint32_t>(ctx->group));
lv_obj_add_event_cb(ctx->tabs, onTabChanged, LV_EVENT_VALUE_CHANGED, ctx);
```

> Importante: `lvgl_tabs_*` **só desenha a barra de abas**; o conteúdo da aba selecionada é responsabilidade do app (`lvgl_tabs_get_selected(ctx->tabs)` no `onTabChanged`).

### (b) Tabs customizadas + painéis (GpsViewer)

O GpsViewer **não usa** `lvgl_tabs`; ele constrói uma strip própria e mostra/esconde painéis. Em `GpsViewer/Ui.cpp`:

- `createTabStrip` (`#L694-L726`): uma linha flex de botões, cada um com `lv_obj_set_size(button, LV_PCT(25), LV_DPX(24))`, indicador de 2px, e `lvgl_grid_navigation_add(strip)`.
- `createPanel` (`#L607-L618`): painel `LV_PCT(100)` com `bg_opa LV_OPA_TRANSP`, sem scroll, com `LV_OBJ_FLAG_EVENT_BUBBLE`.
- `refresh` (`#L819-L832`): mostra só o painel ativo:

```cpp
for (int i = 0; i < TAB_COUNT; i++) {
    setHidden(ui.panels[i], i != ui.activeTab || showMessage);
}
```

As teclas esquerda/direita e gestos trocam a aba (`moveTab` `#L495-L501`, `onContentGesture` `#L576-L594`).

### (c) "Views" internas via `lv_obj_clean` + rebuild (SatelliteTracker, TodoList, SerialConsole)

O SatelliteTracker tem um `enum View` (Map/Passes/Satellites/Groups/…/Settings) e reconstrói tudo em `buildView()` (`SatelliteTracker.cpp#L203-L243`):

```cpp
void buildView(Context* ctx) {
    if (ctx->root == nullptr) return;
    mapViewDestroy(ctx);
    releaseKeyboard(ctx);
    lv_obj_clean(ctx->root);                 // apaga os widgets atuais
    ...
    ctx->toolbar = nullptr;
    if (ctx->view != View::Map) {
        ctx->toolbar = lvgl_toolbar_create(ctx->root, viewTitle(ctx));
        lvgl_toolbar_set_nav_action(ctx->toolbar, LV_SYMBOL_LEFT, onBackClicked, ctx);
    } else if (!ctx->settings.hideToolbar) {
        ctx->toolbar = lvgl_toolbar_create(ctx->root, viewTitle(ctx));
        lvgl_toolbar_set_nav_action(ctx->toolbar, LV_SYMBOL_CLOSE, onCloseClicked, ctx);
        ...
    }
    ctx->content = lv_obj_create(ctx->root);
    lv_obj_set_width(ctx->content, LV_PCT(100));
    lv_obj_set_flex_grow(ctx->content, 1);
    ...
    switch (ctx->view) {
        case View::Map: mapViewCreate(ctx); break;
        case View::Passes: passesViewCreate(ctx); break;
        ...
    }
}
```

O TodoList usa o mesmo truque entre "lista" e "detalhe": `render()` (`TodoList.cpp#L354-L375`) chama `lv_obj_clean(ctx->wrapper)` + `lvgl_toolbar_clear_actions(ctx->toolbar)` e recria a view. O SerialConsole alterna entre "Connect" e "Console" com `showConnectView`/`showConsoleView` (`SerialConsole.cpp#L39-L55`), trocando também o título/ação da toolbar e a visibilidade de um botão (`lv_obj_set_hidden`).

### Dialogs como "telas" auxiliares

Em vez de janelas/overlays customizados, os apps usam os dialogs prontos do window manager (`dialog.h`):

- `window_manager_alert_dialog(...)` — Snake (`#L242`), Diceware (`#L205`), TodoList (`#L113`).
- `window_manager_selection_dialog(...)` — Snake (`#L234`), Clock (`#L127`), TodoList (`#L105`).
- `window_manager_input_dialog(...)` — TodoList (`#L120`).
- Também existem: `window_manager_selection_dialog_with_icons`, `window_manager_file_dialog`, `window_manager_emoji_dialog` e `window_manager_progress_dialog_*` (nenhum usado pelos apps atuais).

Os callbacks de resultado recebem `int32_t button/item_index` (ou `WINDOW_DIALOG_DISMISSED == -1`) e costumam **enfileirar a ação para a task do app** (padrão `onDialogResult` do Snake `#L179-L183` e do TodoList `#L87-L92`), em vez de mexer nos widgets diretamente de dentro do callback.

---

## Recomendações para o app CelulaCarga

O app-alvo terá (ao menos) duas páginas — **aluno** e **professor** — sobre uma célula de carga. As recomendações abaixo são baseadas nos padrões já validados no ecossistema.

1. **Use `window_manager_create_ext` com `destroy` que zera os ponteiros, e `create` idempotente.**
   O `create_widgets` roda de novo quando a janela "ressurge" (window_manager reconstrói só o topo). Mantenha um `struct Context` com todos os `lv_obj_t*` (toolbar, page, labels de peso/valor, botões) e **anule-os no `destroy`**, como faz `Clock.cpp#L32-L39` e `TodoList.cpp#L598-L608`. Nunca chame `window_manager_*` de dentro de `create`/`destroy` (deadlock documentado no header).

2. **Trate "aluno/professor" como duas views internas de uma única janela** (padrão SatelliteTracker `buildView()` + `lv_obj_clean`, ou TodoList `render()`).
   Estrutura sugerida: root em `LV_FLEX_FLOW_COLUMN` → toolbar (`lvgl_toolbar_create`) com `lvgl_toolbar_set_nav_action` e um `lvgl_toolbar_add_text_button_action` para alternar o modo → um `lv_obj_create` de conteúdo com `flex_grow: 1`. Ao trocar de página, faça `lv_obj_clean(content)` e reconstrua (ou troque painéis `lv_obj_set_hidden`, como o GpsViewer faz com seus `panels[]`).

3. **Monte as páginas com os helpers de layout já consagrados.**
   Copie o padrão `createRow`/`createColumn` de `ClockUi.cpp#L84-L107` ou `Diceware.cpp#L210-L219`: `lv_obj_create` + `lv_obj_remove_style_all` + `lv_obj_set_flex_flow` + `lv_obj_set_size(LV_PCT(100), LV_SIZE_CONTENT)`. Para o valor medido (peso em destaque), use `lv_label_create` com `lvgl_get_text_font(FONT_SIZE_LARGE)` e `LV_TEXT_ALIGN_CENTER` (referência: `ClockUi.cpp#L334-L337`).

4. **Para entrada numérica (calibração/tara do professor), reutilize `lv_buttonmatrix_create`** (teclado da `Calculator.cpp#L333-L361`, com `LV_EVENT_VALUE_CHANGED` + `LV_EVENT_KEY`) **ou `lv_textarea_create`** (padrão `TodoList.cpp#L314-L320`, com `lv_textarea_set_one_line` e `LV_EVENT_READY`). Para configurações por incremento, prefira `lvgl_sliderbox_create` (usado em `ToneUi.cpp#L606` e `AirMouse/SettingsView.cpp#L108`), que já traz botões −/+ e rótulo de valor.

5. **Garanta navegação por teclado/encoder desde o início.**
   Adicione `lvgl_grid_navigation_add(row)` a toda linha de botões/chips e foque o conteúdo principal com `lv_group_get_default()` + `lv_group_focus_obj` (referências: `Calculator.cpp#L355-L361`, `GpsViewer/Ui.cpp#L781-L785`, `Diceware.cpp#L283`). Trate `LV_EVENT_KEY` e `LV_KEY_ESC/BACKSPACE/DEL` no widget raiz da página (padrão `Calculator.cpp#L256-L288` / `GpsViewer/Ui.cpp#L505-L553`).

6. **Use o tema e os widgets de alto nível em vez de cores/pixels fixos.**
   Dimensione espaçamentos com `lvgl_theme_lerp(compact, regular, lvgl_theme_get_spacing())` (ver `ClockUi.cpp#L55-L61`) e fontes com `lvgl_get_text_font(FONT_SIZE_*)`. Para agrupar dados de forma visível use `lvgl_card_create`; para escolher entre modos/magnitudes use `lvgl_chip_create` (seleção manual com `LV_STATE_CHECKED`, como em `WebServer/main.cpp#L247` e `TamaTac/SettingsView.cpp#L148`). Para confirmações ("zerar tara?", "salvar calibração?"), prefira `window_manager_alert_dialog`/`window_manager_selection_dialog` e enfileire o resultado para a task do app (padrão Snake/TodoList).

# Padrões de Interface do Usuário — FlowLAB-OS (Apps)

> Especialidade: **Padrões de interface do usuário** — análise do código real dos apps e bibliotecas do ecossistema FlowLAB-OS (fork/rebrand do framework FlowLAB), rodando em ESP32-P4 na placa Guition JC8012P4A1C.
>
> Fontes analisadas: `C:/Users/Eduardo/FlowLAB-OS/FlowAPP_Hub/Apps` e `C:/Users/Eduardo/FlowLAB-OS/FlowAPP_Hub/Libraries`. O app-alvo **CelulaCarga** foi excluído da análise (citado apenas pelo nome). Todos os caminhos e trechos citados abaixo são reais, lidos diretamente dos arquivos.

---

## Visão geral

Cada app do FlowAPP_Hub é um processo FreeRTOS independente, cujo ponto de entrada é `main(int argc, char* argv[])`. A UI é construída sobre **LVGL** (versão fornecida pelo SDK do FlowLAB, que empacota também o "window manager" do próprio framework). A estrutura canônica de um app está em `FlowAPP_Hub/Apps/Calculator/main/Source/main.cpp`:

```cpp
int main(int argc, char* argv[]) {
    AppInstanceId app_instance_id = app_scheduler_current_app_id();
    app_l10n_open("flowlab.calculator");          // traduções
    Context ctx {};
    ctx.appInstanceId = app_instance_id;
    // ... event group + app_event_subscribe ...
    WindowId window = window_manager_create(app_instance_id, calculatorCreateWidgets, &ctx);
    bool should_close = false;
    while (!should_close) {
        task_event_group_wait_any(&event_group, nullptr, portMAX_DELAY);
        struct AppEvent event;
        while (app_event_poll(&sub, &event) == ERROR_NONE) {
            if (event.type == APP_EVENT_CLOSE) should_close = true;
            if (should_close) break;
        }
    }
    window_manager_remove(window);
    // ... unsubscribe, app_l10n_close() ...
    return 0;
}
```

Os três pilares de UI que todo app usa são:

1. **`window_manager_create()`** — cria uma janela e chama a função de montagem de widgets. A assinatura é `typedef void (*WindowCreateWidgetsFn)(lv_obj_t* root, void* user_data);`. O **window manager só mantém vivos os widgets da janela que está no topo**; quando a janela é encoberta e depois ressurgue, `create_widgets` é chamado **de novo** (reconstrução). Por isso, os `Context` dos apps guardam ponteiros `lv_obj_t*` e os anulam em `destroy`/teardown (ex.: `TodoList.h` campo `lv_obj_t* toolbar = nullptr;`).
2. **A toolbar do framework** (`<lvgl/widgets/toolbar.h>`) — título + botão de navegação + ações.
3. **`<lvgl/grid_navigation.h>` e `<lvgl/fonts.h>`** — foco por teclado/encoder e tipografia padronizada.

Os cabeçalhos do framework **não estão extraídos no repositório** — vivem dentro do pacote do SDK em `hub/sdk/0.8.0-dev/FlowLABSDK-esp32p4.zip`, nos caminhos `Modules/lvgl-module/include/lvgl/...` e `Modules/lvgl-window-manager-module/include/lvgl_window_manager/...`. Assinaturas citadas aqui foram conferidas nesses cabeçalhos.

---

## 1. Estrutura de uma janela e ciclo de vida dos widgets

- **Padrão raiz (quase universal):** a janela raiz vira uma coluna flex não rolável e a toolbar é o primeiro filho. Exemplo em `FlowAPP_Hub/Apps/Calculator/main/Source/Calculator.cpp` (`calculatorCreateWidgets`):

```cpp
lv_obj_set_scrollable(parent, false);
lv_obj_set_flex_flow(parent, LV_FLEX_FLOW_COLUMN);
lv_obj_set_style_pad_row(parent, 0, LV_STATE_DEFAULT);

lv_obj_t* toolbar = lvgl_toolbar_create(parent, tr("Calculator"));
lv_obj_align(toolbar, LV_ALIGN_TOP_MID, 0, 0);
```

- **Context por instância:** o `user_data` de `window_manager_create()` é um `Context*` (ou `MidiController*`), que concentra o estado do app e os ponteiros de widgets. Ver `FlowAPP_Hub/Apps/TodoList/main/Source/TodoList.h` (estrutura `Context`).
- **`window_manager_create_ext()`** registra também `WindowDestroyWidgetsFn`, usado para anular ponteiros quando os widgets são destruídos sem fechar o app (ex.: `todoListDestroyWidgets` em `TodoList.cpp`; `uiDestroyWidgets` em `GpsViewer/main/Source/app/Ui.cpp`).
- **Estados da janela:** `WINDOW_STATE_GRANTED` / `WINDOW_STATE_REVOKED` (`window_manager.h`). Apps com threads de fundo checam `window_manager_get_state(app->window) == WINDOW_STATE_GRANTED` antes de tocar widgets (ex.: `SerialConsole/main/Source/ConsoleView.cpp`, `SatelliteTracker/main/Source/SatelliteTracker.cpp`).

---

## 2. Barras de ferramentas (toolbar) com título e botão Voltar

A toolbar é o widget padrão de topo. API real (`<lvgl/widgets/toolbar.h>`):

| Função | Uso observado |
|---|---|
| `lv_obj_t* lvgl_toolbar_create(lv_obj_t* parent, const char* title)` | cria com título |
| `void lvgl_toolbar_set_title(lv_obj_t* obj, const char* title)` | troca o título (TodoList, troca entre telas) |
| `void lvgl_toolbar_set_nav_action(obj, icon, cb, userData)` | botão **topo-esquerdo** (Voltar/Fechar) |
| `lv_obj_t* lvgl_toolbar_add_text_button_action(obj, text, cb, userData)` | botão de texto à direita |
| `lv_obj_t* lvgl_toolbar_add_image_button_action(obj, imagePath, cb, userData)` | botão de imagem |
| `lv_obj_t* lvgl_toolbar_add_switch_action(obj)` | switch à direita |
| `lv_obj_t* lvgl_toolbar_add_dropdown_action(...)` / `lvgl_toolbar_add_spinner_action(...)` | dropdown/spinner |
| `void lvgl_toolbar_clear_actions(lv_obj_t* obj)` | remove todas as ações |

Limite: `#define TOOLBAR_ACTION_LIMIT 5`.

**Exemplos reais:**

- **Só título (sem Voltar):** `Calculator.cpp` (linha 304), `Diceware.cpp` (linha 237, acrescenta botão `"?"` de ajuda), `TwoEleven.cpp` (linha 198, `"2048"` + `LV_SYMBOL_REFRESH`), `Snake.cpp` (linha 194, `"Snake"` + `LV_SYMBOL_REFRESH`).
- **Fechar app (ícone fechar):** `Clock/main/Source/ClockUi.cpp`:

```cpp
context->toolbar = lvgl_toolbar_create(parent, tr("Clock"));
lvgl_toolbar_set_nav_action(context->toolbar, LV_SYMBOL_CLOSE, onClose, context);
// onClose: app_event_emit_close(context->appInstanceId);
```

  Igual em `TodoList.cpp` (linha 273), `GpsViewer/main/Source/app/Ui.cpp` (linha 673), `Calendar/main/Source/CalendarApp.cpp` (linha 818), `MystifySpiDemo`, `WebServer`, `Screensaver`.

- **Voltar (seta para a esquerda):** `AirMouse/main/Source/AirMouse.cpp` (linha 606, tela de Settings):

```cpp
ctx->toolbar = lvgl_toolbar_create(ctx->root, tr("Settings"));
lvgl_toolbar_set_nav_action(ctx->toolbar, LV_SYMBOL_LEFT, onBackClicked, ctx);
```

  Igual em `TodoList.cpp` (linha 329, tela de detalhe da tarefa), `SatelliteTracker/main/Source/SatelliteTracker.cpp` (linha 216), `Tone/main/Source/ToneUi.cpp` (linha 676), `M5UnitTest/main/Source/TestViewBase.cpp` (linha 15).

- **Ação de texto + ícone compartilhado:** quando o texto da ação é um ícone compartilhado, o app troca a fonte do filho-label para a fonte de ícones. Ex.: `TodoList.cpp` (linha 274) e `GpsViewer/main/Source/app/Ui.cpp` (linha 683):

```cpp
auto* overflow = lvgl_toolbar_add_text_button_action(ctx->toolbar, LVGL_ICON_SHARED_MORE_VERT, onOverflow, ctx);
lv_obj_set_style_text_font(overflow, lvgl_get_shared_icon_default_font(), 0);
```

- **Switch na toolbar:** `AirMouse.cpp` (linha 609, `lvgl_toolbar_add_switch_action`) e `MidiController.cpp` (linha 948).
- **Botão de desconexão com imagem:** `SerialConsole/main/Source/SerialConsole.cpp` (linha 65, `lvgl_toolbar_add_image_button_action(toolbar, LV_SYMBOL_POWER, ...)`).

> Observação importante (documentada em `AirMouse.cpp`, linhas 296–297): os callbacks de ação da toolbar são registrados para `LV_EVENT_SHORT_CLICKED`, então **não** se deve filtrar pelo código de evento dentro do callback.

---

## 3. Grades e matrizes de botões

### 3.1 `lv_buttonmatrix` — Calculator

`FlowAPP_Hub/Apps/Calculator/main/Source/Calculator.cpp` (linhas 333–361) usa a `lv_buttonmatrix` com mapa de strings (`"\n"` quebra a linha):

```cpp
static const char* btn_map[] = {
    "(", ")", "C", "/", "\n",
    "7", "8", "9", "*", "\n",
    "4", "5", "6", "-", "\n",
    "1", "2", "3", "+", "\n",
    "0", ".", "RES", "=", ""
};
lv_obj_t* buttonmatrix = lv_buttonmatrix_create(parent);
lv_buttonmatrix_set_map(buttonmatrix, btn_map);
lv_obj_set_style_pad_all(buttonmatrix, 5, LV_PART_MAIN);
lv_obj_set_style_pad_row(buttonmatrix, 10, LV_PART_MAIN);
lv_obj_set_style_pad_column(buttonmatrix, 5, LV_PART_MAIN);
lv_obj_set_style_border_width(buttonmatrix, 2, LV_PART_MAIN);
lv_obj_set_width(buttonmatrix, LV_PCT(100));
lv_obj_set_flex_grow(buttonmatrix, 1);
lv_obj_add_event_cb(buttonmatrix, onButtonPressed, LV_EVENT_VALUE_CHANGED, ctx);
```

A leitura do botão pressionado usa `lv_buttonmatrix_get_selected_button()` + `lv_buttonmatrix_get_button_text()` (linhas 248–249).

### 3.2 Grade 3×5 construída com flex + grid navigation — MidiController (HOME)

`FlowAPP_Hub/Apps/MidiController/main/Source/MidiController.cpp` (`buildHomeView`, linhas 714–783) monta a tela de escolha de modo como 3 linhas × 5 botões. Largura calculada a partir da resolução e `lvgl_grid_navigation_add` em cada linha:

```cpp
lv_coord_t gap  = 8;
lv_coord_t btnW = (W - 16 * 2 - gap * 4) / 5;   // W = largura da tela
const lv_font_t* btnFont = W < 400 ? lvgl_get_text_font(FONT_SIZE_SMALL)
                                   : lvgl_get_text_font(FONT_SIZE_DEFAULT);
for (int row = 0; row < 3; row++) {
    lv_obj_t* rowObj = mcContainer(root);
    lv_obj_set_width(rowObj, LV_PCT(100));
    lv_obj_set_flex_grow(rowObj, 1);             // linhas preenchem a altura
    lv_obj_set_flex_flow(rowObj, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_gap(rowObj, gap, 0);
    lv_obj_set_style_outline_width(rowObj, 0, LV_STATE_FOCUS_KEY);
    lvgl_grid_navigation_add(rowObj);
    for (int col = 0; col < 5; col++) {
        lv_obj_t* btn = mcButton(rowObj);
        lv_obj_set_size(btn, btnW, LV_PCT(100));
        // ... cor de borda por modo, label centralizado ...
        lv_obj_add_event_cb(btn, cbModeBtn, LV_EVENT_CLICKED, (void*)(intptr_t)i);
    }
}
```

O clique chama `switchToMode((MidiMode)idx)` — o índice viaja no `user_data` do botão.

### 3.3 Linha de botões de footer — Diceware

`FlowAPP_Hub/Apps/Diceware/main/Source/Diceware.cpp` (linhas 275–283): linha flex com `− / contador / + / Roll`, onde o `Roll` cresce (`flex_grow = 1`) e a linha recebe navegação em grade:

```cpp
auto* footer = createRow(parent);
lv_obj_set_style_pad_column(footer, 6, 0);
createButton(footer, LV_SYMBOL_MINUS, onFewerClicked, ctx);
ctx->countLabel = lv_label_create(footer);
createButton(footer, LV_SYMBOL_PLUS, onMoreClicked, ctx);
auto* roll = createButton(footer, tr("Roll"), onRollClicked, ctx);
lv_obj_set_flex_grow(roll, 1);
lvgl_grid_navigation_add(footer);
```

### 3.4 Grade de calendário — Calendar

`FlowAPP_Hub/Apps/Calendar/main/Source/MonthGrid.cpp` usa `LV_FLEX_FLOW_ROW_WRAP` com células de `13%` de largura × `15%` de altura (`CELL_WIDTH_PERCENT` / `CELL_HEIGHT_PERCENT`), e navegação em grade no contêiner de dias:

```cpp
constexpr int CELL_WIDTH_PERCENT = 13;
constexpr int CELL_HEIGHT_PERCENT = 15;
// ...
lv_obj_t* row = lv_obj_create(parent);
lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW_WRAP);
// ...
lvgl_grid_navigation_add(grid.days);
// foco sem touch:
lvgl_grid_navigation_focus_without_touch(grid.days, focus);
```

### 3.5 Jogos (Snake / TwoEleven)

`Snake` e `TwoEleven` não usam `lv_buttonmatrix`: criam um widget de jogo próprio (`snake_create()` em `SnakeUi.h`; `twoeleven_create()` em `TwoElevenUi.h`) que preenche a área (`LV_PCT(100)`, `flex_grow = 1`), com o placar exibido como label dentro da própria toolbar (`Snake.cpp` linhas 152–177; `TwoEleven.cpp` linhas 155–179).

---

## 4. Abas e múltiplas views

### 4.1 Abas via `lvgl_tabs` — TodoList

`FlowAPP_Hub/Apps/TodoList/main/Source/TodoList.cpp` (`createListView`, linhas 278–287) cria uma aba por grupo de tarefas:

```cpp
ctx->tabs = lvgl_tabs_create(ctx->wrapper);
lvgl_tabs_set_mode(ctx->tabs, LVGL_TABS_MODE_SCROLLABLE);
for (size_t i = 0; i < ctx->groups.size(); i++) {
    auto* tab = lvgl_tabs_add_tab(ctx->tabs, ctx->groups[i].c_str());
    lv_obj_set_user_data(tab, (void*)(uintptr_t)i);
    lv_obj_add_event_cb(tab, onTabLongPressed, LV_EVENT_LONG_PRESSED, ctx);
}
lvgl_tabs_add_tab(ctx->tabs, "+");                       // aba para criar grupo
lvgl_tabs_set_selected(ctx->tabs, (uint32_t)ctx->group);
lv_obj_add_event_cb(ctx->tabs, onTabChanged, LV_EVENT_VALUE_CHANGED, ctx);
```

### 4.2 Abas customizadas (sem `lvgl_tabs`) — GpsViewer

`FlowAPP_Hub/Apps/GpsViewer/main/Source/app/Ui.cpp` **não** usa `lvgl_tabs`; constrói uma faixa própria de abas (`createTabStrip`, linhas 694–726) com 4 botões (Position/Sky/Signal/Status), um indicador de 2 px sob a aba ativa e navegação por grade:

```cpp
// TAB_NAMES: {tr_noop("Position"), tr_noop("Sky"), tr_noop("Signal"), tr_noop("Status")}
lv_obj_t* button = createBox(strip);
lv_obj_set_size(button, LV_PCT(25), LV_DPX(24));        // 4 abas, 25% cada
lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
lv_obj_set_style_outline_color(button, theme.accent, LV_STATE_FOCUS_KEY);
lv_obj_set_style_outline_width(button, 2, LV_STATE_FOCUS_KEY);
// indicador de 2px na aba ativa
lv_obj_t* indicator = createBox(button);
lv_obj_set_size(indicator, LV_PCT(70), 2);
lv_obj_align(indicator, LV_ALIGN_BOTTOM_MID, 0, 0);
lv_obj_add_event_cb(button, onTabButton, LV_EVENT_CLICKED, &ui);
// ...
lvgl_grid_navigation_add(strip);
```

Cada aba é uma classe com `create()/update()/clear()` (`GpsViewer/main/Source/app/Tabs.h`): `PositionTab`, `SkyTab`, `SignalTab`, `StatusTab`. O `update()` só altera o que mudou (usa `setLabelText()` que compara o texto antes de setar, para evitar redraws). O painel ativo é alternado escondendo os demais:

```cpp
// Ui.cpp, refresh()
for (int i = 0; i < TAB_COUNT; i++) {
    setHidden(ui.panels[i], i != ui.activeTab || showMessage);
}
```

A troca de aba aceita: teclas `1..4`, `Left/Right`, `,`/`.`/`espaço` (`onContentKey`), gesto de swipe esquerda/direita (`onContentGesture`, via `lv_indev_get_gesture_dir`) e clique (`onTabButton`).

### 4.3 Múltiplas views com `switchToMode` — MidiController

`FlowAPP_Hub/Apps/MidiController/main/Source/MidiController.h` declara `enum class MidiMode { HOME, KEYS, BEATS, ..., EUCLID, COUNT }` e um `build<X>View(MidiController*, lv_obj_t*)` por modo, cada um em um `ViewXxx.cpp`. A troca (`MidiController.cpp`, `switchToMode`, linhas 520–684) **destrói a árvore atual e reconstrói a nova** dentro de uma área de conteúdo fixa:

```cpp
void MidiController::switchToMode(MidiMode mode) {
    // ... fecha overlay, para timers, manda All-Notes-Off ...
    // anula TODOS os ponteiros de widget ANTES de deletar a árvore ...
    if (currentViewRoot_) {
        lv_obj_del(currentViewRoot_);
        currentViewRoot_ = nullptr;
    }
    currentMode_ = mode;
    switch (mode) {
        case MidiMode::HOME:  buildHomeView(contentArea_); break;
        case MidiMode::ARP:   buildArpView(this, contentArea_); break;
        // ... demais modos ...
    }
}
```

A estrutura fixa é montada em `createWidgetsImpl` (linhas 912–963): `toolbar_` + `mainWrapper_` + `contentArea_`. Cada `build<X>View` preenche `contentArea_`. O botão "Voltar" de cada view é `mcBackBtn(hdr, cbBack, mc, MC_W_M)` (ver `ViewArp.cpp` linhas 392–394), e `cbBack` faz `switchToMode(MidiMode::HOME)`.

O `UiKit.h` (`FlowAPP_Hub/Apps/MidiController/main/Source/UiKit.h`) centraliza paleta (`MC_BG()`, `MC_SURFACE()`, ...) e métricas fixas (`MC_ROW_H = 88`, `MC_BTN_H = 64`, `MC_W_S = 88`, ...), com helpers `mcContainer`, `mcRow`, `mcBtn`, `mcBackBtn`, `mcLabel`, `mcValue`, `mcHead`, `mcTitle`.

### 4.4 Múltiplas views com enum + rebuild deferido — AirMouse e SatelliteTracker

`FlowAPP_Hub/Apps/AirMouse/main/Source/AirMouse.h` (linhas 14–18) define:

```cpp
enum class AirMouseView { Main, Settings };
```

E `buildView()` (`AirMouse.cpp`, linhas 584–656) limpa a raiz (`lv_obj_clean`), anula todos os ponteiros e reconstrói toolbar + content conforme `ctx->view`; cada view é preenchida por um arquivo (`MainView.cpp`, `SettingsView.cpp`). A troca é **adiada** para o próximo tick do LVGL, porque o callback que dispara a troca pertence a um widget que o rebuild vai deletar:

```cpp
void showView(Context* ctx, AirMouseView view) {
    ctx->view = view;
    if (ctx->viewTimer == nullptr) {
        ctx->viewTimer = lv_timer_create(onViewTimer, 0, ctx);
        lv_timer_set_repeat_count(ctx->viewTimer, 1);   // one-shot
    }
}
void onViewTimer(lv_timer_t* t) {
    auto* ctx = static_cast<Context*>(lv_timer_get_user_data(t));
    ctx->viewTimer = nullptr;
    buildView(ctx);
}
```

`SatelliteTracker` usa o mesmo padrão com um `enum View` mais rico (`Map, Passes, Satellites, Groups, GroupList, Search, Rename, Settings`), `viewTitle()` para o título da toolbar e `onBackClicked()` com hierarquia de retorno (`SatelliteTracker.cpp`, linhas 127–171 e 639–645).

### 4.5 Múltiplas views com `ActiveView` — SerialConsole

`FlowAPP_Hub/Apps/SerialConsole/main/Source/SerialConsole.h` declara `enum class ActiveView { None, Connect, Console }` e `SerialConsole.cpp` alterna entre `showConnectView()` e `showConsoleView()` preenchendo um único `wrapperWidget`, escondendo/mostrando o botão `LV_SYMBOL_POWER` na toolbar:

```cpp
void showConsoleView(Context* app, Device* dev) {
    stopActiveView(app);
    app->activeView = Context::ActiveView::Console;
    consoleViewCreate(app->wrapperWidget, app, dev);
    lv_obj_set_hidden(app->disconnectButton, false);
}
void showConnectView(Context* app) {
    stopActiveView(app);
    app->activeView = Context::ActiveView::Connect;
    connectViewCreate(app->wrapperWidget, app);
    lv_obj_set_hidden(app->disconnectButton, true);
}
```

---

## 5. Listas e telas de configuração

### 5.1 Listas (`lvgl_list`) — TodoList

`FlowAPP_Hub/Apps/TodoList/main/Source/TodoList.cpp` usa `lvgl_list_create` + `lvgl_list_add_button`/`lvgl_list_add_text`:

```cpp
ctx->list = lvgl_list_create(ctx->wrapper);
lv_obj_set_width(ctx->list, LV_PCT(100));
lv_obj_set_flex_grow(ctx->list, 1);
lv_obj_add_event_cb(ctx->list, onListKey, LV_EVENT_KEY, ctx);
// linhas:
auto* row = lvgl_list_add_button(ctx->list, nullptr, nullptr);
// empty state / erro:
lvgl_list_add_text(ctx->list, tr("No tasks in this group"));
lvgl_list_hide_last_divider(ctx->list);
lvgl_grid_navigation_add(ctx->list);   // setas para navegar
```

Cada linha (`createRow`, linhas 230–269) é um botão com: caixinha de check (um `lv_obj` com borda e, quando concluída, um `LV_SYMBOL_OK` centralizado), título com `LV_LABEL_LONG_MODE_DOTS` e `flex_grow = 1`, e um `LV_SYMBOL_LIST` (opacidade 50%) quando há detalhes. Linhas respondem a `LV_EVENT_SHORT_CLICKED`, `LV_EVENT_LONG_PRESSED` (menu), `LV_EVENT_FOCUSED` (registra o item focado) e `LV_EVENT_KEY` (Espaço = concluir, Delete/Backspace = apagar).

### 5.2 Overlays de menu/settings como listas — GpsViewer

`FlowAPP_Hub/Apps/GpsViewer/main/Source/app/Ui.cpp` (`createOverlay`, `openMenu`, `openSettings`, linhas 291–469) monta um backdrop escurecido flutuante (`LV_OBJ_FLAG_FLOATING`, `bg_opa 60`) com uma `lv_list` centralizada (80% × 95%), título via `lv_list_add_text` e itens via `lv_list_add_button`. Cria um **grupo de foco próprio** para o overlay:

```cpp
ui->overlayGroup = lv_group_create();
if (ui->overlayGroup != nullptr) {
    lvgl_keyboard_set_active_group(ui->overlayGroup);
}
// item de voltar, no fim da lista:
addOverlayItem(ui, list, tr("< Back"), onMenuItem, (uint32_t)MenuItem::Back);
```

Configurações são **itens cíclicos** que atualizam o próprio rótulo ao clicar (`onSettingItem`, ex.: `tr("Units: %s")`). O resultado é salvo via `preferences` (ver seção 8).

### 5.3 Menu de seleção e tela "inválida" — Clock

`FlowAPP_Hub/Apps/Clock/main/Source/ClockUi.cpp` usa `window_manager_selection_dialog()` para o menu (escolher entre face analógica/digital e fullscreen), e um `lvgl_card_create()` centralizado (`LV_PCT(90)`, `max_width 480`) para o estado "Time not set", com ícone grande `LVGL_ICON_SHARED_WIFI`, título e botão de ação (linhas 197–240).

### 5.4 Tela de configurações (formulário) — AirMouse e SerialConsole

- **AirMouse** `SettingsView.cpp`: linhas de configuração com `lvgl_sliderbox_create` (sensibilidade, com rótulo de valor e passos `−/+`), `lv_switch_create` (orientação, auto-clutch), botão de ciclo (direção do ponteiro) e botão de calibrar.
- **SerialConsole** `ConnectView.cpp`: `lv_dropdown_create` (bus UART) + `lv_textarea_create` (baud rate) + `lv_button_create` ("Connect"), persistindo `bus`/`speed` em `preferences`.

### 5.5 Diálogos do window manager

API usada em vários apps (`<lvgl_window_manager/dialog.h>`):

- `window_manager_alert_dialog(appInstanceId, title, message, buttons, count, cb, userData)` — `Snake.cpp`, `Diceware.cpp`, `TwoEleven.cpp`.
- `window_manager_selection_dialog(appInstanceId, title, items, count, cb, userData)` — `Snake.cpp`, `TwoEleven.cpp`, `ClockUi.cpp`.
- `window_manager_input_dialog(appInstanceId, title, caption, initial, okText, cancelText, cb, userData)` — `TodoList.cpp` (novo/renomear grupo).

---

## 6. Navegação com botão "Voltar" e troca de página entre telas

Os apps implementam a navegação **dentro de uma única janela**, alternando o conteúdo (não criam janelas novas por tela). Três idiomas recorrentes:

### 6.1 Toolbar `nav_action` com `LV_SYMBOL_LEFT` (tela secundária → tela principal)

O botão de Voltar (topo-esquerda) aparece **apenas** nas telas secundárias; a tela principal usa `LV_SYMBOL_CLOSE` (fechar app) ou nenhum botão. Ex.: `AirMouse.cpp` (Settings → Main), `TodoList.cpp` (`createDetailView`, linha 329: `LV_SYMBOL_LEFT` → `onBack` que faz `queue(ctx, ActionType::CloseTask)`), `SatelliteTracker.cpp` (subtelas → tela anterior), `ToneUi.cpp`, `M5UnitTest/TestViewBase.cpp`.

### 6.2 Título da toolbar muda por tela

`TodoList.cpp`: `lvgl_toolbar_set_title(ctx->toolbar, tr("To-do"))` na lista e `lvgl_toolbar_set_title(ctx->toolbar, tr("Task"))` no detalhe. `SatelliteTracker.cpp` (`viewTitle`) retorna o título conforme `ctx->view`.

### 6.3 Troca deferida (one-shot timer)

`AirMouse` e `SatelliteTracker` trocam de view via `showView()` que agenda um `lv_timer` one-shot (`onViewTimer` → `buildView`). O comentário em `AirMouse.cpp` (linhas 319–320) explica o porquê:

> *"Widgets can't be rebuilt from inside a widget's own event callback (the rebuild deletes that widget mid-dispatch), so the switch happens on the next LVGL tick."*

`MidiController::switchToMode` faz o mesmo cuidado de outra forma: chama `lv_indev_wait_release(indev)` em todos os inputs antes e depois de reconstruir, para o toque que disparou a troca não "vazar" como clique na nova view (linhas 632–636 e 677–683).

### 6.4 Botão "Voltar" textual em overlays

Nos overlays de menu/settings, o item `"< Back"` fecha o overlay (GpsViewer `MenuItem::Back` / `SettingItem::Back`).

---

## 7. Gerenciamento de foco para teclado físico e touch

### 7.1 Navegação em grade (`<lvgl/grid_navigation.h>`)

- `lvgl_grid_navigation_add(container)` — as setas movem o foco **entre os filhos por posição** (ideal para grades de botões). Usado em: `Calculator.cpp` (via buttonmatrix), `Diceware.cpp` (footer), `MidiController.cpp` (linhas de modos), `Calendar/MonthGrid.cpp` (dias), `GpsViewer/Ui.cpp` (faixa de abas), `TodoList.cpp` (lista), `AirMouse/MainView.cpp` (pads).
- `lvgl_grid_navigation_focus_without_touch(container, child)` — foca um filho **apenas quando não há touchscreen** (Calendar).
- `lvgl_grid_navigation_remove`, `lvgl_grid_navigation_step`, `lvgl_grid_navigation_get_focused`, `lvgl_grid_navigation_is_container`, `lvgl_focus_hide_key_selection`.

### 7.2 Grupo de foco padrão e modo de edição

`Calculator.cpp` (linhas 355–361) mostra o padrão "só anexa ao grupo se há teclado físico":

```cpp
lv_group_t* group = lv_group_get_default();
if (group != nullptr && device_has_active_by_type(&KEYBOARD_TYPE)) {
    lv_group_add_obj(group, buttonmatrix);
    lv_group_focus_obj(buttonmatrix);
    lv_group_set_editing(group, true);
    lv_buttonmatrix_set_selected_button(buttonmatrix, EQUALS_BUTTON);
}
```

`device_has_active_by_type(&KEYBOARD_TYPE)` vem de `<tactility/device.h>`; `KEYBOARD_TYPE` de `<tactility/drivers/keyboard.h>`.

### 7.3 Grupo de foco próprio para overlays

`GpsViewer/Ui.cpp` confina as teclas ao overlay com `lvgl_keyboard_set_active_group(ui->overlayGroup)` e o libera com `lvgl_keyboard_set_active_group(nullptr)` (`releaseOverlayGroup`, linhas 234–241).

### 7.4 Distinguir teclado de touch

`GpsViewer/Ui.cpp` (linhas 475–478):

```cpp
bool isKeyInput() {
    lv_indev_t* indev = lv_indev_active();
    return indev != nullptr && lv_indev_get_type(indev) != LV_INDEV_TYPE_POINTER;
}
```

Usado para decidir se o Enter abre o menu, se a seleção da aba Signal move o foco para as barras, etc.

### 7.5 Teclas e atalhos (`LV_EVENT_KEY`)

- `lv_event_get_key(e)` retorna `LV_KEY_ESC`, `LV_KEY_BACKSPACE`, `LV_KEY_DEL`, `LV_KEY_LEFT/RIGHT/UP/DOWN`, ou o caractere. Ex.: `Calculator.cpp` (`onKey`, trata ESC para "sair do modo de edição", BACKSPACE/DEL/C/r/R e caracteres), `TodoList.cpp` (`onListKey`: Espaço/Delete/Backspace), `GpsViewer/Ui.cpp` (`onContentKey`: atalhos de letra `1..4`, `n`, `s`, `m`, `l` + setas).
- `lv_indev_wait_release(indev)` é usado para o `release` de um toque longo não disparar o clique seguinte (`TodoList.cpp` linhas 171–172) e em `MidiController::switchToMode`.

### 7.6 Detecção genérica de entrada — biblioteca `Input`

`FlowAPP_Hub/Libraries/Input/Include/input/AnyInput.h` oferece `AnyInput::available()` / `activity()` / `wait()` que agregam touch, teclado, mouse e trackball (ignorando um toque já em andamento na construção — usado para o toque que abriu o app não fechá-lo).

---

## 8. Convenções de layout, tamanhos, fontes e ícones

### 8.1 Tamanhos e espaçamentos

- **Unidades relativas/densidade:** `LV_PCT(n)`, `LV_SIZE_CONTENT`, `LV_DPX(n)` (pixel independente de densidade). Ex.: `LV_DPX(24)` na altura das abas do GpsViewer, `LV_DPX(4)`/`LV_DPX(6)`/`LV_DPX(12)` nos `PositionTab.cpp`, `LV_DPX(16)` no Diceware.
- **Flexbox:** `lv_obj_set_flex_flow(obj, LV_FLEX_FLOW_COLUMN|ROW|ROW_WRAP)`, `lv_obj_set_flex_align(...)`, `lv_obj_set_flex_grow(...)`. A janela raiz é tipicamente `flex column` com `pad_row 0` e `scrollable false`.
- **Paddings:** `lv_obj_set_style_pad_all/pad_row/pad_column/pad_hor/pad_ver`, `pad_gap`; margens via `lv_obj_set_style_margin_all` (AirMouse zera margem dos pads de clique por causa do anel de foco do tema).
- **"Plain wrapper":** criar container sem estilo (`lv_obj_remove_style_all`) é um helper recorrente — `createPlain` em `TodoList.cpp`, `createRow`/`createBox` em `GpsViewer`, `mcContainer` em `MidiController/UiKit.h`.
- **Tema responsivo:** `ClockUi.cpp` deriva paddings do tema com `lvgl_theme_lerp(8, 20, lvgl_theme_get_spacing())` e gap com `lvgl_theme_lerp(4, 10, ...)`; `lvgl_obj_add_edge_padding()` para respeitar as bordas.
- **Classes de tamanho:** `TamaTac/main/Source/Layout.h` é a referência mais completa de responsividade (Small/Medium/Large/XLarge/XXLarge + flags portrait/narrow/short, com paddings/gap por classe e `tamaContentCap`). Vários apps fazem uma checagem simples `(w < 280 || h < 180)` para modo compacto (AirMouse, Snake/TwoEleven, Diceware `small = lv_display_get_vertical_resolution(nullptr) < 200`).

### 8.2 Fontes (`<lvgl/fonts.h>`)

```c
enum LvglFontSize { FONT_SIZE_SMALL, FONT_SIZE_DEFAULT, FONT_SIZE_LARGE };
const lv_font_t* lvgl_get_text_font(enum LvglFontSize font_size);
uint32_t lvgl_get_text_font_height(enum LvglFontSize font_size);
const lv_font_t* lvgl_get_shared_icon_default_font(void);
const lv_font_t* lvgl_get_shared_icon_large_font(void);
```

Uso típico: `lv_obj_set_style_text_font(obj, lvgl_get_text_font(FONT_SIZE_SMALL), 0)`. Hierarquia: `FONT_SIZE_LARGE` para valores/destaques (relógio, coordenadas), `FONT_SIZE_DEFAULT` para corpo, `FONT_SIZE_SMALL` para legendas/labels secundários (muitas vezes com `lv_obj_set_style_text_opa(..., LV_OPA_70, 0)`). `lv_font_get_default()` também aparece (Snake/TwoEleven).

### 8.3 Ícones

Duas famílias reais, usadas juntas:

- **`LV_SYMBOL_*`** (fontes internas do LVGL): `LV_SYMBOL_CLOSE`, `LV_SYMBOL_LEFT`, `LV_SYMBOL_SETTINGS`, `LV_SYMBOL_REFRESH`, `LV_SYMBOL_POWER`, `LV_SYMBOL_PLUS`, `LV_SYMBOL_MINUS`, `LV_SYMBOL_OK`, `LV_SYMBOL_LIST`, `LV_SYMBOL_TRASH`, `LV_SYMBOL_PLAY/PAUSE/STOP`, `LV_SYMBOL_PREV/NEXT/MUTE/VOLUME_MID/VOLUME_MAX`, `LV_SYMBOL_EDIT`, `LV_SYMBOL_SAVE`, `LV_SYMBOL_DIRECTORY`, `LV_SYMBOL_WARNING`, `LV_SYMBOL_EYE_OPEN`, `LV_SYMBOL_UP`.
- **`LVGL_ICON_SHARED_*`** (fonte compartilhada do framework, `<lvgl/icons/shared.h>`): `LVGL_ICON_SHARED_MORE_VERT`, `LVGL_ICON_SHARED_WIFI`, `LVGL_ICON_SHARED_SETTINGS`, `LVGL_ICON_SHARED_CALENDAR_MONTH`, `LVGL_ICON_SHARED_KEYBOARD_ARROW_LEFT/RIGHT`, `LVGL_ICON_SHARED_USB`, `LVGL_ICON_SHARED_BLUETOOTH`, `LVGL_ICON_SHARED_REFRESH`, `LVGL_ICON_SHARED_CIRCLE`, `LVGL_ICON_SHARED_LISTS`, `LVGL_ICON_SHARED_LIST_ALT`, `LVGL_ICON_SHARED_GAMEPAD`, `LVGL_ICON_SHARED_MUSIC_NOTE`, `LVGL_ICON_SHARED_ELECTRIC_BOLT`, `LVGL_ICON_SHARED_AREA_CHART`, `LVGL_ICON_SHARED_HUB`, `LVGL_ICON_SHARED_DEVICES`, `LVGL_ICON_SHARED_KEYBOARD_ALT`.

Quando um ícone compartilhado é usado como **texto** de uma ação, a fonte do label deve ser trocada (ex.: `TodoList.cpp` linha 275, `GpsViewer/Ui.cpp` linha 684).

### 8.4 Cores

`lv_color_hex(0x...)`, `lv_palette_main(LV_PALETTE_GREEN|AMBER|...)` (Snake/TwoEleven nos placares), `lv_theme_get_color_primary(obj)` (Diceware), `lv_obj_get_style_text_color(obj, LV_PART_MAIN)` para herdar a cor do tema. O MidiController define paleta própria em `UiKit.h` (`MC_BG = 0x080C12`, etc.). O GpsViewer define `Theme` (dia/noite/mono) em `Tabs.h`.

### 8.5 Localização (i18n)

`FlowAPP_Hub/Libraries/AppLocalisation/Include/AppLocalisation.h`: `tr("...")` para textos traduzíveis, `tr_noop("...")` para tabelas constantes, `app_l10n_open("flowlab.<app>")`/`app_l10n_close()` ou o RAII `AppL10nScope("flowlab.airmouse")` (AirMouse). O domínio deve casar com o `app.id` do `manifest.properties` (ex.: `flowlab.calculator`, `flowlab.diceware`, `flowlab.twoeleven`, `flowlab.snake`, `flowlab.serialconsole`). Traduções ficam em `translations/<locale>.po`.

### 8.6 Persistência de configurações

`<tactility/preferences.h>` (`preferences_open/put_*/opt_*`) + `app_paths_get_user_data_path(app_id, file, ...)`; ex.: `Snake.cpp`, `TwoEleven.cpp`, `Clock/ClockSettings.cpp`, `TodoList.cpp`. O AirMouse grava via `file_ops_queue()` no kernel (flash não pode ser tocada na task LVGL — ver comentários em `AirMouse.cpp`).

---

## 9. O padrão "duas telas com navegação" (referência direta para o CelulaCarga)

O CelulaCarga precisa de **"escolha de modo → tela do modo"**. Os apps abaixo já resolvem exatamente esse problema e são os modelos a seguir:

### Modelo A — AirMouse (o mais próximo): `Main ↔ Settings`

1. `enum class AirMouseView { Main, Settings };` (`AirMouse.h`).
2. `buildView(ctx)` limpa a raiz, anula ponteiros e reconstrói **toolbar + content** conforme `ctx->view`; a toolbar de Settings ganha `lvgl_toolbar_set_nav_action(..., LV_SYMBOL_LEFT, onBackClicked, ...)`.
3. `showView(ctx, view)` agenda a troca num `lv_timer` **one-shot** (`onViewTimer → buildView`), evitando deletar o widget dentro do próprio callback.
4. Cada tela vive num arquivo: `MainView.cpp` / `SettingsView.cpp`, preenchendo `ctx->content`.

### Modelo B — MidiController: "grade de modos → tela do modo"

1. `enum class MidiMode { HOME, KEYS, ... }` (`MidiController.h`).
2. `buildHomeView()` monta a **grade de escolha de modo** (3×5, com `lvgl_grid_navigation_add` por linha).
3. `switchToMode(mode)` destrói `currentViewRoot_` e chama `build<X>View(contentArea_)`; cada `ViewXxx.cpp` tem header com botão `"<"` (`mcBackBtn`) que volta a `HOME`.
4. `UiKit.h` centraliza paleta e métricas para todas as telas terem a mesma "cara".

### Modelo C — SerialConsole: `Connect → Console`

`enum class ActiveView { None, Connect, Console }` + `showConnectView()`/`showConsoleView()` preenchendo um `wrapperWidget`, com `LV_SYMBOL_POWER` na toolbar para desconectar/voltar.

### Resumo do que é comum aos três

- Uma **única janela** (`window_manager_create`) e um `Context` que guarda a view atual e os ponteiros `lv_obj_t*`.
- Toolbar com `lvgl_toolbar_set_nav_action(LV_SYMBOL_LEFT, onBack, ctx)` na tela secundária e título trocado por tela.
- Troca de tela **deferida** (one-shot timer) ou via `switchToMode` com `lv_indev_wait_release`, para não reconstruir dentro do callback do widget que será deletado.
- `lvgl_grid_navigation_add` nos contêineres de botões para suportar teclado físico/encoder.

---

## Recomendações para o app CelulaCarga

1. **Siga o modelo AirMouse de "duas telas".** Defina `enum class CelulaCargaView { ModeSelection, Mode }` no Context, monte `buildView()` que reconstrói toolbar + content, e use `showView()` com `lv_timer` one-shot (padrão exato de `AirMouse.cpp` `showView`/`onViewTimer`). A tela de escolha de modo usa toolbar sem `nav_action` (ou `LV_SYMBOL_CLOSE` para fechar o app); a tela do modo usa `lvgl_toolbar_set_nav_action(toolbar, LV_SYMBOL_LEFT, onBack, ctx)` para voltar.

2. **Construa a tela de escolha de modo como grade de botões** (modelo `MidiController::buildHomeView`): linhas `flex` com `lvgl_set_flex_grow` (para preencher a altura), botões com largura calculada por `(W - padding - gaps)/N`, rótulo centralizado e `lvgl_grid_navigation_add(row)` em cada linha. Reserve um botão por modo de operação da célula de carga (ex.: leitura direta, tara, calibração), com cor de borda/accent por modo como o `MODE_COLOR(i)` do MidiController.

3. **Centralize paleta e métricas num "UiKit" próprio** (como `MidiController/UiKit.h`): constantes de cores, alturas de linha/status e helpers `container/row/button/label`. Isso garante que a tela de modo e a de seleção tenham visual consistente e facilita ajustar para a tela da JC8012P4A1C.

4. **Na tela do modo, coloque leitura em destaque e controles em linhas inferiores**, seguindo o `ViewArp.cpp` (header com Voltar + título, linha de controles, linha de status, área de leitura com `flex_grow`). Use `FONT_SIZE_LARGE`/`FONT_SIZE_DEFAULT` para o valor medido e `FONT_SIZE_SMALL` (opacidade ~70%) para unidades e rótulos, como em `ClockUi.cpp` e `GpsViewer/PositionTab.cpp`.

5. **Garanta foco por teclado e touch desde o início:** aplique `lvgl_grid_navigation_add()` em toda grade de botões, e use `device_has_active_by_type(&KEYBOARD_TYPE)` (como `Calculator.cpp`) antes de `lv_group_focus_obj`/`lv_group_set_editing` para só ativar o modo de foco quando houver teclado físico. Para telas/overlays que não devem "vazar" o foco, confina teclas com um grupo próprio + `lvgl_keyboard_set_active_group()` (padrão `GpsViewer/Ui.cpp`).

6. **Persista o modo escolhido e os parâmetros via `preferences`** (`app_paths_get_user_data_path("flowlab.celulacarga", "celulacarga.properties", ...)` + `preferences_put_*/opt_*`), como fazem `Snake.cpp`, `TwoEleven.cpp` e `Clock/ClockSettings.cpp`. Use `AppLocalisation.h` (`tr(...)`) em todos os textos e crie `translations/pt-BR.po` para os rótulos das duas telas.

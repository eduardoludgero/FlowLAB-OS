# Separação de Código nos Apps do FlowLAB-OS

> Especialidade: **Separação de código** (pastas, `.cpp`/`.h`).
> Fonte: código real em `FlowAPP_Hub/Apps` e `FlowAPP_Hub/Libraries`.
> App-alvo (citado apenas pelo nome, não analisado): **CelulaCarga**.

## Visão geral

Os apps do FlowLAB-OS seguem uma estrutura de projeto única, herdada do Tactility:

```
<App>/
├── CMakeLists.txt            # raiz: tactility_project_pre/post
├── manifest.properties
├── icon.svg / icon_mono.svg
├── translations/*.po
├── README.md / LICENSE / docs/ (opcionais)
└── main/
    ├── CMakeLists.txt        # registra os fontes + libs
    ├── Source/               # .c/.cpp/.h do app
    └── Include/              # (apenas alguns apps) headers públicos
```

O `main/CMakeLists.txt` usa `file(GLOB_RECURSE SOURCE_FILES Source/*.c*)` e registra tudo em
`tactility_component_register(...)` — ou seja, **a árvore de pastas dentro de `main/Source/` é
organização humana, não imposição do build**. Exemplos reais:

- `Apps/GpsViewer/main/CMakeLists.txt:3` → `file(GLOB_RECURSE SOURCE_FILES Source/*.c*)`
- `Apps/MidiController/main/CMakeLists.txt:3` → idem
- `Apps/MystifyDemo/main/CMakeLists.txt:3-5` → adiciona também `Gfx` e `Input` com `INCLUDE_DIRS "Include"`

As bibliotecas compartilhadas (`FlowAPP_Hub/Libraries/*`) são consumidas via caminhos relativos
`../../../Libraries/<Lib>`, cada uma com `Include/` + `Source/` próprios.

Há **duas convenções coexistindo**:

1. **Headers colocalizados em `Source/`** (o padrão dominante): `GpsViewer` e `MidiController`
   mantêm `.h` ao lado do `.cpp`, incluídos com aspas relativas (`#include "AppContext.h"`,
   `#include "../core/GnssModel.h"`).
2. **`Include/` + `Source/` separados**: `MystifyDemo` (e as bibliotecas `Gfx`, `Input`,
   `AppLocalisation`, `Bleep`) separam os headers públicos em `Include/`, adicionados ao
   include path e consumidos com `<...>`.

---

## 1. Pares `.h`/`.cpp` e o uso de `#pragma once`

**Todos** os headers C++ usam `#pragma once` como guarda de inclusão (nenhum usa
`#ifndef`/`#define` tradicional). Exemplos reais:

| Arquivo | Trecho |
|---|---|
| `Apps/GpsViewer/main/Source/app/AppContext.h:2` | `#pragma once` |
| `Apps/GpsViewer/main/Source/app/Tabs.h:2` | `#pragma once` |
| `Apps/GpsViewer/main/Source/core/Format.h:2` | `#pragma once` |
| `Apps/MidiController/main/Source/MidiController.h:1` | `#pragma once` |
| `Apps/MidiController/main/Source/Sequencer.h:1` | `#pragma once` |
| `Apps/MystifyDemo/main/Include/Application.h:1` | `#pragma once` |
| `Libraries/AppLocalisation/Include/AppLocalisation.h:2` | `#pragma once` |

O padrão de **par `.h`/`.cpp`** é: o header declara a classe/struct + os protótipos de funções
livres; o `.cpp` implementa. Pares reais em `GpsViewer`:

- `app/Recorder.h` ↔ `app/Recorder.cpp` (classe `Recorder`; `Recorder.h:12-31` declara, o `.cpp` implementa)
- `app/Sources.h` ↔ `app/Sources.cpp` (classe `GpsSource`)
- `core/GnssModel.h` ↔ `core/GnssModel.cpp` (classe `GnssModel`)
- `core/Format.h` ↔ `core/Format.cpp` (apenas funções livres e `enum class`)
- `core/Settings.h` ↔ `core/Settings.cpp` (`struct Settings` + `parseSettings`/`serializeSettings`)

Em `MidiController`: `MidiController.h/.cpp`, `Sequencer.h/.cpp`, `LcdDisplay.h/.cpp`,
`GroveLookup.h/.cpp`, `EncoderInput.cpp` (sem header próprio).

Há também **headers "header-only"** (classe inteira inline), usados quando o código é pequeno e/ou
genérico:

- `Apps/MystifyDemo/main/Include/MystifyDemo.h` — a classe `MystifyDemo` inteira (286 linhas) vive só
  no header, com membros `inline` e `static constexpr`; não existe `MystifyDemo.cpp`.
- `Apps/MidiController/main/Source/UiKit.h` — um "kit de widgets" todo em `static inline`
  (ver seção 4).

Regra prática observada: **o `.cpp` inclui o próprio header primeiro**, para garantir que o header
é autossuficiente. Ex.: `GpsViewer/main/Source/app/Ui.cpp:2` começa com `#include "Ui.h"`.

---

## 2. Funções estáticas de escopo de arquivo vs. funções livres vs. classes

Coexistem três estilos de escopo para helpers internos:

**(a) Anonymous namespace (`namespace { ... }`)** — o padrão C++ idiomático, usado em `GpsViewer`:

- `GpsViewer/main/Source/app/Main.cpp:24-141` — helpers `settingsPath`, `loadSettings`, `saveSettings`,
  `run(...)` ficam dentro de `namespace { ... }`; o `main` `extern "C"` fica fora.
- `GpsViewer/main/Source/app/Ui.cpp:23-68` (constantes e enums internos) e `:103-835` (todas as
  funções de UI: `build`, `refresh`, `updateHeader`, `onMenuItem`, etc.).
- `GpsViewer/main/Source/app/Sources.cpp:10-70` (`copyTalker`, `toGnssEvent`, `QueuedEvent`, `setStatus`).
- `GpsViewer/main/Source/app/StatusTab.cpp:12-65` (`dopQualityWord`, `createRow`, `createSpacer`, `createBlock`).

**(b) `static` de escopo de arquivo (estilo C)** — usado em `MidiController` (que não usa namespace):

- `MidiController/main/Source/ViewBeats.cpp`:
  - `:17` → `static const char* TRACK_NAMES[] = { "KICK", "SNRE", "HHAT", "OPEN" };`
  - `:36` → `static void refreshStepBtn(MidiController* mc, int track, int step) { ... }`
  - `:80` → `static void cbBack(lv_event_t* e) { ... }`
  - callbacks de botão `cbStepBtn`, `cbPlayStop`, `cbClear`, `cbBpmDown`, `cbBpmUp` são todos `static`.

**(c) `static` em C puro** (apps em C):

- `Apps/HelloWorld/main/Source/main.c:16` → `static void create_widgets(lv_obj_t* parent, void* userData)`
- `Apps/Rcc700/main/Source/tactility.c:28` → `static char* get_default_output_path(const char* input_path)`

**Funções livres** (não-membro, declaradas no header e definidas no `.cpp`) são usadas para a "API" de
um módulo quando não há estado encapsulado — muito comum em `GpsViewer`:

- `GpsViewer/main/Source/app/Ui.h:10-19` declara `uiAllocate`, `uiFree`, `uiCreateWidgets`,
  `uiDestroyWidgets`, `setNightMode` (todas livres, dentro de `namespace gpsviewer`).
- `GpsViewer/main/Source/app/Widgets.h:14-55` — `createBox`, `createLabel`, `drawText`, `fixColor`,
  `fixText`, etc., todas funções livres.
- `GpsViewer/main/Source/core/Format.h:21-35` — `estimatedAccuracyMeters`, `formatCoordinate`,
  `formatSpeed`, `formatDuration`, etc.

**Classes** são usadas quando há estado + ciclo de vida (RAII) ou callbacks estáticos:

- `GpsViewer`: `Recorder` (buffer + FILE*), `GpsSource` (task + queue + subscription), `GnssModel`
  (estado de parsing), e as "views" `StatusTab`/`SignalTab`/`SkyTab`/`PositionTab`/`MessageCard`
  (guardam ponteiros de widgets).
- `MidiController`: `class MidiController final` (o controlador central) e `class Sequencer`
  (timer + passos). `MidiController` usa `static MidiController* s_instance` (`MidiController.h:158`)
  e callbacks privados `static void cbUiTimer(...)`, `static void cbModeBtn(...)` etc.
  (`MidiController.h:570-575`).

Regra prática: **lógica pura (formatação, parsing, funções de desenho) → função livre; estado com
ciclo de vida/tarefa/recurso → classe; helper interno de um único `.cpp` → anonymous namespace (C++)
ou `static` (C).**

---

## 3. Structs de contexto passadas como `userData` para callbacks

O padrão universal é: **o app aloca um struct de contexto e o passa como `void* userData` ao
gerenciador de janelas / aos callbacks LVGL**, que fazem `static_cast` de volta.

**(a) `GpsViewer` — `AppContext` + `UiState`:**

`AppContext` (`GpsViewer/main/Source/app/AppContext.h:40-62`) é o estado compartilhado entre a task
do app e a thread LVGL, com mutex e atomics:

```cpp
struct AppContext {
    AppInstanceId appInstanceId = 0;
    char dataDirectory[PATH_LENGTH] = "";
    SemaphoreHandle_t mutex = nullptr;      // guarda o bloco abaixo
    GnssModel model;
    Settings settings;
    SourceStatus status = SourceStatus::NoReceiver;
    // ...
    std::atomic<uint32_t> requests {0};
    std::atomic<uint32_t> recordingToggles {0};
    UiState* ui = nullptr;                  // thread LVGL apenas
};
```

O contexto é passado na criação da janela e desempacotado no callback:

- `Main.cpp:81` → `window_manager_create_ext(context.appInstanceId, uiCreateWidgets, uiDestroyWidgets, &context);`
- `Ui.cpp:851-856`:
  ```cpp
  void uiCreateWidgets(lv_obj_t* root, void* userData) {
      auto* context = static_cast<AppContext*>(userData);
      UiState& ui = *context->ui;
      ui.root = root;
      build(ui);
  }
  ```

Há ainda um segundo struct, `UiState` (`Ui.cpp:70-101`), que guarda **apenas o estado da thread LVGL**
(ponteiros de widgets, `Theme`, abas, overlay). Ele é alocado com `tt::newObject<UiState>()`
(`Ui.cpp:837-843`) e recuperado nos callbacks via `static_cast<UiState*>(lv_event_get_user_data(event))`
(usado em dezenas de callbacks, ex. `Ui.cpp:268, 285, 355, 427, 482, 597`).

O RAII de lock do contexto é a classe `ContextLock` (`AppContext.h:64-73`):

```cpp
class ContextLock {
public:
    explicit ContextLock(AppContext& context) : context(context) { xSemaphoreTake(context.mutex, portMAX_DELAY); }
    ~ContextLock() { xSemaphoreGive(context.mutex); }
    ContextLock(const ContextLock&) = delete;
    ContextLock& operator=(const ContextLock&) = delete;
private:
    AppContext& context;
};
```

**(b) `MidiController` — a própria instância como `userData`:**

- `main.cpp:36` → `window_manager_create(app_instance_id, MidiController::createWidgets, mc.get());`
- `MidiController.h:98-99` → `static void createWidgets(lv_obj_t* parent, void* userData);` com o
  comentário "`userData` is the `MidiController*` for this instance".
- Em `ViewBeats.cpp` os callbacks recuperam o controlador:
  ```cpp
  static void cbBack(lv_event_t* e) {
      auto* mc = static_cast<MidiController*>(lv_event_get_user_data(e));
      if (mc) mc->switchToMode(MidiMode::HOME);
  }
  ```

**(c) `MystifyDemo` — struct local como `userData` de diálogo:**

- `Main.cpp:25-40` define um `struct DialogState { TaskEventGroup eventGroup {}; uint32_t closedBit = 0; }`
  e o passa ao callback do `window_manager_alert_dialog`, recuperando com
  `static_cast<DialogState*>(userData)` (`Main.cpp:38`).

**(d) Estado por-view como structs aninhados** (sem `userData`, mas mesmo espírito):

`MidiController.h` guarda o estado de cada view em **structs internos** da classe —
`KeysState` (`:167-186`), `BeatsState` (`:187-196`), `XYState`, `ArpState`, `ZenState`, etc. Cada
`View*.cpp` acessa `mc->beats_`, `mc->arp_`, etc. Isso substitui "um `userData` por view" por
"um membro estruturado por view".

---

## 4. O padrão "uma view por arquivo"

**(a) `GpsViewer` — `app/*.cpp` (UI) + `core/*.cpp` (domínio):**

A UI é dividida em um arquivo por "tela/aba":

```
main/Source/
├── app/
│   ├── Main.cpp          # entry point + loop de eventos
│   ├── AppContext.h      # struct de contexto + ContextLock
│   ├── Ui.h/.cpp         # janela, overlay, menu, timer (a "cola")
│   ├── Tabs.h            # declara as classes das abas (header)
│   ├── StatusTab.cpp     # uma view por arquivo
│   ├── SignalTab.cpp
│   ├── SkyTab.cpp
│   ├── PositionTab.cpp
│   ├── MessageCard.cpp
│   ├── Widgets.h/.cpp    # primitivas de UI compartilhadas
│   ├── Theme.cpp         # tema
│   ├── Sources.h/.cpp    # GpsSource (task leitora)
│   └── Recorder.h/.cpp   # gravação NMEA
└── core/                 # lógica de domínio, sem LVGL
    ├── Format.h/.cpp
    ├── GnssModel.h/.cpp
    ├── GnssTypes.h/.cpp
    ├── NmeaWriter.h/.cpp
    ├── SatelliteDb.h/.cpp
    ├── Settings.h/.cpp
    └── SunTimes.h/.cpp
```

As quatro abas são **classes** declaradas todas juntas em `Tabs.h` (`StatusTab`, `SignalTab`,
`SkyTab`, `PositionTab`, `MessageCard` — `Tabs.h:52-168`) e implementadas **uma por `.cpp`**
(`StatusTab.cpp`, `SignalTab.cpp`, `SkyTab.cpp`, `PositionTab.cpp`, `MessageCard.cpp`). O `Ui.cpp`
instancia as quatro no `UiState` (`Ui.cpp:96-99`) e chama `create`/`update`/`clear` de cada uma.

A fronteira `app/` vs `core/` é nítida: **`core/` não inclui LVGL** (só `<cstdint>`, `<cstddef>` etc.),
enquanto `app/` inclui `<lvgl.h>`. Ex.: `core/Format.h:4` inclui apenas `<cstddef>`.

**(b) `MidiController` — `View*.cpp` + `UiKit.h`:**

Cada instrumento/modo é um arquivo `View*.cpp` com uma função de construção livre
`buildXxxView(MidiController* mc, lv_obj_t* parent)`, declarada em `MidiController.h:56-70`:

```cpp
void buildKeysView      (MidiController* mc, lv_obj_t* parent);
void buildBeatsView     (MidiController* mc, lv_obj_t* parent);
void buildXYPadView     (MidiController* mc, lv_obj_t* parent);
// ... ViewArp, ViewChord, ViewLfo, ViewZen, ViewDrop, ViewRng, ViewRaga,
//     ViewDimensions, ViewBaby8, ViewTb3po, ViewEuclid, ViewGrid
```

Arquivos: `ViewKeys.cpp`, `ViewBeats.cpp`, `ViewXYPad.cpp`, `ViewArp.cpp`, `ViewBaby8.cpp`,
`ViewChord.cpp`, `ViewDimensions.cpp`, `ViewDrop.cpp`, `ViewEuclid.cpp`, `ViewGrid.cpp`,
`ViewLfo.cpp`, `ViewRaga.cpp`, `ViewRng.cpp`, `ViewTb3po.cpp`, `ViewZen.cpp` — **15 arquivos, uma
view por arquivo**. Cada um define helpers `static` e termina com a função `buildXxxView(...)`
(ex.: `ViewBeats.cpp:149` `void buildBeatsView(MidiController* mc, lv_obj_t* parent)`).

As primitivas visuais compartilhadas ficam no **`UiKit.h`** (`MidiController/main/Source/UiKit.h`),
todo `static inline`, com paleta (`MC_BG()`, `MC_PANEL()`, `MC_PRIMARY()`...) e métricas
(`MC_ROW_H`, `MC_BTN_H`, `MC_W_S`...) e builders (`mcContainer`, `mcButton`, `mcLabel`, `mcRow`,
`mcBtn`, `mcPrimaryBtn`, `mcBackBtn`, `mcValue`, `mcHead`, `mcTitle`). O cabeçalho (`:6-17`) explica
que ele "reseta" os estilos do tema global Material para os valores fixos que os layouts esperam.

Contraste de estilo: **`GpsViewer` encapsula cada view como classe; `MidiController` usa função
livre + estado por struct aninhado.** Ambos atingem "uma view por arquivo".

---

## 5. Separação `Include/` vs. `Source/`

`MystifyDemo` é o exemplo canônico de separação física entre headers e implementação **dentro de um app**:

```
MystifyDemo/main/
├── Include/
│   ├── Application.h      # declara runApplication(gfx::Target*, AnyInput*)
│   └── MystifyDemo.h      # classe header-only MystifyDemo
└── Source/
    ├── Application.cpp    # implementa runApplication
    └── Main.cpp           # extern "C" main
```

`Application.h` declara apenas o contrato público:

```cpp
#pragma once
#include <gfx/Gfx.h>
#include <input/AnyInput.h>
void runApplication(gfx::Target* target, AnyInput* input);
```

E o `CMakeLists.txt` (`main/CMakeLists.txt:11`) adiciona `INCLUDE_DIRS "Include" ...`.

As **bibliotecas** seguem a mesma separação, com um subdiretório que espelha o namespace:

- `Libraries/Gfx/Include/gfx/*.h` + `Libraries/Gfx/Source/*.cpp` → `#include <gfx/Gfx.h>`, namespace `gfx`.
- `Libraries/Input/Include/input/*.h` + `Libraries/Input/Source/*.cpp` → `#include <input/AnyInput.h>`.
- `Libraries/AppLocalisation/Include/AppLocalisation.h` + `Source/AppLocalisation.c` (C puro).
- `Libraries/Bleep/Include/Bleep/*.h` → namespace `bleep`.

O `Gfx.h` (`Libraries/Gfx/Include/gfx/Gfx.h`) é um **header "umbrella"** que apenas inclui os demais
(`Canvas.h`, `DirtyRegions.h`, `DisplaySink.h`, `Font.h`, `Rect.h`, `Sink.h`, `Surface.h`,
`Target.h`, `Text.h`) — padrão típico de biblioteca.

**Contraste importante:** `GpsViewer` e `MidiController` **não** usam `Include/`; mantêm `.h` e `.cpp`
colocalizados em `main/Source/`, incluídos com aspas relativas. A escolha `Include/`+`Source/` aparece
principalmente quando o código é pensado como **biblioteca reutilizável** (Gfx, Input, AppLocalisation,
Bleep) e no app `MystifyDemo` que é um "demo de biblioteca".

---

## 6. Uso de `extern "C"` para a função `main` em apps C++

Todo app C++ envolve `main` com `extern "C"` para que o carregador/scheduler (que chama `main` com
linkagem C) o encontre. Duas formas são usadas:

**(a) Forma de bloco** (mais comum):

- `MidiController/main/Source/main.cpp:13-64`:
  ```cpp
  extern "C" {
  int main(int argc, char* argv[]) {
      AppInstanceId app_instance_id = app_scheduler_current_app_id();
      auto mc = std::make_unique<MidiController>();
      // ...
      return 0;
  }
  }
  ```
- `MystifyDemo/main/Source/Main.cpp:61-128` — idem.

**(b) Forma de função única:**

- `GpsViewer/main/Source/app/Main.cpp:145`:
  ```cpp
  extern "C" int main(int argc, char* argv[]) {
      (void)argc; (void)argv;
      using namespace gpsviewer;
      AppL10nScope l10n(APP_ID);
      auto* context = tt::newObject<AppContext>();
      // ...
  }
  ```

A busca por `extern "C"` em `FlowAPP_Hub/Apps` retorna ~58 ocorrências, cobrindo a maioria dos apps
(`Calculator`, `GPIO`, `AirMouse`, `Diceware`, `Clock`, `Calendar`, `Tone`, `Snake`, `TodoList`,
`SatelliteTracker`, `Maps`, etc.). O `Doom` também usa `extern "C"` para **interoperar com código C**
(doomgeneric): ex. `Doom/main/Source/DoomMain.cpp:82` → `extern "C" { char doomMain_savedir[128] = ""; }`.

Na direção inversa, o header **C** `AppLocalisation.h` se protege para ser incluído de C++:

```cpp
#ifdef __cplusplus
extern "C" {
#endif
void app_l10n_open(const char* app_id);
void app_l10n_close(void);
#ifdef __cplusplus
}
// e, só em C++, o RAII:
struct AppL10nScope { ... };
#endif
```

(`Libraries/AppLocalisation/Include/AppLocalisation.h:11-33`). Assim o mesmo header serve ao app C
(`HelloWorld` chama `app_l10n_open/close`) e ao app C++ (que usa `AppL10nScope l10n(APP_ID)`).

---

## 7. Namespaces e organização de classes vs. structs

**Apps que usam namespace:**

- `GpsViewer` usa **um único namespace** `gpsviewer` em todos os headers/sources (13 headers com
  `namespace gpsviewer {`). Ex.: `AppContext.h:14`, `Tabs.h:10`, `Sources.h:16`, `Ui.h:8`,
  `Widgets.h:9`, `Format.h:6`, `GnssModel.h:9`, `Settings.h:8`, `SunTimes.h:4`, etc.
  - `enum class` para enums com escopo: `SourceStatus` (`AppContext.h:19`), `FixType` (`GnssModel.h:11`),
    `Units`/`CoordinateFormat` (`Format.h:8-18`), `Overlay`/`MenuItem`/`SettingItem` (`Ui.cpp:46-66`).
  - `struct` para dados puros (agregados): `AppContext`, `Theme` (`Tabs.h:12-29`), `TabView`
    (`Tabs.h:39-46`), `GnssSnapshot` (`GnssModel.h:28-53`), `UtcDateTime` (`GnssModel.h:17-25`),
    `Settings` (`Settings.h:10-14`).
  - `class` para estado com comportamento: `ContextLock`, `Recorder`, `GpsSource`, `GnssModel`, e as
    abas.

**Apps que NÃO usam namespace:**

- `MidiController` usa o **namespace global**: `class MidiController final` e dezenas de funções livres
  (`buildXxxView`, `encoderInit`, `ragaTogglePlay`, ...) sem namespace. Enums `MidiTransport`/`MidiMode`
  são `enum class` globais (`MidiController.h:22-49`).
- `MystifyDemo` também usa o global para a classe `MystifyDemo` e `runApplication`, mas consome os
  namespaces das bibliotecas (`gfx::Target`, `gfx::Surface`, `gfx::Prepare`).

**Bibliotecas com namespace:**

- `gfx` (`Libraries/Gfx/Include/gfx/*.h`, 9 headers com `namespace gfx {`), com detalhe interno
  `gfx::detail` (`Libraries/Gfx/Source/ColorUtils.h:8` → `namespace gfx::detail {`).
- `bleep` (`Libraries/Bleep/Include/Bleep/*.h`).
- Exceção: `AnyInput` (`Libraries/Input/Include/input/AnyInput.h:16`) é uma `class` **no namespace global**
  (não `namespace input`), apesar do caminho `input/AnyInput.h`.

**Heurística observada (classes vs. structs):**

| Tem... | Usa | Exemplo |
|---|---|---|
| Só dados (agregado, cópia simples) | `struct` | `AppContext`, `Settings`, `GnssSnapshot`, `Theme`, `TabView` |
| Estado + métodos/lifecycle/RAII | `class` | `Recorder`, `GpsSource`, `GnssModel`, `ContextLock`, `MidiController`, `Sequencer` |
| Enums com escopo | `enum class` | `FixType`, `Units`, `MidiMode` |
| Estado por view | `struct` aninhado na classe | `MidiController::BeatsState`, `KeysState`, etc. |

---

## 8. Apps simples em C vs. apps grandes em C++

**Apps simples em C** (um ou dois `.c`, sem `.h`, sem classes/namespace):

- `HelloWorld/main/Source/main.c` (56 linhas): `static void create_widgets(...)` + `int main(...)`;
  usa a API C do window manager e `app_l10n_open/close` em vez do RAII. Não há `.h` próprio.
- `Rcc700/main/Source/` → `rcc700.c` (753 linhas, um mini-compilador C self-hosted inteiro num único
  arquivo, com globais e shims libc) + `tactility.c` (shim de plataforma). Não há separação em módulos.
- `Xcc700/main/Source/` → `xcc700.c` (700 linhas) + `tactility.c`, mesmo padrão.

O caso `Rcc700` ilustra a técnica de **renomear `main`/`open` via build para colocar um shim** sem
alterar o fonte portado — `Rcc700/main/CMakeLists.txt:13-17`:

```cmake
set_source_files_properties(Source/rcc700.c
    TARGET_DIRECTORY ${RCC700_TARGET}
    PROPERTIES
        COMPILE_DEFINITIONS "open=rcc700_open"
        COMPILE_OPTIONS "-Umain;-Dmain=rcc700_main;-fno-builtin;-Wno-builtin-declaration-mismatch;-Wno-misleading-indentation"
)
```

E `tactility.c:1-25` fornece o `main()` real e `rcc700_open()`, que traduzem as flags newlib para as
da plataforma.

**Apps grandes em C++** (muitos `.cpp`/`.h`, classes/structs/namespace):

- `GpsViewer` — 26 arquivos `.cpp/.h` organizados em `app/` + `core/` (a referência mais completa).
- `MidiController` — ~15 `View*.cpp` + controladores (`MidiController`, `Sequencer`, `LcdDisplay`,
  `GroveLookup`, `EncoderInput`) + `UiKit.h`.
- `Maps` (`Maps/main/Source/app/MapApp.cpp`), `Doom` (com a pasta `doomgeneric/`), `MystifySpiDemo`
  (vários subapps `ili9341-panel-module/`, `paneldashboard/`), `WebServer` (`webserver-module/` +
  `webserver/`), `Screensaver` (`screensaver-module/` + `screensaver/`).

A correlação é clara: **quanto mais complexo o app (múltiplas telas, hardware, estado persistente),
mais ele migra para C++ com namespace + classes + um arquivo por responsabilidade.**

---

## Regras práticas extraídas (síntese)

1. **Estrutura canônica de app** = raiz `CMakeLists.txt` + `main/CMakeLists.txt` + `main/Source/`
   (e opcionalmente `main/Include/`); o build usa `file(GLOB_RECURSE ... Source/*.c*)`.
2. **`#pragma once` sempre**; o `.cpp` inclui o próprio `.h` primeiro.
3. **Um namespace por app** (`gpsviewer`) para apps maduros; apps médios podem viver no global
   (`MidiController`). Bibliotecas usam namespace com nome próprio (`gfx`, `bleep`) e `Include/`+`Source/`.
4. **Uma view/tela por arquivo** (`View*.cpp` / `*Tab.cpp`), com primitivas compartilhadas num header
   (`UiKit.h` / `Widgets.h`) e estado da view num `struct` aninhado ou numa classe.
5. **Domínio (`core/`) separado da UI (`app/`)**: `core/` não inclui LVGL.
6. **Contexto da app num `struct`** passado como `void* userData`, recuperado com `static_cast`;
   lock via RAII (`ContextLock`); estado só-da-UI num segundo struct (`UiState`).
7. **`extern "C" int main(...)`** em todo app C++.
8. **Helpers internos** → anonymous namespace (C++) ou `static` (C), nunca no header.
9. **`struct` para dados, `class` para estado+comportamento, `enum class` para enums com escopo.**
10. **C para apps triviais/portados** (`HelloWorld`, `Rcc700`, `Xcc700`); **C++ para apps com várias
    telas e hardware.**

---

## Recomendações para o app CelulaCarga

Com base nos padrões reais acima (especialmente a divisão `app/`+`core/` do `GpsViewer` e o
"uma view por arquivo" do `MidiController`), proponho a seguinte divisão de módulos/pastas para o
**CelulaCarga** (citado aqui apenas como alvo; sem inspecionar seu conteúdo atual):

**Estrutura sugerida (colocalizando `.h`/`.cpp` em `main/Source/`, padrão `GpsViewer`):**

```
CelulaCarga/main/Source/
├── main.cpp                # extern "C" int main + loop de eventos + window_manager_create
├── CelulaCargaApp.h/.cpp   # controlador central (equivalente a MidiController/GnssModel)
├── AppContext.h            # struct de contexto + ContextLock (equivalente a AppContext.h)
├── core/                   # domínio, SEM LVGL (equivalente a GpsViewer/core)
│   ├── SensorHx711.h/.cpp  # driver/abstração do HX711 (leitura, tara, calibração)
│   └── Escala.h/.cpp       # lógica de conversão ADC→peso, unidades, filtros
└── app/                    # UI, COM LVGL
    ├── Ui.h/.cpp           # janela, navegação, troca de modo
    ├── UiKit.h             # primitivas compartilhadas (equivalente a UiKit.h/Widgets.h)
    ├── ModoAlunoView.h/.cpp
    └── ModoProfessorView.h/.cpp
```

**Recomendações concretas (acionáveis):**

1. **Use `#pragma once` em todos os headers e um único namespace** (`namespace celulacarga`), como
   `gpsviewer` (`AppContext.h:14`), evitando o global — isso previne colisões entre o sensor e o LVGL.

2. **Separe domínio de UI em duas pastas**, `core/` (sem `#include <lvgl.h>`) e `app/` (com LVGL),
   exatamente como `GpsViewer` faz (`core/Format.h` inclui só `<cstddef>`, `app/*` inclui `<lvgl.h>`).
   Coloque `SensorHx711` e a lógica de escala/peso em `core/`.

3. **Uma view por arquivo** (`ModoAlunoView.*`, `ModoProfessorView.*`), seguindo o padrão
   `MidiController` (`buildXxxView(MidiController*, lv_obj_t*)`) ou o de classes `GpsViewer`
   (`class StatusTab { create/update/clear }`). Centralize os widgets reutilizáveis num `UiKit.h`
   com funções `static inline`, como `MidiController/main/Source/UiKit.h`.

4. **Use um `struct` de contexto passado como `userData`** (`AppContext` + `ContextLock` RAII), como em
   `GpsViewer/main/Source/app/AppContext.h:40-73`; guarde o estado exclusivo da UI num segundo struct
   (`UiState`) e recupere com `static_cast` nos callbacks.

5. **Envolva `main` com `extern "C"`** (`extern "C" int main(int argc, char* argv[])`), como
   `GpsViewer/main/Source/app/Main.cpp:145`, e mantenha os helpers internos de cada `.cpp` em
   anonymous namespace (ou `static`), nunca no header.

6. **Implemente a classe `CelulaCargaApp` com callbacks estáticos privados** (`static void cbXxx(...)`)
   e estado por modo em `struct`s aninhados, como `MidiController.h:96-576` faz — isso evita um
   `userData` extra por view e mantém o ciclo de vida centralizado (alocar o contexto com
   `tt::newObject<>` e destruir com `tt::deleteObject`, como `GpsViewer` em `Main.cpp:152/179`).

> Observação: `CelulaCarga` já contém `main/Source/main.cpp` (confirmado por uma busca genérica de
> `extern "C"`), o que sugere que ele já é C++ — a recomendação acima é uma proposta de organização
> final, a ser conciliada com o que já existir no diretório.

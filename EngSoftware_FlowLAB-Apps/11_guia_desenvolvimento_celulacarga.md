# Guia de desenvolvimento do app CelulaCarga

> Síntese do painel de 10 especialistas. Este guia converte a análise do ecossistema
> FlowLAB-OS em um roteiro prático para construir o app **CelulaCarga**.
>
> **Escopo**: este documento foi escrito **sem** analisar o código atual de `Apps/CelulaCarga`
> (apenas os metadados públicos — `manifest.properties` e `README.md` — foram usados para
> entender o objetivo do app). Todas as referências de código abaixo vêm dos outros 31 apps e
> das bibliotecas em `FlowAPP_Hub`, e estão documentadas nos arquivos `01`–`10` desta pasta.

---

## 1. O que o app precisa fazer

Conforme o `manifest.properties` e o `README.md` do próprio alvo:

- **`id`**: `flowlab.celulacarga` · **`app.0.binary`**: `celulacarga` · **plataforma**: `esp32p4`.
- É um app de **célula de carga** (balança / medição de peso) com **dois modos**: **aluno** e **professor**.
- Fluxo de telas esperado: **escolha de modo** → **tela do modo** (cada modo abre sua própria página).
- Deve ser **multilíngue** (textos com `tr()`, msgid em inglês, traduções em `translations/*.po`).

A "célula de carga" mais comum usa o conversor **HX711** (2 fios: `DOUT` para dados e `PD_SCK`
para clock), mas nada impede um ADC I2C (NAU7802 / ADS1232 / ADS1115) ou o ADC interno do ESP32-P4.
O guia cobre todas as opções.

---

## 2. Esqueleto de pastas e build

Copie o esqueleto canônico (detalhado em [01_estrutura_de_pastas_e_build.md](01_estrutura_de_pastas_e_build.md)):

```
Apps/CelulaCarga/
├── CMakeLists.txt            # tactility_project_pre/project/post(celulacarga)
├── manifest.properties       # metadados do pacote
├── icon.svg                  # ícone colorido 96×96
├── icon_mono.svg             # ícone monocromático
├── translations/             # 8 locales (.po)
└── main/
    ├── CMakeLists.txt        # GLOB_RECURSE + AppLocalisation + REQUIRES
    └── Source/               # main.cpp + módulos (ver §8)
```

- **`CMakeLists.txt` raiz** (idêntico ao do `Calculator`, trocando o nome do projeto):

```cmake
# tactility-cmakelists-version: 1
cmake_minimum_required(VERSION 3.20)
if (NOT DEFINED ENV{FLOWLAB_SDK_PATH})
    message(FATAL_ERROR "FLOWLAB_SDK_PATH environment variable is not set")
endif()
get_filename_component(FLOWLAB_SDK_PATH "$ENV{FLOWLAB_SDK_PATH}" ABSOLUTE)
include("${FLOWLAB_SDK_PATH}/FlowLABSDK.cmake")
tactility_project_pre(celulacarga)
project(celulacarga)
tactility_project_post(celulacarga)
```

- **`main/CMakeLists.txt`** — registra as fontes, a localização e os módulos do SDK:

```cmake
include("$ENV{FLOWLAB_SDK_PATH}/FlowLABSDK.cmake")
file(GLOB_RECURSE SOURCE_FILES Source/*.c*)
set(L10N_DIR ../../../Libraries/AppLocalisation)
tactility_component_register(
    SRCS ${SOURCE_FILES} ${L10N_DIR}/Source/AppLocalisation.c
    INCLUDE_DIRS ${L10N_DIR}/Include
    REQUIRES lvgl-module localisation-module
)
```

> Atenção (documentado no CMakeLists atual do alvo): **não** passe `${FLOWLAB_SDK_PATH}` como
> argumento extra de `INCLUDE_DIRS` — em caminhos Windows com espaço, o `cmake_parse_arguments`
> interno de `tactility_component_register` quebra. O `REQUIRES localisation-module` já exporta o
> include público.

- **`manifest.properties`** (formato v0.3):

```properties
manifest.version=0.3
target.sdk=0.8.0-dev
target.platforms=esp32p4
id=flowlab.celulacarga
version.name=0.04
version.code=4
name=CelulaCarga
description.short=...
description=...
app.0.id=flowlab.celulacarga
app.0.name=CelulaCarga
app.0.binary=celulacarga
```

Lembre-se da regra de versionamento do `README.md`: **cada build bem-sucedido sobe `version.name`
e `version.code`** antes de compilar a próxima.

---

## 3. Estruturas de dados recomendadas

Base: [02_estruturas_de_dados.md](02_estruturas_de_dados.md). O padrão vencedor do ecossistema é
separar **domínio puro** de **UI**, com um *snapshot* copiado de uma vez (padrão `GnssModel` /
`GnssSnapshot` do GpsViewer).

```cpp
// core/Escala.h  — SEM incluir <lvgl.h>
enum class AccessMode : uint8_t { Student, Teacher };

struct LoadCellSnapshot {
    bool stable = false;       // leitura estabilizada?
    bool hasReading = false;   // já há leitura?
    float weightG = 0.0f;      // peso em gramas (para exibição)
    int32_t raw = 0;           // valor ADC bruto
    bool overLimit = false;    // acima do limite configurado
};
```

Pontos-chave (extraídos dos apps reais):

1. **Média móvel com buffer circular fixo**, não `std::deque`/`std::vector`. Use
   `std::array<float, 16>` + índice + **soma incremental** para média O(1) por amostra
   (padrão `GnssModel::speedSum`). O HX711 pode gerar dezenas de amostras/s; alocar por amostra é erro.
2. **Persistir calibração/tara/limite como inteiros escalados** via API `Preferences`
   (que só expõe `int32_t`/`int64_t`/`bool`/`string`): guarde `tare_g`, `calibFactor_micro`,
   `limit_g`. Separe as chaves por modo (`student.limit_g`, `teacher.calib_micro`, …). Clampe os
   valores no load (padrão `TamaTac`/`SatelliteTracker/Storage.cpp`).
3. **Modo como `enum class` + bitmask de permissões** (aluno não calibra, professor pode):

```cpp
enum Permission : uint32_t {
    PERM_TARE      = 1u << 0,
    PERM_CALIBRATE = 1u << 1,
    PERM_SET_LIMIT = 1u << 2,
};
```

4. **Contexto de app com mutex + atomics** (padrão `AppContext`/`ContextLock` do GpsViewer):

```cpp
struct Context {
    AppInstanceId appInstanceId;
    SemaphoreHandle_t mutex;
    AccessMode mode = AccessMode::Student;
    LoadCellModel model;                 // estado bruto/derivado
    LoadCellSnapshot snapshot;           // copiado p/ UI sob lock
    std::atomic<uint32_t> requests{0};   // comandos da UI (tara/zerar/calibrar/...)
};
```

---

## 4. Driver do sensor (HX711)

Base: [09_hardware_entrada_e_drivers.md](09_hardware_entrada_e_drivers.md).

**Caminho recomendado — HX711 por bit-bang em GPIO** (o projeto já demonstra o estilo em
`Ili9341Spi.cpp` e `UnitDualButton.cpp`):

1. Obtenha o controlador GPIO e adquira os descritores de pino no `begin()`:

```cpp
Device* dev;
if (device_get_by_name("gpio0", &dev) != ERROR_NONE) return false;
gpio_descriptor_acquire(dev, PIN_DOUT, GPIO_FLAG_DIRECTION_INPUT | GPIO_FLAG_PULL_UP, GPIO_OWNER_GPIO, &dout);
gpio_descriptor_acquire(dev, PIN_SCK,  GPIO_FLAG_DIRECTION_OUTPUT, GPIO_OWNER_GPIO, &sck);
```

2. Leia 24 bits alternando o clock com `gpio_descriptor_set_level()` e lendo com
   `gpio_descriptor_get_level()` (o HX711 exige ~24 pulsos + 1 para o próximo ganho). Aplique
   timeout em toda operação (`pdMS_TO_TICKS(...)`).
3. Libere tudo no teardown com `gpio_descriptor_release()` e `device_put()`.

**Alternativas** (se precisar de mais precisão/ruído menor):
- **ADC I2C** (NAU7802/ADS1232/ADS1115): crie um driver no molde dos `Unit*` de
  `Libraries/M5UnitModules` — `begin(Device* i2c, uint8_t addr)`, *probe* de identidade,
  `i2c_controller_read_register()`/`i2c_controller_read()` com timeout. Descubra o barramento por
  tipo (`device_for_each_of_type(&GROVE_TYPE, ...)`), não por nome `i2c1` fixo.
- **ADC interno do ESP32-P4**: a API existe (`adc_controller_read_raw()`), mas **nenhum app a
  exercita hoje** — trate como caminho novo e valide calibração/atenuação antes.

Isole o hardware numa classe `begin()/isPresent()/end()` que devolve `bool`/`error_t`, com `LOG_W`
em falha e valor de fallback seguro (peso zero). A UI nunca toca o hardware diretamente.

---

## 5. Ciclo de vida e amostragem contínua

Base: [08_ciclo_de_vida_e_eventos.md](08_ciclo_de_vida_e_eventos.md).

Siga o esqueleto canônico de `main()` (copie de `HelloWorld`/`Clock`):

```cpp
extern "C" int main(int argc, char* argv[]) {
    AppInstanceId app_instance_id = app_scheduler_current_app_id();
    app_l10n_open("flowlab.celulacarga");           // ou AppL10nScope

    Context ctx{};
    ctx.appInstanceId = app_instance_id;
    sensorBegin(&ctx);                               // inicia HX711 ANTES da janela

    struct TaskEventGroup event_group{};
    task_event_group_construct(&event_group);
    struct AppEventSubscription sub{};
    check(app_event_subscribe(&sub, &event_group) == ERROR_NONE);

    WindowId window = window_manager_create_ext(app_instance_id, createWidgets, destroyWidgets, &ctx);

    bool should_close = false;
    while (!should_close) {
        task_event_group_wait_any(&event_group, nullptr, portMAX_DELAY);
        struct AppEvent event;
        while (app_event_poll(&sub, &event) == ERROR_NONE) {
            if (event.type == APP_EVENT_CLOSE) should_close = true;
            if (should_close) break;
        }
    }

    sensorStop(&ctx);                                // sinaliza task de leitura p/ parar
    window_manager_remove(window);
    check(app_event_unsubscribe(&sub) == ERROR_NONE);
    task_event_group_destruct(&event_group);
    app_l10n_close();
    return 0;
}
```

**Amostragem sem travar a UI** (regra de ouro do painel): **nunca** leia o sensor na thread LVGL
nem no laço de espera. Replique o padrão do GpsViewer:

- Uma **task FreeRTOS** (`xTaskCreate`) faz a leitura em intervalos fixos, aplica a média móvel e
  publica cada leitura numa **fila** (`xQueueCreate`) ou atualiza o `snapshot` sob mutex.
- Um **`lv_timer_create`** na UI (ex.: 100 ms ou 1 s, como o `onRefresh` do Clock) lê o último
  snapshot e atualiza o rótulo de peso.
- Comandos da UI (tara/zerar/calibrar) são sinalizados via `std::atomic` (`fetch_or` +
  `task_event_group_signal`) e aplicados pela task amostradora (`exchange(0)`).
- Proteja callbacks de timer com `window_manager_get_state(...) == WINDOW_STATE_GRANTED`.

**Teardown ordenado** (evita *use-after-free*): `stopRequested = true` → aguarda a task confirmar
(semáforo/`readerDone`) → apaga fila/mutex → `window_manager_remove` → `app_event_unsubscribe` →
`task_event_group_destruct` → `app_l10n_close`.

---

## 6. Interface do usuário (duas telas em LVGL)

Base: [03_lvgl_e_gerenciador_de_janelas.md](03_lvgl_e_gerenciador_de_janelas.md) e
[05_interface_do_usuario.md](05_interface_do_usuario.md).

O padrão "**escolha de modo → tela do modo**" já é resolvido no ecossistema pelo **AirMouse**
(duas telas com `buildView()`/`showView()`) e pelo **SatelliteTracker**. Recomendação:

1. **Uma janela, duas views internas** (não duas janelas). Defina
   `enum class CelulaCargaView { ModeSelection, Mode }` no `Context`.
2. **`window_manager_create_ext`** com callback `destroy` que **anula os ponteiros** de widgets
   (`ctx->weightLabel = nullptr; ...`), pois o `create` roda de novo quando a janela "ressurge".
   Nunca chame `window_manager_*` de dentro de `create`/`destroy`.
3. **Estrutura de layout**:

```
root (LV_FLEX_FLOW_COLUMN)
├── toolbar (lvgl_toolbar_create)         ← título + nav_action (Voltar) na tela do modo
└── content (lv_obj_create, flex_grow: 1) ← reconstruído a cada troca de view (lv_obj_clean)
```

4. **Tela de escolha de modo**: grade de botões (padrão `MidiController::buildHomeView`) com um
   botão por modo, `lvgl_grid_navigation_add(row)` em cada linha, `LV_SYMBOL_CLOSE` no toolbar
   (sem `nav_action` de voltar).
5. **Tela do modo**: leitura do peso em destaque (`lvgl_get_text_font(FONT_SIZE_LARGE)`,
   `LV_TEXT_ALIGN_CENTER`), unidades em `FONT_SIZE_SMALL`, e controles em linhas inferiores
   (tara/zerar/calibrar) com `lvgl_grid_navigation_add` + `lv_group_focus_obj` para teclado físico.
6. **Navegação com teclado/encoder desde o início**: `device_has_active_by_type(&KEYBOARD_TYPE)`
   antes de `lv_group_focus_obj`/`lv_group_set_editing`; trate `LV_EVENT_KEY`, `LV_KEY_ESC`,
   `LV_KEY_BACKSPACE`/`LV_KEY_DEL` (padrão `Calculator.cpp`).
7. **Confirmações** ("zerar tara?", "salvar calibração?") com `window_manager_alert_dialog` /
   `window_manager_selection_dialog`, enfileirando o resultado para a task do app.

---

## 7. Localização (i18n)

Base: [07_localizacao_i18n.md](07_localizacao_i18n.md).

- Use `app_l10n_open("flowlab.celulacarga")` (o ID **deve casar** com `id`/`app.0.id` do manifest,
  senão `assets/lang` não é encontrado e o app fica em inglês) ou o RAII `AppL10nScope`.
- Marque **todos** os rótulos com `tr("...")` (msgid em inglês). Para listas de opções use
  `tr_noop()` na tabela + `tr()` na exibição.
- Crie/atualize `translations/pt-BR.po` primeiro e replique os `msgid` nos outros 7 locales
  (de-DE, es-ES, fr-FR, ja-JP, ko-KR, zh-CN, zh-TW), mesmo que inicialmente com `msgstr ""`.
- Preserve placeholders: `lv_label_set_text_fmt(tr("Weight: %.1f g"), value)` exige o mesmo
  `%.1f` no `msgstr`.

---

## 8. Separação de código final (pastas + .cpp/.h)

Base: [06_separacao_de_codigo.md](06_separacao_de_codigo.md). Proposta consolidada
(colocando `.h`/`.cpp` em `main/Source/`, padrão GpsViewer):

```
CelulaCarga/main/Source/
├── main.cpp                 # extern "C" main + loop de eventos + window_manager_create_ext
├── CelulaCargaApp.h/.cpp    # controlador central (estado, modos, callbacks estáticos)
├── AppContext.h             # struct Context + ContextLock (RAII de mutex)
├── core/                    # domínio, SEM <lvgl.h>
│   ├── SensorHx711.h/.cpp   # driver HX711 (ou adc i2c) — begin/read/tare/calibrate/end
│   └── Escala.h/.cpp        # ADC→peso, média móvel, unidades, limite, snapshot
└── app/                     # UI, COM <lvgl.h>
    ├── Ui.h/.cpp            # janela, buildView/showView, troca de modo
    ├── UiKit.h              # helpers container/row/button/label (static inline)
    ├── ModoAlunoView.h/.cpp
    └── ModoProfessorView.h/.cpp
```

Regras práticas extraídas dos apps:
- `#pragma once` em todos os headers; um único `namespace celulacarga` (como `gpsviewer`).
- Helpers internos em **anonymous namespace** ou `static` — nunca no header.
- Uma view por arquivo; contexto passado como `userData` + `static_cast` nos callbacks.
- `extern "C"` apenas em `main`.

---

## 9. Build, validação de ISA e publicação

Base: [01_estrutura_de_pastas_e_build.md](01_estrutura_de_pastas_e_build.md) e
`Documentation/publish-app.md`.

```powershell
cd "C:\Users\Eduardo\FlowLAB-OS\FlowAPP_Hub"
build.cmd CelulaCarga esp32p4
```

Pacote gerado em `Apps/CelulaCarga/build/flowlab.celulacarga.app`.

**Antes de publicar** (placa P4 eco2, rev < 3), valide a ISA — evita *Guru Meditation /
Illegal instruction*:

```powershell
Get-Content Apps\CelulaCarga\build\cmake-build-esp32p4\toolchain\cflags   # sem o "b" em rv32imafc
powershell -File Scripts\check-elf-isa.ps1 -Elf Apps\CelulaCarga\build\cmake-build-esp32p4\celulacarga.app.elf
```

Publicação no FlowApp Hub: copiar o `.app` como `hub/apps/0.8.0/flowlab.celulacarga-<code>.app`,
os dois ícones renomeados com a versão, criar/atualizar `flowlab.celulacarga.json` e acrescentar a
entrada em `list-esp32p4-1.json` (detalhes em `Documentation/publish-app.md`).

---

## 10. Roteiro incremental (ordem sugerida)

1. **Criar o esqueleto** copiando `Apps/Calculator` (CMakeLists + manifest + ícones + translations).
2. **`HelloWorld`-like**: `main.cpp` com uma janela + toolbar e um rótulo, compilando e rodando.
3. **Duas telas**: implementar `ModeSelection` → `Modo` com `buildView`/`showView` (padrão AirMouse),
   ainda com valor fixo de teste.
4. **Driver HX711** em `core/SensorHx711` + `Escala` (média móvel + snapshot), sem LVGL.
5. **Amostragem contínua**: task FreeRTOS + fila + `lv_timer` atualizando o peso real na tela.
6. **Modos e permissões**: tara/calibrar/limite no modo professor; leitura somente no aluno.
7. **Persistência** (Preferences) de tara/calibração/limite por modo.
8. **i18n completa** (`tr()` + `pt-BR.po` + demais locales).
9. **Validação ISA + build final + publicação** no hub.

---

## 11. Referências cruzadas do painel

| # | Documento | Conteúdo |
|---|---|---|
| 01 | [estrutura_de_pastas_e_build](01_estrutura_de_pastas_e_build.md) | layout, CMake, manifest, scripts de build |
| 02 | [estruturas_de_dados](02_estruturas_de_dados.md) | structs, modelos, STL, persistência |
| 03 | [lvgl_e_gerenciador_de_janelas](03_lvgl_e_gerenciador_de_janelas.md) | LVGL 9.6, window_manager, widgets, eventos |
| 04 | [protocolos_de_comunicacao](04_protocolos_de_comunicacao.md) | HTTP/UART/I2C/NMEA/ESP-NOW, parsing |
| 05 | [interface_do_usuario](05_interface_do_usuario.md) | toolbar, grades, abas, navegação, foco |
| 06 | [separacao_de_codigo](06_separacao_de_codigo.md) | .h/.cpp, namespaces, view por arquivo |
| 07 | [localizacao_i18n](07_localizacao_i18n.md) | AppLocalisation, tr(), .po |
| 08 | [ciclo_de_vida_e_eventos](08_ciclo_de_vida_e_eventos.md) | main(), eventos, tasks, concorrência |
| 09 | [hardware_entrada_e_drivers](09_hardware_entrada_e_drivers.md) | GPIO, I2C, SPI, teclado, M5 units |
| 10 | [catalogo_de_aplicativos](10_catalogo_de_aplicativos.md) | inventário dos 31 apps + bibliotecas |

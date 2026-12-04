# Hardware, entrada e drivers no FlowLAB-OS

> Especialidade: **Hardware, entrada e drivers**.
> Análise baseada no código real de `FlowAPP_Hub/Apps`, `FlowAPP_Hub/Libraries` e dos headers do kernel Tactility (rebrand "FlowLABKernel") empacotados no SDK.
> **Nota de método:** os headers do kernel (`tactility/*.h`) não estão extraídos no repositório; eles são distribuídos dentro do SDK em
> `C:/Users/Eduardo/FlowLAB-OS/hub/sdk/0.8.0-dev/FlowLABSDK-esp32p4.zip` (prefixo `FlowLABSDK/Libraries/FlowLABKernel/include/` e `FlowLABSDK/Modules/...`).
> Nos apps, eles são incluídos como `<tactility/...>` / `<lvgl/...>`. Neste documento, quando eu citar um header do kernel, indico o caminho dentro do zip.
>
> O app-alvo `CelulaCarga` **não** foi lido nem analisado (regra do painel); ele é citado apenas como alvo na seção final de recomendações.

---

## Visão geral

O FlowLAB-OS é um fork/rebrand do framework **Tactility** rodando em ESP32-P4 (placa Guition JC8012P4A1C). O acesso a hardware segue o modelo de **dispositivos + drivers** do kernel:

- Um **`struct Device`** representa um periférico (controlador GPIO, I2C, SPI, UART, display, touch, teclado, etc.).
- Um **`struct DeviceType`** (ex.: `GPIO_CONTROLLER_TYPE`, `I2C_CONTROLLER_TYPE`, `SPI_CONTROLLER_TYPE`, `KEYBOARD_TYPE`, `TOUCH_TYPE`, `DISPLAY_TYPE`, `ADC_CONTROLLER_TYPE`) identifica a "classe" do dispositivo.
- Um **`struct Driver`** liga o device a um `compatible` e a uma API de funções (ex.: `GpioControllerApi`, `I2cControllerApi`, `SpiControllerApi`, `DisplayApi`, `KeyboardApi`, `TouchApi`).
- Os apps **descobrem** dispositivos pelo tipo ou nome (`device_get_by_name`, `device_get_first_active_by_type`, `device_for_each_of_type`, etc.) e **obtêm referência** (`device_get` / `device_put`).

Padrão de arquitetura encontrado nos apps reais:

```cpp
// GPIO/main/Source/Gpio.cpp (gpioInit)
if (device_get_first_active_by_type(&GPIO_CONTROLLER_TYPE, &ctx->gpioController) == ERROR_NONE) {
    gpio_controller_get_pin_count(ctx->gpioController, &ctx->pinCount);
} else {
    LOG_E(TAG, "No active GPIO controller found");
}
```

e na liberação:

```cpp
// GPIO/main/Source/Gpio.cpp (gpioTeardown)
if (ctx->gpioController != nullptr) {
    device_put(ctx->gpioController);
    ctx->gpioController = nullptr;
}
```

Erros são tratados com `error_t` (enum `ERROR_NONE`, `ERROR_NOT_FOUND`, `ERROR_RESOURCE`, `ERROR_TIMEOUT`, …), nunca com exceções; log via `LOG_E`/`LOG_W`/`LOG_I` (`tactility/log.h`) ou `ESP_LOGx` (`esp_log.h`).

---

## 1. Modelo de dispositivos do kernel (base de tudo)

Header real: `FlowLABSDK/Libraries/FlowLABKernel/include/tactility/device.h` (dentro do zip do SDK). Funções confirmadas no código dos apps:

| API | Uso real no repositório |
|---|---|
| `device_get_by_name("gpio0", &dev)` | `TestUnitDualButton.cpp:230`, `Ili9341Spi.cpp:346`, `Panel.cpp:59` |
| `device_get_first_active_by_type(&GPIO_CONTROLLER_TYPE, &dev)` | `Gpio.cpp:721` |
| `device_get_first_active_by_type(&TOUCH_TYPE/&TRACKBALL_TYPE/&MOUSE_TYPE, &dev)` | `AnyInput.cpp:42-49` |
| `device_has_active_by_type(&KEYBOARD_TYPE)` | `Calculator.cpp:356`, `SnakeUi.c:45`, `MediaKeys.cpp:201`, `Maps/Input.cpp:97` |
| `device_exists_of_type(&KEYBOARD_TYPE)` | `Doom/main.cpp:108`, `Voidskim/main.cpp:202` |
| `device_for_each_of_type(&KEYBOARD_TYPE, …)` | `AnyInput.cpp:36`, `Doom/DoomMain.cpp:718`, `Maps/Input.cpp:91` |
| `device_for_each_of_type(&GROVE_TYPE, …)` + `device_for_each_child` | `M5UnitTest/GroveLookup.cpp:33/19` |
| `device_get_type(child) == &I2C_CONTROLLER_TYPE` | `GroveLookup.cpp:21` |
| `device_is_ready(dev)` | `Unit8Encoder.cpp:15`, `UnitPaHub.cpp:10`, `GroveLookup.cpp:21` |
| `device_get` / `device_put` (contagem de referência) | `AnyInput.cpp:26/55`, `Gpio.cpp:735`, `Panel.cpp:175` |
| `device_construct_add_start(&device, "compatible")` | `Panel.cpp:85/116` (cria device SPI e display) |

**Observação de precisão (não inventar API):** o `README.md` da biblioteca `M5UnitModules` menciona `device_find_by_name("i2c1")`, mas essa função **não existe** em `device.h`; o nome correto usado no código é **`device_get_by_name`**. O `UnitDualButton.h` e `UnitMidi.h` repetem o nome antigo `device_find_by_name` nos comentários, mas o código executado usa `device_get_by_name` (ver `TestUnitDualButton.cpp:230`).

---

## 2. GPIO — app `GPIO` e APIs

### 2.1 O app `GPIO` (leitura/monitoração de pinos)

Arquivos: `FlowAPP_Hub/Apps/GPIO/main/Source/{main.cpp, Gpio.h, Gpio.cpp}` e `FlowAPP_Hub/Apps/GPIO/README.md`.

É um app **somente leitura** que mostra o estado lógico de todos os pinos do controlador GPIO ativo. Não escreve em nenhum pino (o README é explícito: *"Pins are only read, never changed."*).

Fluxo de vida (padrão de app Tactility):

```cpp
// GPIO/main/Source/main.cpp
Context ctx;
ctx.appInstanceId = app_scheduler_current_app_id();
struct TaskEventGroup event_group {};
task_event_group_construct(&event_group);
ctx.eventGroup = &event_group;
check(task_event_group_claim_bit(&event_group, &ctx.actionBit) == ERROR_NONE);
gpioInit(&ctx);
struct AppEventSubscription sub {};
check(app_event_subscribe(&sub, &event_group) == ERROR_NONE);
WindowId window = window_manager_create_ext(app_instance_id, gpioCreateWidgets, gpioDestroyWidgets, &ctx);
// loop: task_event_group_wait_any(...) + app_event_poll(...) até APP_EVENT_CLOSE
window_manager_remove(window);
gpioTeardown(&ctx);
```

Leitura periódica via timer LVGL (não via interrupção):

```cpp
// GPIO/main/Source/Gpio.cpp
static void samplePins(Context* ctx) {
    for (uint32_t i = 0; i < ctx->pinCount; ++i) {
        Pin& pin = ctx->pins[i];
        bool high = false;
        if (gpio_controller_get_level(ctx->gpioController, static_cast<gpio_pin_t>(i), &high) != ERROR_NONE) {
            high = false;   // fallback: falha de leitura => nível baixo
        }
        // ... atualiza tile/timeline quando high != pin.high
    }
}
// ...
ctx->timer = lv_timer_create(onTimer, ctx->intervalMs, ctx);   // 20ms..1s configurável
```

O app usa **`gpio_controller_get_level(controller, pin, &high)`** — leitura direta por número de pino, **sem** adquirir `GpioDescriptor`.

### 2.2 APIs de GPIO do kernel

Header: `FlowLABSDK/Libraries/FlowLABKernel/include/tactility/drivers/gpio.h` e `.../gpio_controller.h`.

Flags (em `gpio.h`):

```c
#define GPIO_FLAG_ACTIVE_LOW      (1 << 0)
#define GPIO_FLAG_DIRECTION_INPUT  (1 << 1)
#define GPIO_FLAG_DIRECTION_OUTPUT (1 << 2)
#define GPIO_FLAG_PULL_UP          (1 << 3)
#define GPIO_FLAG_PULL_DOWN        (1 << 4)
#define GPIO_FLAG_INTERRUPT_*       // 3 bits p/ tipo de interrupção
#define GPIO_FLAG_HIGH_IMPEDANCE   (1 << 8)
```

`struct GpioPinSpec { struct Device* gpio_controller; gpio_pin_t pin; gpio_flags_t flags; }`.

Funções de controlador (em `gpio_controller.h`), usadas pelos apps:

```c
error_t gpio_controller_get_level(struct Device* device, gpio_pin_t pin, bool* high);
error_t gpio_controller_get_pin_count(struct Device* device, uint32_t* count);
extern const struct DeviceType GPIO_CONTROLLER_TYPE;
```

Funções de descritor (uso "adquirir → configurar → usar → liberar"):

```c
struct GpioDescriptor* gpio_descriptor_acquire(struct Device* controller, gpio_pin_t pin, gpio_flags_t flags, enum GpioOwnerType owner);
struct GpioDescriptor* gpio_descriptor_acquire_pin_spec(const struct GpioPinSpec* pin_spec, enum GpioOwnerType owner);
error_t gpio_descriptor_release(struct GpioDescriptor* descriptor);
error_t gpio_descriptor_set_level(struct GpioDescriptor* descriptor, bool high);
error_t gpio_descriptor_get_level(struct GpioDescriptor* descriptor, bool* high);
error_t gpio_descriptor_set_flags(struct GpioDescriptor* descriptor, gpio_flags_t flags);
error_t gpio_descriptor_add_callback(...);   // + enable/disable_interrupt (se suportado)
```

`GpioOwnerType` distingue dono: `GPIO_OWNER_NONE / HOG / GPIO / SPI / PERIPHERAL`.

### 2.3 Entrada GPIO por descritor (botões): `UnitDualButton`

`FlowAPP_Hub/Libraries/M5UnitModules/Source/UnitDualButton.cpp` mostra o padrão de **entrada** (o app `GPIO` só lê por número de pino, mas o DualButton adquire descritores):

```cpp
// UnitDualButton.cpp
gpio_flags_t flags = GPIO_FLAG_DIRECTION_INPUT | GPIO_FLAG_PULL_UP;
descA_ = gpio_descriptor_acquire(controller, pinA, flags, GPIO_OWNER_GPIO);
if (!descA_) { ESP_LOGW(TAG, "Failed to acquire pin %d", (int)pinA); return false; }
descB_ = gpio_descriptor_acquire(controller, pinB, flags, GPIO_OWNER_GPIO);
// ...
static bool readPin(GpioDescriptor* desc) {
    bool high = true;
    if (gpio_descriptor_get_level(desc, &high) != ERROR_NONE) return false;
    return !high;   // active-low: low = pressionado
}
```

E a saída GPIO é exemplificada pelo driver SPI (DC/CS/RESET) — ver seção 5.

---

## 3. Teclado e dispositivos de entrada

### 3.1 `tactility/drivers/keyboard.h` (o que existe de fato)

Header real: `FlowLABSDK/Libraries/FlowLABKernel/include/tactility/drivers/keyboard.h`.

Não existe um "teclado físico" no sentido de um array de scan codes; o contrato é por **codepoint Unicode**:

```c
typedef enum {
    CODEPOINT_ENTER       = 10,
    CODEPOINT_ESCAPE      = '\x1B',
    CODEPOINT_BACKSPACE   = '\b',
    CODEPOINT_DELETE      = '\x7F',
    CODEPOINT_TAB         = '\t',
    CODEPOINT_ARROW_LEFT  = 0x2190, CODEPOINT_ARROW_UP = 0x2191,
    CODEPOINT_ARROW_RIGHT = 0x2192, CODEPOINT_ARROW_DOWN = 0x2193,
    CODEPOINT_HOME = 0x21F1, CODEPOINT_END = 0x21F2,
    CODEPOINT_FOCUS_NEXT     = 0x21E5,   // mover foco p/ próximo widget (ex.: roda de encoder)
    CODEPOINT_FOCUS_PREVIOUS = 0x21E4,
} CodePoint;

struct KeyboardKeyData {
    uint32_t key;            // sempre um codepoint Unicode
    bool pressed;
    bool continue_reading;
    bool ctrl, alt;          // deprecated
    uint8_t modifiers;       // KEYBOARD_MODIFIER_CTRL/ALT/SHIFT
    uint8_t hid_keycode;     // USB HID usage code (ou 0)
    uint8_t hid_modifier;
};
```

API (funções e `DeviceType`):

```c
error_t keyboard_read_key(struct Device* device, struct KeyboardKeyData* data);
void    keyboard_emit_key(struct Device* device, struct KeyboardKeyData data);   // não-ISR-safe
error_t keyboard_subscribe(struct Device*, struct KeyboardEventSubscription*);
error_t keyboard_unsubscribe(struct Device*, struct KeyboardEventSubscription*);
error_t keyboard_poll(struct Device*, struct KeyboardEventSubscription*, struct KeyboardKeyData*);
bool    keyboard_has_capability(struct Device*, uint32_t capability);
extern const struct DeviceType KEYBOARD_TYPE;
```

Capacidade especial importante:

```c
enum KeyboardCapability { KEYBOARD_CAPABILITY_RESTRICTED = 1 << 0 };
// "não digita texto arbitrário (botões/encoder/trackball) => teclado virtual continua disponível"
```

### 3.2 `device_has_active_by_type`, `KEYBOARD_TYPE` e afins

`KEYBOARD_TYPE` vem de `keyboard.h`; `device_has_active_by_type`/`device_get_first_active_by_type`/`device_exists_of_type` vêm de `device.h`. Padrão real para "só ativar navegação por teclado se houver teclado físico":

```cpp
// Calculator/main/Source/Calculator.cpp:356
if (group != nullptr && device_has_active_by_type(&KEYBOARD_TYPE)) { ... }

// Snake/main/Source/SnakeUi.c:45
if (device_has_active_by_type(&KEYBOARD_TYPE)) { ... }

// Doom/main/Source/main.cpp:108
if (!device_exists_of_type(&KEYBOARD_TYPE) && !device_exists_of_type(&TOUCH_TYPE)) { ... }

// Maps/main/Source/app/Input.cpp:97
typingKeyboard = device_has_active_by_type(&KEYBOARD_TYPE) && lvgl_hardware_keyboard_is_available();
trackball = device_has_active_by_type(&TRACKBALL_TYPE);
```

Leitura de teclas por polling (padrão da biblioteca `Input`):

```cpp
// Libraries/Input/Source/AnyInput.cpp:88-98
for (int i = 0; i < keyboard_count_; i++) {
    struct KeyboardKeyData data {};
    while (keyboard_read_key(keyboards_[i], &data) == ERROR_NONE && data.key != 0) {
        if (data.pressed) active = true;
        if (!data.continue_reading) break;
    }
}
```

### 3.3 Binding para LVGL

Header: `FlowLABSDK/Modules/lvgl-module/include/lvgl/devices/keyboard.h`. Funções confirmadas: `lvgl_keyboard_add`, `lvgl_keyboard_enable/disable`, `lvgl_keyboard_set_active_group`, `lvgl_keyboard_add_textarea`, `lvgl_hardware_keyboard_is_available`, `lvgl_software_keyboard_is_enabled`. O teclado virtual (on-screen) só é exibido quando **não** há teclado físico (`lvgl_software_keyboard_is_enabled()`).

A biblioteca `Input` (`FlowAPP_Hub/Libraries/Input`) encapsula a detecção de "qualquer entrada" (touch + teclado + mouse + trackball) em uma classe `AnyInput`, usada para a tela de boot/idiomas.

---

## 4. Touch e display (via LVGL/drivers)

### 4.1 Touch

Header: `FlowLABSDK/Libraries/FlowLABKernel/include/tactility/drivers/touch.h`.

```c
error_t touch_read_data(struct Device* device, TickType_t timeout);          // leitura bloqueante p/ estado interno
bool    touch_get_touched_points(struct Device*, uint16_t* x, uint16_t* y, uint16_t* strength, uint8_t* count, uint8_t max);
error_t touch_set_swap_xy / touch_get_swap_xy / touch_set_mirror_x / ...      // calibração de eixos
extern const struct DeviceType TOUCH_TYPE;
```

Uso real (na biblioteca `Input`):

```cpp
// Libraries/Input/Source/AnyInput.cpp:75-86
const bool touched = touch_read_data(touch_, 0) == ERROR_NONE
    && [this]() {
        uint16_t x, y, strength; uint8_t count = 0;
        return touch_get_touched_points(touch_, &x, &y, &strength, &count, 1) && count > 0;
    }();
```

Para o toque virar input do LVGL, o módulo LVGL expõe `lvgl_pointer_add()` (header `FlowLABSDK/Modules/lvgl-module/include/lvgl/devices/pointer.h`), que cria até `LVGL_POINTER_MAX_SLOTS` (5) `lv_indev_t` para um device `POINTER_TYPE` ou `TOUCH_TYPE`, com calibração via `LvglPointerCalibration` + `lvgl_pointer_set_calibration`.

### 4.2 Display

Header: `FlowLABSDK/Libraries/FlowLABKernel/include/tactility/drivers/display.h` (contém `DISPLAY_TYPE` e o `struct DisplayApi`). A API consumida pelos apps inclui `display_get_resolution_x/y`, `display_get_color_format`, `display_clear`, `display_has_capability`, entre outras. Exemplo real (painel SPI):

```cpp
// Apps/MystifySpiDemo/common/panel_display.h
const uint16_t vertical_resolution = display_get_resolution_y(device);
const enum DisplayColorFormat format = display_get_color_format(device);
const bool can_hw_rotate =
    display_has_capability(device, DISPLAY_CAPABILITY_CAP_SWAP_XY) &&
    display_has_capability(device, DISPLAY_CAPABILITY_CAP_MIRROR);
// ...
const error_t result = lvgl_display_add(device, &config, &display);
```

O binding display→LVGL usa `LvglDisplayConfig` (buffer_height, double_buffer, sw_rotate, swap_bytes, force_full_frame, prefer_external_ram) e `lvgl_display_add()` (header `FlowLABSDK/Modules/lvgl-module/include/lvgl/devices/display.h`).

---

## 5. SPI — `MystifySpiDemo`, `UnitLcdGfx` e `UnitLcdGfxDemo`

### 5.1 API SPI do kernel

Header: `FlowLABSDK/Libraries/FlowLABKernel/include/tactility/drivers/spi_controller.h`.

```c
struct SpiDeviceConfig {
    uint32_t clock_speed_hz;
    uint8_t  mode;             // 0..3
    int32_t  cs_index;         // índice no CS do controlador, ou SPI_CS_NONE (-1)
    bool     half_duplex;      // p/ periféricos write-heavy (displays)
};
// funções:
error_t spi_controller_add_device(struct Device*, const struct SpiDeviceConfig*, struct SpiDevice**);
error_t spi_controller_remove_device(struct Device*, struct SpiDevice*);
error_t spi_controller_transmit(struct Device*, struct SpiDevice*, const void* tx, void* rx, size_t len);
error_t spi_controller_acquire_bus(struct Device*, struct SpiDevice*);
error_t spi_controller_release_bus(struct Device*, struct SpiDevice*);
error_t spi_controller_lock/try_lock/unlock(struct Device*);
extern const struct DeviceType SPI_CONTROLLER_TYPE;
```

### 5.2 `MystifySpiDemo` — driver de display ILI9341 por SPI

Arquivos: `FlowAPP_Hub/Apps/MystifySpiDemo/`. É o exemplo mais completo de **driver de hardware** no repositório.

Estrutura do pacote:

- `ili9341-panel-module/` — um **módulo do kernel** que registra o driver `ili9341-spi` e cria o painel no boot.
- `ili9341-panel-settings/`, `ili9341panel/`, `paneldashboard/`, `mystifyspidemo/` — apps que usam o painel.
- `common/` — helpers compartilhados (`panel_display.h`, `ili9341panel.h`).

Criação do controlador SPI **em runtime** (sem devicetree), em `Panel.cpp`:

```cpp
// Panel.cpp (startPanel)
runtime.controller_config = Esp32SpiConfig {
    .host = static_cast<spi_host_device_t>(config.spi_host),
    .pin_sclk = makePin(gpio0, config.pin_sck),
    .pin_mosi = makePin(gpio0, config.pin_mosi),
    .pin_miso = makePin(gpio0, config.pin_miso),
    .cs_gpios = nullptr,          // CS é dirigido pelo próprio driver, não pelo controlador
    .cs_gpios_count = 0,
};
// ...
if (device_construct_add_start(&runtime.controller, "espressif,esp32-spi") != ERROR_NONE) { ... }
// ... depois cria o painel como filho do controlador:
runtime.device.parent = &runtime.controller;
device_construct_add_start(&runtime.device, "tactilityapps,ili9341-spi");
```

O config `Esp32SpiConfig` (`ili9341-panel-module/main/Source/Esp32SpiConfig.h`) é um espelho do header de plataforma `tactility/drivers/esp32_spi.h` (que não vem no SDK de apps): `host`, `pin_sclk/mosi/miso/wp/hd` (`GpioPinSpec`), `max_transfer_size`, `cs_gpios`, `cs_gpios_count`, `miso_pull_up`.

Transferências síncronas com CS/DC dirigidos por GPIO, em `Ili9341Spi.cpp`:

```cpp
// Ili9341Spi.cpp
error_t transmit(State* state, const void* data, size_t size, bool keep_cs, bool dc_high) {
    gpio_descriptor_set_level(state->dc, dc_high);
    if (state->cs != nullptr) gpio_descriptor_set_level(state->cs, false);
    const error_t result = spi_controller_transmit(state->controller, state->device, data, nullptr, size);
    if (state->cs != nullptr && !keep_cs) gpio_descriptor_set_level(state->cs, true);
    return result;
}
```

Pinos DC/CS/RESET adquiridos como saída no `start()`:

```cpp
// Ili9341Spi.cpp (start)
state->dc = gpio_descriptor_acquire(gpio0, config->pin_dc, GPIO_FLAG_DIRECTION_OUTPUT, GPIO_OWNER_GPIO);
state->cs = gpio_descriptor_acquire(gpio0, config->pin_cs, GPIO_FLAG_DIRECTION_OUTPUT, GPIO_OWNER_GPIO);
if (config->pin_reset >= 0)
    state->reset = gpio_descriptor_acquire(gpio0, config->pin_reset, GPIO_FLAG_DIRECTION_OUTPUT, GPIO_OWNER_GPIO);
```

O `Driver` é registrado manualmente no módulo (porque o kernel chama `start()` antes de construir a lista `Module.drivers`):

```cpp
// module.cpp
static error_t start() {
    if (driver_construct_add(&ili9341_spi_driver) != ERROR_NONE) { ... }
    // carrega settings, depois ili9341panel::startPanel(config)
}
// Driver ili9341_spi_driver (Ili9341Spi.cpp):
Driver ili9341_spi_driver = {
    .name = "ili9341-spi",
    .compatible = (const char*[]) { "tactilityapps,ili9341-spi", nullptr },
    .start_device = start, .stop_device = stop,
    .api = &ILI9341_SPI_DISPLAY_API,
    .device_type = &DISPLAY_TYPE,
};
```

`Ili9341Spi.cpp` também contém uma tabela de comandos MIPI DCS (`INIT_COMMANDS[]`), reset via GPIO + delay 120 ms, e um recurso de bring-up (`probe_control_pins_on_id_failure`) que aciona DC/RESET/CS um a um para identificação com multímetro. Este é o padrão de referência para **qualquer driver bit-bang de periférico**.

### 5.3 `UnitLcdGfx` e `UnitLcdGfxDemo` (display I2C renderizado via Gfx)

- `FlowAPP_Hub/Libraries/UnitLcdGfx/Include/UnitLcdSink.h` — adapta o `UnitLcd` (display I2C) à interface `gfx::Sink`, enviando framebuffer RGB565 via `lcd_.setWindow()` + `lcd_.writePixels()`.
- `FlowAPP_Hub/Apps/UnitLcdGfxDemo/` — demo que usa o sink. Seu `GroveLookup.cpp` localiza o I2C do Grove com o mesmo padrão do M5UnitTest:

```cpp
// UnitLcdGfxDemo/main/Source/GroveLookup.cpp
device_for_each_of_type(&GROVE_TYPE, &search, onGroveDevice);
// onGroveDevice: grove_get_mode(...) == GROVE_MODE_I2C, depois procura filho I2C_CONTROLLER_TYPE ready
```

> Nota: apesar do nome, `UnitLcdGfx`/`UnitLcdGfxDemo` usam **I2C** (o `UnitLcd` é I2C 0x3E), não SPI. O SPI de display fica no `MystifySpiDemo`.

---

## 6. I2C e módulos M5Stack

### 6.1 API I2C do kernel

Header: `FlowLABSDK/Libraries/FlowLABKernel/include/tactility/drivers/i2c_controller.h`.

```c
error_t i2c_controller_read(struct Device*, uint8_t address, uint8_t* data, size_t dataSize, TickType_t timeout);
error_t i2c_controller_write(struct Device*, uint8_t address, const uint8_t* data, uint16_t dataSize, TickType_t timeout);
error_t i2c_controller_write_read(struct Device*, uint8_t address, const uint8_t* w, size_t wSize, uint8_t* r, size_t rSize, TickType_t timeout);
error_t i2c_controller_read_register(...);   // + write_register / write_register_array / register8_get/set / register16le/be_get/set ...
error_t i2c_controller_has_device_at_address(struct Device*, uint8_t address, TickType_t timeout);
extern const struct DeviceType I2C_CONTROLLER_TYPE;
```

Endereços são **7 bits**. Toda operação recebe `TickType_t timeout` (usa-se `pdMS_TO_TICKS(...)`).

### 6.2 Biblioteca `M5UnitModules`

Caminho: `FlowAPP_Hub/Libraries/M5UnitModules/` (`Include/*.h` + `Source/*.cpp`). Drivers (tabela do `README.md`):

| Header | Unidade | Interface | Endereço |
|---|---|---|---|
| `Unit8Encoder.h` | 8Encoder (8 encoders + LEDs) | I2C | 0x41 |
| `UnitByteButton.h` | ByteButton (8 botões + RGB) | I2C | 0x47 |
| `UnitJoystick2.h` | Joystick2 (XY + botão + LED) | I2C | 0x63 |
| `UnitScroll.h` | Scroll (encoder + botão + LED) | I2C | 0x40 |
| `UnitPaHub.h` | PaHub (mux I2C PCA9548AP, 6 canais) | I2C | 0x70 |
| `UnitLcd.h` | LCD Unit (135×240 IPS, ESP32 interno) | I2C | 0x3E |
| `UnitDualButton.h` | Dual Button (2 botões) | GPIO | — |
| `UnitCardKB2.h` | CardKB2 (teclado QWERTY) | I2C / UART | 0x5F |
| `UnitMidi.h` | MIDI/Synth (SAM2695) | UART | 31250 bps |
| `UnitRfid2.h` | RFID2 (WS1850S/MFRC522) | I2C | 0x28 |

**Padrão de driver comum (classe C++ com `begin(Device*)`):**

```cpp
// Unit8Encoder.h
class Unit8Encoder {
public:
    static constexpr uint8_t DEFAULT_ADDR = 0x41;
    [[nodiscard]] bool begin(Device* dev, uint8_t addr = DEFAULT_ADDR);
    bool isPresent() const { return dev_ != nullptr; }
    bool readAll(int32_t deltas[8], uint8_t buttons[8]);
    bool readSwitch(bool& state);
    void setLed(uint8_t idx, uint32_t rgb);
    // ...
private:
    Device* dev_ = nullptr;
    uint8_t addr_ = DEFAULT_ADDR;
};
```

`begin()` segue sempre: `device_is_ready(dev)` → `unitProbe(dev, addr)` (probe de identidade) → leitura de registros de identidade (versão/endereço) → escrita de init → `dev_ = dev`. Veja `Unit8Encoder.cpp:12-83`.

### 6.3 Protocolo I2C dos módulos STM32 — `UnitCommon.h`

`FlowAPP_Hub/Libraries/M5UnitModules/Include/UnitCommon.h` documenta o cuidado central: os M5Units baseados em **STM32** exigem **STOP entre a escrita do ponteiro de registrador e a leitura** (o HAL STM32 popula o buffer após o STOP). Por isso o `i2c_controller_read_register` (repeated-START) causaria erro de barramento.

Helpers reais:

```cpp
// UnitCommon.h
static constexpr uint32_t UNIT_I2C_TIMEOUT_MS = 20;
static constexpr uint32_t UNIT_STM32_READ_DELAY_MS = 3;   // STOP + delay antes da leitura

inline bool unitWriteReg(Device* dev, uint8_t addr, uint8_t reg, const uint8_t* buf, uint16_t len);
inline bool unitWriteRegPtr(Device* dev, uint8_t addr, uint8_t reg);
inline bool unitReadReg(Device* dev, uint8_t addr, uint8_t reg, uint8_t* buf, uint16_t len) {
    if (!unitWriteRegPtr(dev, addr, reg)) return false;
    vTaskDelay(pdMS_TO_TICKS(UNIT_STM32_READ_DELAY_MS));
    return i2c_controller_read(dev, addr, buf, len, pdMS_TO_TICKS(UNIT_I2C_TIMEOUT_MS)) == ERROR_NONE;
}
inline bool unitProbe(Device* dev, uint8_t addr);   // retenta 5x, aceita 1º ACK
```

O `unitProbe` evita `i2c_controller_has_device_at_address()` (o `i2c_master_probe()` do ESP-IDF 6.1 pode dar falso-ACK) e valida **registros de identidade**: firmware `0xFE` (1–15) para 8Encoder/Scroll/ByteButton/Joystick2, ID de 4 bytes (`0x04`→`0x77 0x89`) para o LCD, `0xF1` para CardKB2, `VersionReg 0x37` para RFID2, controle do PaHub.

`UnitPaHub.cpp` mostra o mux: `select(channel)` escreve `1 << channel` com retry, `vTaskDelay(3ms)` de settle, e `deselect()` escreve `0x00`; o cache `channel_` é invalidado em falha.

### 6.4 O app `M5UnitTest` que exercita os módulos

Arquivos: `FlowAPP_Hub/Apps/M5UnitTest/main/Source/`.

- `main.cpp` / `M5UnitTest.cpp` — cria a janela e uma lista de 11 testes (`UNIT_ENTRIES[11]`), cada um com `create`/`stop`.
- `TestListView.cpp` — lista de seleção.
- `GroveLookup.cpp` — **auto-detecção do barramento**: em vez de usar nome fixo `i2c1`, percorre os ports Grove em modo I2C e acha o controlador filho:

```cpp
// M5UnitTest/main/Source/GroveLookup.cpp
Device* findGroveI2cDevice() { return findGroveChild(&I2C_CONTROLLER_TYPE); }
// findGroveChild: device_for_each_of_type(&GROVE_TYPE, ...) -> grove_get_mode == GROVE_MODE_I2C
//                 -> device_for_each_child -> device_get_type(child) == &I2C_CONTROLLER_TYPE && device_is_ready(child)
```

- `TestUnitJoystick2.cpp` — mostra **auto-detecção PaHub vs. direto** e o loop de leitura:

```cpp
// TestUnitJoystick2.cpp (testUnitJoystick2Start)
Device* i2c = findGroveI2cDevice();
if (self->hub_.begin(i2c)) {                    // tenta PaHub primeiro
    for (uint8_t ch = 0; ch < UnitPaHub::NUM_CHANNELS && !found; ch++) {
        if (!self->hub_.select(ch)) continue;
        if (self->unit_.begin(i2c)) { self->usingPaHub_ = true; self->channel_ = ch; found = true; }
    }
    if (!found) self->hub_.deselect();
}
if (!found && self->unit_.begin(i2c)) { ... }   // depois tenta direto
// ...
self->timer_ = lv_timer_create(onTimer, 50, self);   // poll a 50 ms
```

- `TestUnitDualButton.cpp` — usa GPIO por nome `device_get_by_name("gpio0", &gpio)`, pinos configuráveis (0–57) e poll a 50 ms.
- `main/CMakeLists.txt` — como a biblioteca é embutida no app (sem virar componente):

```cmake
include("$ENV{FLOWLAB_SDK_PATH}/FlowLABSDK.cmake")
file(GLOB_RECURSE SOURCE_FILES Source/*.c*)
file(GLOB_RECURSE UNIT_MODULE_FILES ../../../Libraries/M5UnitModules/Source/*.c*)
tactility_component_register(SRCS ${SOURCE_FILES} ${UNIT_MODULE_FILES} INCLUDE_DIRS ../../../Libraries/M5UnitModules/Include)
```

---

## 7. Encoders, joysticks e botões físicos

### 7.1 Encoders (rotação) — I2C

`Unit8Encoder` (8 encoders, I2C 0x41) e `UnitScroll` (1 encoder + botão, I2C 0x40). Leitura de deltas em "detents" (hardware conta 4 pulsos por detent, dividido por 4 no driver):

```cpp
// Unit8Encoder.cpp (readAll)
for (int i = 0; i < 8; i++) {
    uint8_t buf[4] = {};
    if (!unitReadReg(dev_, addr_, REG_INCREMENT + i * 4, buf, 4)) return false;
    int32_t val; memcpy(&val, buf, 4);
    deltas[i] = val / 4;   // 4 pulsos por detent
}
// botões em 0x50 + i, switch em 0x60, LEDs em 0x70 + i*3
```

A interface com a navegação de foco do LVGL é feita pelos codepoints `CODEPOINT_FOCUS_NEXT`/`CODEPOINT_FOCUS_PREVIOUS` (ver seção 3.1), que são exatamente o mecanismo previsto para "dispositivos que só avançam entre widgets (ex.: roda de encoder)".

### 7.2 Joysticks — I2C

`UnitJoystick2` (I2C 0x63) — XY analógico 12/8 bits + botão + LED:

```cpp
// UnitJoystick2.h
bool readXY12(int16_t* x, int16_t* y);   // offset-corrigido, centro = 0, ±2048
bool readXY12Raw(uint16_t* x, uint16_t* y); // 0..4095, centro ~2048
bool isPressed() const;                   // inverte o "0=pressed" do registrador 0x20
bool setLed(uint32_t rgb);
```

O `TestUnitJoystick2.cpp` normaliza `±2048 → -1..1`, aplica clamp circular e posiciona um "dot" num círculo.

### 7.3 Botões físicos

Três níveis de abstração coexistem:

1. **Botão I2C em módulo** (`UnitByteButton` 8 botões, `UnitDualButton` 2 botões GPIO, botão do `UnitJoystick2`/`UnitScroll`).
2. **Botão GPIO genérico** — `UnitDualButton` adquire pinos com `GPIO_FLAG_DIRECTION_INPUT | GPIO_FLAG_PULL_UP` (ver seção 2.3).
3. **Dispositivo de botão do kernel** — header `FlowLABSDK/Libraries/FlowLABKernel/include/tactility/drivers/button.h`:

```c
struct ButtonEvent { uint16_t code; enum ButtonValue value; uint32_t timestamp_ms; };
error_t button_is_pressed(struct Device*, bool* pressed);
error_t button_subscribe(struct Device*, struct ButtonEventSubscription*);
error_t button_poll(struct Device*, struct ButtonEventSubscription*, struct ButtonEvent*);
error_t button_callback_add(button_event_callback_t, void* context);
extern const struct DeviceType BUTTON_TYPE;
```

Os códigos seguem o numbering do Linux input, em `tactility/drivers/input_codes.h`: `BUTTON_KEY_ENTER 28`, `BUTTON_KEY_UP 103`, `BUTTON_KEY_LEFT 105`, `BUTTON_KEY_RIGHT 106`, `BUTTON_KEY_DOWN 108`, `BUTTON_KEY_BACK 158`, `BUTTON_KEY_POWER 116`, etc.

### 7.4 Teclado CardKB2

`UnitCardKB2` opera em I2C (0x5F) e também em modo UART (`beginUart`, `getKey()`), traduzindo `Fn+setas` para `0x1E/0x1F/0x1D/0x1C`. Em modo BLE HID, o `BluetoothHidHost` do Tactility mapeia os keycodes para `LV_KEY_*`.

---

## 8. Padrões de inicialização, leitura e tratamento de erros

Síntese do que é consistente em todo o repositório:

1. **Obter o device pelo tipo/nome e checar `device_is_ready()`** antes de usar; `device_get_*` devolve referência e **deve** ser seguido de `device_put()`.
2. **`begin()` em duas fases** (drivers de módulo): *probe* de presença (com retry) → *validação de identidade* por leitura de registrador conhecido → escrita de init. Retorna `bool`; estado presente em `isPresent()`/`dev_ != nullptr`.
3. **Polling por `lv_timer`** para leitura contínua de sensores (20 ms a 1 s), nunca `vTaskDelay` em loop na task LVGL. Timer de UI é criado/destruído junto com os widgets (`lv_timer_create` / `lv_timer_delete`).
4. **Guarda de janela ativa**: callbacks de timer checam `window_manager_get_state(...) != WINDOW_STATE_GRANTED` e retornam cedo (`TestUnitJoystick2.cpp:62`, `TestUnitDualButton.cpp:105`).
5. **Toda operação de barramento recebe timeout** (`pdMS_TO_TICKS(...)`); falha é `error_t != ERROR_NONE` ou `bool false`, com `LOG_W`/`ESP_LOGW` e fallback seguro (ex.: pino não lido → `high=false`; botão não lido → "não pressionado").
6. **Leitura de I2C STM32** exige STOP + delay (repeated-START quebra) — ver `UnitCommon.h`.
7. **Barramento Grove** é descoberto por tipo (`GROVE_TYPE` → filho `I2C_CONTROLLER_TYPE`/`UART_CONTROLLER_TYPE`), não por nome fixo.
8. **ADC do kernel existe mas ainda não é usado por nenhum app**: `tactility/drivers/adc_controller.h` expõe `adc_controller_read_raw()` / `adc_channel_read_raw()` e `ADC_CONTROLLER_TYPE`, e a plataforma tem `tactility/drivers/esp32_adc_oneshot.h` (`Esp32AdcOneshotConfig`). Uma busca por `adc_controller_read_raw`/`ADC_CONTROLLER_TYPE` em `FlowAPP_Hub` não encontra nenhum uso real.

---

## Recomendações para o app CelulaCarga

Com base nos padrões reais do projeto, recomendo para a leitura de célula de carga:

1. **Preferir HX711 por bit-bang em GPIO, seguindo o padrão do `Ili9341Spi.cpp`/`UnitDualButton.cpp`.**
   A célula de carga mais comum usa o HX711 (dois pinos: `DOUT` = entrada de dados, `PD_SCK` = clock de saída), e o projeto já demonstra exatamente esse estilo: adquira `DOUT` com `gpio_descriptor_acquire(gpio0, pin, GPIO_FLAG_DIRECTION_INPUT | GPIO_FLAG_PULL_UP, GPIO_OWNER_GPIO)` e `PD_SCK` com `GPIO_FLAG_DIRECTION_OUTPUT`, depois alterne o clock com `gpio_descriptor_set_level()` e leia com `gpio_descriptor_get_level()` (o `Ili9341Spi.cpp` faz o mesmo para DC/CS/RESET). Obtenha o controlador com `device_get_by_name("gpio0", &dev)` e libere com `device_put()` + `gpio_descriptor_release()` no teardown. Não use `device_find_by_name` (não existe).

2. **Se a precisão/ruído do bit-bang for insuficiente, use um ADC I2C (NAU7802/ADS1232/ADS1115) criando um driver no molde dos `Unit*`.**
   Replique o padrão `Unit8Encoder`/`UnitJoystick2`: classe com `begin(Device* i2c, uint8_t addr)`, `unitProbe` de identidade + `unitReadReg` (STOP + `vTaskDelay(3ms)`), registradores 16/24 bits via `i2c_controller_read_register`/`i2c_controller_read`, timeout `pdMS_TO_TICKS(...)`. Descubra o barramento como o `M5UnitTest/GroveLookup.cpp` (`device_for_each_of_type(&GROVE_TYPE, ...)` → filho `I2C_CONTROLLER_TYPE`), em vez de nome `i2c1` fixo.

3. **Para ADC no próprio ESP32 (sem chip externo), use a API de ADC do kernel — mas valide antes, pois nenhum app a exercita hoje.**
   `adc_controller_read_raw()`/`adc_channel_read_raw()` + `ADC_CONTROLLER_TYPE` existem no SDK (`tactility/drivers/adc_controller.h`), porém não há nenhum uso real em `FlowAPP_Hub` para copiar. Se seguir por aí, trate como caminho novo e adicione calibração/atenuação conforme o `Esp32AdcOneshotConfig`.

4. **Faça a leitura por `lv_timer` (polling), não por loop bloqueante nem interrupção na task LVGL.**
   O HX711 exige ~24 pulsos de clock e tem taxas de 10/80 SPS; leia a amostra num timer LVGL (ex.: 100 ms, como o app `GPIO` faz com `INTERVALS_MS`) e rode a média/tara/calibração na própria callback, guardando o estado na struct `Context` do app. Proteja a callback com `window_manager_get_state(...) == WINDOW_STATE_GRANTED` (padrão `TestUnitJoystick2.cpp`).

5. **Isole o hardware numa classe "driver" com `begin()`/`isPresent()`/`end()`, mantendo a UI desacoplada.**
   Siga `UnitDualButton`/`Unit8Encoder`: `begin()` faz aquisição + init e devolve `bool`; leituras devolvem `bool` (sucesso) ou `error_t`, com `LOG_W` em falha e valor de fallback seguro (peso zero / estado inválido). Em `main.cpp`, chame `begin()` antes de `window_manager_create_ext(...)` e `end()`/`device_put()` no teardown, como `gpioInit`/`gpioTeardown` em `GPIO/main/Source/Gpio.cpp`.

6. **Embute qualquer dependência de hardware como código-fonte no `main/CMakeLists.txt`, no padrão do `M5UnitTest`.**
   Se criar um driver de ADC/HX711 compartilhado, coloque-o em `FlowAPP_Hub/Libraries/` e inclua com `file(GLOB_RECURSE ... ../../../Libraries/.../Source/*.c*)` + `INCLUDE_DIRS`, usando `tactility_component_register(...)` e `include("$ENV{FLOWLAB_SDK_PATH}/FlowLABSDK.cmake")`. Mantenha pinos/endereço configuráveis (preferências via `Preferences`/`preferences_*`, como o app `GPIO` persiste intervalo e pinos fixados) para não hardcodar fiação.

# BLEMouseKey — implementação nativa do HID host com `esp_hid`

> **Escopo:** este documento é para o **outro workspace**, o do firmware (o checkout do kernel, ao
> lado deste workspace de apps). Nada aqui deve ser aplicado no workspace de apps. O app
> `FlowAPP_Hub/Apps/BLEMouseKey` já está pronto e compilado; ele é somente a UI.
>
> **Objetivo:** trocar a implementação NimBLE/GATT manual do HID host do firmware pelo componente
> oficial da Espressif **`esp_hid`** (`esp_hidh`), mantendo o contrato que o app e o LVGL já usam.
>
> **Status:** plano de implementação. O firmware atual **não** usa `esp_hid`; usa uma implementação
> própria sobre NimBLE.

---

## 1. Resultado esperado

Ao final:

- teclado e mouse BLE externos funcionam em **todos os apps**;
- o firmware cria `ble_keyboard0` (`KEYBOARD_TYPE`) e `ble_mouse0` (`MOUSE_TYPE`) como hoje;
- o LVGL liga esses devices automaticamente e **esconde o teclado virtual** quando o teclado BLE
  está conectado;
- mouse BLE e toque funcionam **em paralelo**;
- o app `BLEMouseKey` continua funcionando **sem nenhuma alteração**;
- o driver GATT manual de ~1000 linhas é substituído pelo `esp_hid`, mantendo a API pública
  `bluetooth_host_connect()` / `bluetooth_host_disconnect()`.

O driver oficial já cobre descoberta de serviço HID, report map, report IDs, input reports,
battery e fechamento. O que continua sendo responsabilidade do FlowLAB é:

1. **conectar** ao peer (scan/pareamento já existem no serviço Bluetooth);
2. **traduzir** os eventos do `esp_hidh` para os devices/queues do kernel;
3. manter o **contrato de devices** que o LVGL consome.

---

## 2. Estado atual — evidências no firmware

| Arquivo | Papel hoje |
|---|---|
| `Platforms/platform-esp32/source/drivers/bluetooth/esp32_ble_hid_host.cpp` | HID host manual: descobre GATT, lê report map, assina report chars, faz parsing de teclado/mouse e cria os child devices. |
| `Platforms/platform-esp32/source/drivers/bluetooth/esp32_ble.cpp` | `api_host_connect` chama `ble_hid_host_connect`; `api_host_disconnect` chama `ble_hid_host_disconnect`; pareamento é automático pelo NimBLE SM. |
| `Modules/bluetooth-module/source/bluetooth_service.cpp` | Serviço de scan/pareamento/auto-connect. Hoje rastreia **um** HID host (`hid_host_connected`, `hid_host_addr`). |
| `Modules/lvgl-module/source/devices/devices.cpp` | Escuta `DEVICE_EVENT_STARTED` e liga `KEYBOARD_TYPE`/`MOUSE_TYPE` a `lvgl_keyboard_add()`/`lvgl_mouse_add()`. |
| `Modules/lvgl-module/source/devices/keyboard.cpp` | `lvgl_hardware_keyboard_is_available()` e `lvgl_software_keyboard_is_enabled()`; o textarea recheca no foco. |
| `Modules/lvgl-module/source/devices/mouse.cpp` | Cria um `lv_indev_t` pointer separado com cursor. |
| `FlowLABKernel/source/symbols.c` | Exporta as APIs `bluetooth_*` para os apps. |

O driver atual **não** usa `esp_hid`; ele implementa o GATT client manualmente
(`ble_gap_connect`, descoberta de serviço, report map, etc.).

### 2.1 O que o app espera (contrato que não pode quebrar)

O app [`BLEMouseKey`](../README.md) usa apenas as APIs exportadas pelo kernel:

```c
bluetooth_scan_start(device);
bluetooth_scan_stop(device);
bluetooth_host_connect(device, addr);
bluetooth_host_disconnect(device, addr);
bluetooth_event_subscribe(device, &sub, &event_group);
bluetooth_event_poll(&sub, &event);
```

E depende de:

- eventos `BT_EVENT_PEER_FOUND`, `BT_EVENT_SCAN_FINISHED`, `BT_EVENT_PAIR_RESULT`,
  `BT_EVENT_PROFILE_STATE_CHANGED` com `profile = BT_PROFILE_HID_HOST`;
- devices com os nomes **exatos** `ble_keyboard0` e `ble_mouse0`;
- `KEYBOARD_TYPE` com `capabilities = 0` (não marcar `KEYBOARD_CAPABILITY_RESTRICTED`);
- binding automático do LVGL via `DEVICE_EVENT_STARTED`.

O app **não chama** `esp_hidh` e não deve passar a chamar: ele é ELF e só usa símbolos do firmware.

---

## 3. Por que `esp_hid` é viável

O componente oficial do ESP-IDF 6.1.1 está em:

```
C:\esp\v6.1.1\esp-idf\components\esp_hid
```

Ele tem backend **NimBLE** (`include/esp_hidh_nimble.h`, `src/nimble_hidh.c`), e o firmware já tem:

```
CONFIG_BT_ENABLED=y
CONFIG_BT_NIMBLE_ENABLED=y
CONFIG_BT_NIMBLE_ROLE_CENTRAL=y
CONFIG_BT_NIMBLE_GATT_CLIENT=y
CONFIG_BT_NIMBLE_MAX_CONNECTIONS=3
```

Portanto **não é necessário trocar para Bluedroid**. O `esp_hid` usa a mesma stack NimBLE já usada
pelo FlowLAB.

O componente **não está linkado no firmware hoje**; a primeira mudança é adicioná-lo.

---

## 4. Arquitetura alvo

```
ble_hid_host_connect(addr)
  └─ worker task (não bloquear a app task/NimBLE host task)
       └─ esp_hidh_dev_open(addr, ESP_HID_TRANSPORT_BLE, addr_type)   // bloqueia até abrir
            └─ evento ESP_HIDH_OPEN_EVENT
                 ├─ cria/starta ble_keyboard0 (KEYBOARD_TYPE)
                 ├─ cria/starta ble_mouse0    (MOUSE_TYPE)
                 └─ fireProfileState(addr, CONNECTED)

ESP_HIDH_INPUT_EVENT
  ├─ usage == ESP_HID_USAGE_KEYBOARD → handleKeyboardReport(data, len)
  └─ usage == ESP_HID_USAGE_MOUSE    → handleMouseReport(data, len)

ESP_HIDH_CLOSE_EVENT
  ├─ destrói os devices
  ├─ fireProfileState(addr, IDLE)
  └─ esp_hidh_dev_free(dev)
```

O LVGL continua igual:

```
DEVICE_EVENT_STARTED(KEYBOARD_TYPE) → lvgl_keyboard_add()
DEVICE_EVENT_STARTED(MOUSE_TYPE)    → lvgl_mouse_add()
```

---

## 5. Mudanças por arquivo

| Arquivo | Ação |
|---|---|
| `Platforms/platform-esp32/CMakeLists.txt` | Adicionar `esp_hid` às dependências privadas/opcionais. |
| `Platforms/platform-esp32/source/drivers/bluetooth/esp32_ble_hid_host.cpp` | Substituir o GATT/report-map manual pelo `esp_hidh`; manter drivers, devices e filas. |
| `Platforms/platform-esp32/private/bluetooth/esp32_ble_hid_host.h` | Ajustar o estado privado se necessário (ponteiro `esp_hidh_dev_t`, fila de conexão). |
| `Platforms/platform-esp32/source/drivers/bluetooth/esp32_ble.cpp` | Provavelmente **sem mudança**: `api_host_connect/disconnect` continuam chamando as mesmas funções. |
| `Modules/bluetooth-module/source/bluetooth_service.cpp` | **Sem mudança na fase 1** (um HID host). Fase 2: lista de conexões. |
| `FlowLABKernel/source/symbols.c` | **Sem mudança na fase 1**. Só adicionar símbolos se criar API nova (ex.: bateria). |
| `Modules/lvgl-module/source/devices/devices.cpp` | Opcional: chamar `system_bars_add_pointer()` no mouse BLE. |

> **Não rode o driver antigo e o `esp_hid` juntos.** Os dois abrem GATT client para o mesmo peer e
> disputam a conexão. A troca é uma substituição, não uma camada.

---

## 6. Implementação passo a passo

### 6.1 Adicionar o componente

Em `Platforms/platform-esp32/CMakeLists.txt`, perto do `bt`:

```cmake
idf_component_optional_requires(PRIVATE esp_hid)
```

Alternativa: acrescentar `esp_hid` a `PRIV_REQUIRES_LIST`. O `optional_requires` é preferível
porque o componente só é necessário quando o Bluetooth está habilitado.

O `esp_hid` já declara `REQUIRES esp_event bt`; o firmware já tem ambos.

### 6.2 Inicializar o `esp_hidh`

Em `ble_hid_host_init()` (hoje por volta da linha 931), depois de criar `HidHostState` e os drivers:

```cpp
#include <esp_hidh.h>

static void onHidEvent(void* arg, esp_event_base_t base, int32_t id, void* data) {
    auto* state = static_cast<HidHostState*>(arg);
    auto* event = static_cast<esp_hidh_event_data_t*>(data);
    // ... ver 6.4
}

// dentro de ble_hid_host_init:
esp_hidh_config_t config = {
    .callback = onHidEvent,
    .event_stack_size = 4096,
    .callback_arg = state,
};

esp_err_t err = esp_hidh_init(&config);
if (err != ESP_OK) {
    LOG_E(TAG, "esp_hidh_init failed: %s", esp_err_to_name(err));
    // limpar drivers/estado e retornar ERROR_RESOURCE
}
```

O callback roda na task do event loop do `esp_hidh`, **não** na NimBLE host task. Evite bloquear
dentro dele.

### 6.3 Conectar sem bloquear a app task

`esp_hidh_dev_open()` **bloqueia** até conectar e descobrir os serviços (timeout interno de 30 s).
Não chame isso da app task, da task da LVGL ou da NimBLE host task. Use o worker/dispatcher que o
driver já tem (ou crie um).

O driver atual tem `lookupPeerAddress()` (linha ~915), que resolve o `address_type` a partir dos
resultados de scan. Reutilize:

```cpp
static void connectWorker(void* arg) {
    auto* job = static_cast<ConnectJob*>(arg);
    auto* state = job->state;

    // NimBLE rejeita ble_gap_connect() enquanto há discovery ativo. O driver antigo já
    // cancelava o scan antes de conectar; preserve isso.
    if (ble_gap_disc_active()) {
        ble_gap_disc_cancel();
        // publique BT_EVENT_SCAN_FINISHED para o serviço/app atualizarem o estado
    }

    esp_hidh_dev_t* dev = esp_hidh_dev_open(
        job->address.val,
        ESP_HID_TRANSPORT_BLE,
        job->address.type
    );

    if (dev == nullptr) {
        LOG_W(TAG, "esp_hidh_dev_open failed");
        fireProfileState(job->addr, BT_PROFILE_STATE_IDLE);
    }
    // Não crie devices aqui: espere o ESP_HIDH_OPEN_EVENT, que é postado depois da
    // descoberta dos serviços. Não marque CONNECTED aqui.

    delete job;
}
```

Em `ble_hid_host_connect()`:

```cpp
error_t ble_hid_host_connect(Device* device, const BtAddr addr) {
    // valida rádio, worker, etc. como hoje
    auto bleAddr = lookupPeerAddress(ctx, addr);

    auto* job = new (std::nothrow) ConnectJob { state, addr, bleAddr };
    if (job == nullptr) return ERROR_OUT_OF_MEMORY;

    // dispatcher_dispatch(handle, callbackContext, callback) — o contexto chega em `arg`.
    if (dispatcher_dispatch(state->dispatcher, job, connectWorker) != ERROR_NONE) {
        delete job;
        return ERROR_RESOURCE;
    }
    fireProfileState(addr, BT_PROFILE_STATE_CONNECTING);
    return ERROR_NONE;
}
```

Aumente a stack do worker de `4096` para pelo menos **8192** se o `esp_hidh_dev_open` rodar nele
(o GATT client + callbacks do NimBLE usam bastante stack). O `event_stack_size` do `esp_hidh` pode
ficar em 4096.

### 6.4 Callback de eventos

```cpp
static void onHidEvent(void* arg, esp_event_base_t base, int32_t id, void* data) {
    auto* state = static_cast<HidHostState*>(arg);
    auto* event = static_cast<esp_hidh_event_data_t*>(data);

    switch (id) {
        case ESP_HIDH_OPEN_EVENT: {
            auto* dev = event->open.dev;
            const uint8_t* bda = esp_hidh_dev_bda_get(dev);

            // O usage do device pode ser GENERIC em combos. Olhe os reports.
            if (deviceHasUsage(dev, ESP_HID_USAGE_KEYBOARD)) {
                dispatchConstructKeyboard(state);
            }
            if (deviceHasUsage(dev, ESP_HID_USAGE_MOUSE)) {
                dispatchConstructMouse(state);
            }

            fireProfileState(bda, BT_PROFILE_STATE_CONNECTED);
            break;
        }

        case ESP_HIDH_INPUT_EVENT: {
            const auto& input = event->input;
            if (input.usage == ESP_HID_USAGE_KEYBOARD) {
                handleKeyboardReport(input.data, input.length);
            } else if (input.usage == ESP_HID_USAGE_MOUSE) {
                handleMouseReport(input.data, input.length);
            }
            // input.data só é válido durante o callback: copie/processe imediatamente.
            break;
        }

        case ESP_HIDH_CLOSE_EVENT: {
            auto* dev = event->close.dev;
            const uint8_t* bda = esp_hidh_dev_bda_get(dev);

            dispatchDestructDevices(state);
            fireProfileState(bda, BT_PROFILE_STATE_IDLE);
            esp_hidh_dev_free(dev); // obrigatório no CLOSE
            break;
        }

        case ESP_HIDH_BATTERY_EVENT: {
            // opcional: guardar event->battery.level para uma API futura
            break;
        }

        default:
            break;
    }
}
```

`deviceHasUsage()`:

```cpp
static bool deviceHasUsage(esp_hidh_dev_t* dev, esp_hid_usage_t usage) {
    size_t count = 0;
    esp_hid_report_item_t* reports = nullptr;
    if (esp_hidh_dev_reports_get(dev, &count, &reports) != ESP_OK) {
        return false;
    }
    for (size_t i = 0; i < count; i++) {
        if (reports[i].usage == usage) return true;
    }
    return false;
}
```

Confira o campo exato em `esp_hidh.h`/`esp_hid_common.h` da versão 6.1.1 (o nome é
`esp_hid_report_item_t` e o campo é `usage`).

### 6.5 Teclado

Reutilize `publishKey()` + `handleKeyboardReport()` do driver atual (linhas ~279–350), mudando
apenas a origem dos bytes:

```cpp
// boot report: [modifier, reserved, key0..key5]
// Alguns report descriptors incluem o report ID como primeiro byte.
static void handleKeyboardReport(const uint8_t* data, uint16_t len) {
    if (len < 3) return;
    // Se o descritor usa report ID e o esp_hidh não o removeu, pule-o.
    // Valide com log em um teclado real antes de fixar a regra.
    ...
}
```

- continue usando `keyboard_key_from_hid_usage(hid_modifier, hid_keycode, caps_lock, num_lock)`;
- continue preenchendo `KeyboardKeyData` com `modifiers`, `hid_keycode`, `hid_modifier`;
- mantenha a fila por device (`keyboardDevice` + `QueueHandle_t`).

Caps/Num Lock: o driver atual passa `false`; o `esp_hidh` permite ler/escrever output reports, então
dá para melhorar depois. Não é requisito da primeira versão.

### 6.6 Mouse

Reutilize `handleMouseReport()` (linhas ~352–360):

```cpp
static void handleMouseReport(const uint8_t* data, uint16_t len) {
    if (len < 3) return;
    // [buttons, dx, dy, (wheel)]
    mouseButtons.store(data[0] & ((1 << MOUSE_BUTTON_COUNT) - 1));
    mouseDx.fetch_add(static_cast<int8_t>(data[1]));
    mouseDy.fetch_add(static_cast<int8_t>(data[2]));
}
```

Se o descritor tiver report ID, trate o offset antes de ler. O resto (`MouseApi`, cursor, botões)
continua igual.

### 6.7 Criar/destruir devices

Mantenha exatamente o que já existe:

```cpp
constructChildDevice(&state->keyboardDevice, "ble_keyboard0", &keyboard_driver, keyboardActive);
constructChildDevice(&state->mouseDevice, "ble_mouse0", &mouse_driver, mouseActive);
```

Regras:

- **nomes exatos** `ble_keyboard0` / `ble_mouse0`;
- `KeyboardApi.capabilities = 0` (não use `KEYBOARD_CAPABILITY_RESTRICTED`);
- `device_start()` dispara o listener do LVGL; faça isso no worker/event loop, nunca na NimBLE host
  task;
- ao desconectar, `device_stop()` + `device_remove()` + `device_destruct()`.

O código atual de `constructChildDevice`/`destructChildDevice` (linhas ~184–238) serve sem mudança.

### 6.8 Desconectar e finalizar

```cpp
error_t ble_hid_host_disconnect() {
    if (!state->device) return ERROR_INVALID_STATE;
    esp_hidh_dev_close(state->device);
    // Aguarde o ESP_HIDH_CLOSE_EVENT; ele destrói devices e chama esp_hidh_dev_free().
    return ERROR_NONE;
}
```

Em `ble_hid_host_deinit()`:

1. feche todos os devices abertos;
2. aguarde os `CLOSE_EVENT`;
3. chame `esp_hidh_deinit()`;
4. destrua drivers/worker/estado.

Se o `api_host_disconnect` recebe um `addr`, encontre o device por
`esp_hidh_dev_bda_get(dev)` e compare com o endereço. `esp_hidh` suporta mais de um device; nesta
fase, com um só, o lookup é trivial.

---

## 7. Contrato com o app e com o LVGL

Não altere:

| Contrato | Valor esperado |
|---|---|
| API de conexão | `bluetooth_host_connect(Device*, const BtAddr)` |
| API de desconexão | `bluetooth_host_disconnect(Device*, const BtAddr)` |
| Eventos | `BT_EVENT_PROFILE_STATE_CHANGED` com `profile = BT_PROFILE_HID_HOST` |
| Device teclado | `ble_keyboard0`, tipo `KEYBOARD_TYPE` |
| Device mouse | `ble_mouse0`, tipo `MOUSE_TYPE` |
| Capabilities do teclado | `0` |
| Binding LVGL | automático via `DEVICE_EVENT_STARTED` |
| App | nenhuma mudança na fase 1 |

O app `BLEMouseKey` foi compilado e o `check-app-symbols.py` passou usando exatamente essas APIs.

---

## 8. Teclado virtual: por que ele desliga sozinho

O fluxo no firmware/LVGL é:

```cpp
bool lvgl_hardware_keyboard_is_available() {
    // percorre KEYBOARD_TYPE prontos, ignorando KEYBOARD_CAPABILITY_RESTRICTED
}

bool lvgl_software_keyboard_is_enabled() {
    return !lvgl_hardware_keyboard_is_available();
}
```

E `textarea_show_keyboard()` recheca `lvgl_software_keyboard_is_enabled()` a cada foco. Portanto:

- **crie e starte um `KEYBOARD_TYPE` real** → o teclado virtual some;
- **não crie apenas um indev customizado** com `lvgl_hardware_keyboard_add_custom()` → o teclado
  virtual **não** some, porque a checagem olha devices do kernel;
- quando o device for parado/removido, o teclado virtual volta no próximo foco.

Não é necessário o app chamar `lvgl_keyboard_disable()` nem esconder o widget de teclado. A única
coisa a garantir é que o device exista e esteja `ready`.

---

## 9. Mouse + toque em paralelo

- Toque continua em `lvgl_pointer_add()` (um ou mais `LV_INDEV_TYPE_POINTER`).
- Mouse BLE entra em `lvgl_mouse_add()`, que cria **outro** `lv_indev_t` pointer com cursor.
- LVGL despacha eventos para todos os indevs; não há exclusão.

O `devices.cpp` já faz esse binding no `DEVICE_EVENT_STARTED` para `MOUSE_TYPE`.

Detalhe opcional: o binding genérico **não** chama `system_bars_add_pointer()`. Se quiser que o
mouse BLE também abra o menu do sistema pelo swipe da borda, adicione no
`lvgl_bind_input_device()`:

```cpp
} else if (type == &MOUSE_TYPE) {
    lv_indev_t* indev;
    if (lvgl_mouse_add(device, display, &indev) == ERROR_NONE) {
        system_bars_add_pointer(indev);
    }
}
```

O cursor e os cliques já funcionam sem isso.

---

## 10. Fase 2 — teclado e mouse separados ao mesmo tempo

A fase 1 cobre **um** peer HID (tipicamente um combo teclado+mouse). Para dois peers simultâneos:

1. `HidHostState` passa de `connection` único para uma lista de conexões;
2. `ble_hid_host_disconnect(addr)` localiza o device por BDA;
3. `bluetooth_service.cpp` passa de `hid_host_connected`/`hid_host_addr` para uma lista;
4. `BT_EVENT_PROFILE_STATE_CHANGED` já carrega `addr`, então o app consegue distinguir;
5. os devices precisam de nomes únicos (`ble_keyboard0`, `ble_keyboard1`, …) e o app precisa
   mostrar mais de um teclado/mouse;
6. `CONFIG_BT_NIMBLE_MAX_CONNECTIONS=3` já permite 2 HID + 1 perfil periférico, mas teste a
   convivência com BLE MIDI/SPP.

O `esp_hidh` em si suporta múltiplos devices; o limite hoje é o serviço do FlowLAB e o contrato de
nomes do app.

---

## 11. Riscos e armadilhas

1. **`esp_hidh_dev_open()` bloqueia até 30 s.** Chame no worker; nunca na app task, na LVGL ou na
   NimBLE host task.
2. **Não crie devices no retorno de `esp_hidh_dev_open()`.** Espere o `ESP_HIDH_OPEN_EVENT`; a
   descoberta de serviços acontece antes do evento.
3. **`input.data` só vale durante o callback.** Copie para a fila imediatamente.
4. **Report ID / boot protocol.** Alguns descritores incluem o report ID no começo; valide com
   teclados reais e trate o offset. Não assuma que todo report é boot report de 8 bytes.
5. **Combos podem reportar `ESP_HID_USAGE_GENERIC`.** Use `esp_hidh_dev_reports_get()` para decidir
   se cria teclado, mouse ou os dois.
6. **Não misture driver antigo e `esp_hid`.** Remova o GATT/report map manual; os dois disputam o
   peer.
7. **Convivência com perfis periféricos.** O firmware também anuncia BLE MIDI/SPP; teste a
   coexistência de central (HID host) + periférico com NimBLE multi-role.
8. **Pareamento/passkey.** O `esp_hidh` não faz scan/pareamento; isso continua no serviço
   Bluetooth. O FlowLAB tem `BT_EVENT_PAIR_REQUEST`, mas hoje não tem API de resposta; dispositivos
   que exigem passkey podem precisar de trabalho extra. A maioria dos teclados/mouses usa Just Works.
9. **Layout de teclado.** `keyboard_key_from_hid_usage()` é US. ABNT2 precisa de camada de layout;
   não é responsabilidade do `esp_hid`.
10. **Bateria.** `ESP_HIDH_BATTERY_EVENT` existe, mas o app não tem API para ler. Se quiser mostrar
    bateria, exporte um símbolo/evento novo e adicione ao app.
11. **Stack/memória.** Aumente o worker para 8192; o `event_stack_size` do `esp_hidh` para 4096;
    monitore o heap/PSRAM em combos.
12. **Símbolos.** O app usa só `bluetooth_*` exportados. Se você criar uma API nova (bateria,
    múltiplos devices), adicione `DEFINE_MODULE_SYMBOL(...)` em `FlowLABKernel/source/symbols.c`.
13. **Rollback.** Mantenha o commit do driver antigo; se o `esp_hid` falhar, reverta o firmware. O
    app continua funcionando com o driver antigo (mesmo contrato).
14. **Concorrência de estado.** `HidHostState` é acessado pelo worker (que fica bloqueado dentro de
    `esp_hidh_dev_open`), pelo event loop do `esp_hidh` e pela app task. Proteja os campos
    compartilhados com mutex/atômicos e não libere o estado enquanto o worker estiver usando.
15. **Cancelamento do open.** `esp_hidh_dev_open()` não tem cancelamento; se o deinit acontecer
    durante um open, o worker pode ficar até 30 s bloqueado. Pare o worker e aguarde o join antes
    de liberar `HidHostState`/dispatcher; documente o tempo de shutdown.

---

## 12. Checklist de teste

### Build/flash

- [ ] `idf.py build` limpo.
- [ ] Flash + boot sem panic; logs do `esp_hidh` visíveis no monitor.
- [ ] `CONFIG_BT_NIMBLE_GATT_CLIENT=y`, `ROLE_CENTRAL=y`, `MAX_CONNECTIONS=3`.

### Teclado

- [ ] Pairar um teclado BLE.
- [ ] `ble_keyboard0` aparece como `KEYBOARD_TYPE` pronto.
- [ ] Digitar no campo de teste do `BLEMouseKey`.
- [ ] Abrir um textarea em outro app: **teclado virtual não aparece**.
- [ ] Desconectar o teclado; no próximo foco o teclado virtual volta.
- [ ] Teclas de navegação (setas, Tab, Enter, Esc) funcionam.
- [ ] Acentos/ABNT2: documentar que o layout é US (ou implementar camada).

### Mouse

- [ ] Pairar um mouse BLE.
- [ ] `ble_mouse0` aparece como `MOUSE_TYPE` pronto.
- [ ] Cursor move, botão esquerdo clica, scroll (se suportado) funciona.
- [ ] Tocar na tela **ao mesmo tempo** que move o mouse: ambos funcionam.
- [ ] Swipe do menu do sistema (se `system_bars_add_pointer` foi adicionado).

### Combo e ciclo de vida

- [ ] Um combo teclado+mouse cria os dois devices.
- [ ] Fechar o `BLEMouseKey`: teclado/mouse continuam; scan para.
- [ ] Reabrir o app: status continua correto.
- [ ] Desconectar/reconectar sem reiniciar.
- [ ] Reiniciar o aparelho e reconectar um peer pareado.
- [ ] Abrir o app enquanto outro perfil BLE (MIDI/SPP) está ativo.

### Casos de erro

- [ ] Peer fora de alcance: `PROFILE_STATE_IDLE`, sem travar a UI.
- [ ] `esp_hidh_dev_open` falha: app mostra "Not connected".
- [ ] Teclado com report ID: parser correto.
- [ ] Teclado que exige passkey: comportamento documentado.
- [ ] Bateria: evento recebido (se implementado).

### App

- [ ] `python build_and_publish.py check BLEMouseKey esp32p4` → `Missing : 0`.
- [ ] `check-elf-isa.ps1` → bitmanip 0 (o app já passou).
- [ ] Instalar para o teste em hardware:

```sh
# a partir de FlowAPP_Hub/
python tt.py app bir --path Apps/BLEMouseKey -a esp32p4 --host <ip-do-aparelho>
```

---

## 13. Ordem de implementação recomendada

1. Adicionar `esp_hid` ao CMake e compilar o firmware vazio (sem trocar o driver) para validar a
   dependência.
2. Criar o callback e o `ble_hid_host_init/deinit` com `esp_hidh_init/deinit`, ainda sem conectar.
3. Trocar `ble_hid_host_connect` para o worker + `esp_hidh_dev_open`, mantendo os devices antigos.
4. Portar o parsing de teclado/mouse para os eventos `ESP_HIDH_INPUT_EVENT`.
5. Remover o GATT/report-map manual.
6. Testar teclado, mouse, combo, teclado virtual e toque+mouse.
7. Opcional: `system_bars_add_pointer`, bateria, múltiplos devices.

Faça commits pequenos; o ponto de rollback é o commit antes do passo 3.

---

## 14. Referências

### Firmware

- `Platforms/platform-esp32/source/drivers/bluetooth/esp32_ble_hid_host.cpp`
  - drivers/API: ~129–176
  - child devices: ~184–238
  - relatórios: ~277–360
  - `lookupPeerAddress`: ~915
  - `ble_hid_host_init`: ~931
  - `ble_hid_host_connect`: ~1005
  - `ble_hid_host_disconnect`: ~1060
- `Platforms/platform-esp32/source/drivers/bluetooth/esp32_ble.cpp`
  - `api_pair` ~1228, `api_host_connect` ~1254, `api_host_disconnect` ~1258
- `Modules/bluetooth-module/source/bluetooth_service.cpp`
  - estado HID host: ~54–55 e ~196–269
- `Modules/lvgl-module/source/devices/devices.cpp`
  - listener: ~147–205
- `Modules/lvgl-module/source/devices/keyboard.cpp`
  - `lvgl_hardware_keyboard_is_available`: ~286
  - `textarea_show_keyboard`: ~317
  - `lvgl_software_keyboard_is_enabled`: ~546
- `Modules/lvgl-module/source/devices/mouse.cpp`
  - `lvgl_mouse_add`: ~73
- `FlowLABKernel/source/symbols.c`
  - `bluetooth_*`: ~448–467
- `Platforms/platform-esp32/CMakeLists.txt`
  - dependências: ~5–35

### ESP-IDF 6.1.1

- `components/esp_hid/include/esp_hidh.h`
  - `esp_hidh_init`, `esp_hidh_deinit`, eventos, `esp_hidh_dev_close/free`
- `components/esp_hid/include/esp_hidh_nimble.h`
  - `esp_hidh_dev_open(uint8_t* bda, esp_hid_transport_t, uint8_t remote_addr_type)`
- `components/esp_hid/src/nimble_hidh.c`
  - `esp_ble_hidh_dev_open` (~1240), `ble_gap_connect` (~1263)
- `components/esp_hid/include/esp_hid_common.h`
  - `esp_hid_usage_t` (`ESP_HID_USAGE_KEYBOARD`, `ESP_HID_USAGE_MOUSE`)

### App

- `FlowAPP_Hub/Apps/BLEMouseKey/README.md`
- `FlowAPP_Hub/Apps/BLEMouseKey/main/Source/BleMouseKey.cpp`
- `FlowAPP_Hub/Apps/BLEMouseKey/main/Source/main.cpp`

---

## 15. Critério de pronto

- teclado e mouse BLE funcionam em todos os apps;
- teclado virtual some com teclado BLE conectado e volta ao desconectar;
- mouse e toque funcionam juntos;
- `BLEMouseKey` compila e passa `check` sem mudanças;
- nenhum panic/stack overflow em 30 minutos de uso;
- reconexão e reboot cobertos pelo checklist;
- rollback documentado.

# Protocolos de Comunicação nos Apps FlowLAB-OS

## Visão geral

Este documento analisa os protocolos de comunicação usados pelos apps e bibliotecas do
ecossistema **FlowLAB-OS** (fork/rebrand do framework Tactility, ESP32-P4, placa Guition
JC8012P4A1C). A análise foi feita **exclusivamente sobre o código-fonte real** em
`FlowAPP_Hub/Apps` e `FlowAPP_Hub/Libraries`; nenhuma API nem nome de arquivo foi inventado.
O app-alvo **CelulaCarga** (`FlowAPP_Hub/Apps/CelulaCarga`) **não foi lido** — é citado apenas
como alvo das recomendações finais.

| App / Biblioteca | Protocolo / transporte | Stack / API usada |
|---|---|---|
| `EspNowBridge` | ESP-Hosted (SDIO) + OTA de firmware | `tactility/drivers/wifi.h`, `FirmwareOps` |
| `WebServer` (módulo `webserver-module`) | HTTP/1.x sobre TCP (STA ou AP) | `http/server.h`, `wifi_access_point_*` |
| `Maps` | HTTPS/TLS (tiles, elevação, Overpass) | `esp_http_client.h` |
| `SatelliteTracker` | HTTPS/TLS (CelesTrak TLE) | `http/download.h` (módulo) |
| `SerialConsole` | UART assíncrono (8N1, baud configurável) | `tactility/drivers/uart_controller.h` |
| `Rcc700` / `Xcc700` | **nenhum** (são compiladores C, não protocolo) | POSIX `open/read/write/lseek` |
| `GpsViewer` | NMEA 0183 (consumido já parseado) | `gps/gps.h` (minmea no SDK), reescrita NMEA própria |
| `M5UnitModules` / `M5UnitTest` | I2C (register-map + comandos) | `tactility/drivers/i2c_controller.h` |
| `MidiController` | MIDI via USB e BLE (e UART no `UnitMidi`) | `usb_midi_device.h`, `bluetooth_midi.h` |

**Padrões transversais recorrentes** (detalhados ao longo do texto):

1. **Thread/task de leitura em segundo plano** desacoplando o driver do loop de UI/LVGL
   (`SerialConsole`, `GpsViewer`, `Maps`, `EspNowBridge`).
2. **Fila FreeRTOS** (`xQueueCreate`/`xQueueSend`/`xQueueReceive`) como buffer entre produtor
   (task de leitura) e consumidor (task do app) — `GpsViewer`.
3. **Buffer circular simples** protegido por mutex para streams contínuos — `SerialConsole`.
4. **Marshal de UI via `lv_async_call`/`lvgl_try_lock`** quando a task de fundo precisa tocar
   widgets — `EspNowBridge`, `SerialConsole`.
5. **Timeout em todas as operações** (`pdMS_TO_TICKS(...)` nos controladores, `timeout_ms` no
   `esp_http_client`) e **retries com backoff** para reconexão — `Maps`, `SatelliteTracker`,
   `M5UnitModules`.
6. **Validação de identidade antes de confiar no barramento** (probe com leitura de registros de
   versão, nunca apenas ACK) — `M5UnitModules`.
7. **Escrita atômica em arquivo temporário + `rename`** para não corromper arquivos em falha —
   `WebServer`, `SatelliteTracker`, `Maps`.

---

## 1. ESP-NOW (EspNowBridge)

**Arquivos:** `FlowAPP_Hub/Apps/EspNowBridge/main/Source/EspNowBridge.cpp`,
`EspNowBridge.h`, `main.cpp`; binário do slave em
`FlowAPP_Hub/Apps/EspNowBridge/assets/espnow_bridge_slave_c6.bin`.

### O que o app realmente faz

O nome pode enganar: o app `EspNowBridge` **não envia nem recebe quadros ESP-NOW diretamente**.
Ele é um **atualizador de firmware (OTA)** do coprocessador **ESP32-C6**, que é quem executa a
ponte ESP-NOW. O ESP32-P4 (host) conversa com o C6 pelo transporte **ESP-Hosted sobre SDIO**,
através da interface genérica `FirmwareOps` do driver WiFi:

- `manifest.properties` confirma o alvo: `target.platforms=esp32p4`,
  `description=Firmware C6 para ESP-NOW`, e o app id `flowlab.espnowbridge`.
- O slave é embarcado como asset binário: `BUNDLED_FIRMWARE_ASSET_NAME = "espnow_bridge_slave_c6.bin"`
  (`EspNowBridge.cpp:577`).

O transporte RPC e a API de OTA são acessados indiretamente, sem chamar nada específico de
`esp_hosted`:

```cpp
// EspNowBridge.h:43
// All OTA/version-query calls go through this generic interface, not any esp_hosted-specific API directly.
const FirmwareOps* firmwareOps = nullptr;
```

Os métodos usados (visíveis em `EspNowBridge.cpp`) são: `wait_ready(ctx, timeout)`,
`get_info(ctx, &info)`, `begin(ctx, &req, &handle)`, `write(handle, buf, len)`,
`finish(handle)`, `activate(ctx)` e `abort(handle)`. O rádio WiFi é controlado com
`wifi_get_radio_state` / `wifi_set_radio_on` (o link exige o rádio ligado, não necessariamente
conectado a um AP — ver `isWifiRadioOn()`, `EspNowBridge.cpp:220`).

### Fluxo de OTA, pacing e tratamento de erro

O fluxo `performUpdate()` (`EspNowBridge.cpp:327`) é o ponto central e ilustra boas práticas de
transferência em bloco:

```cpp
// EspNowBridge.cpp:439-475 (resumo)
uint8_t chunk[CHUNK_SIZE];                 // CHUNK_SIZE = 1500
while (sent < firmwareSize) {
    size_t toRead = ...;                    // min(CHUNK_SIZE, restante)
    size_t actuallyRead = fread(chunk, 1, toRead, file);
    if (actuallyRead != toRead) { writeFailed = true; break; }
    if (ctx->firmwareOps->write(handle, chunk, actuallyRead) != ERROR_NONE) {
        writeFailed = true; break;
    }
    vTaskDelay(pdMS_TO_TICKS(5));           // pacing: evita saturar o SDIO
    sent += actuallyRead;
    int percent = (int)((sent * 100) / firmwareSize);
    if (percent != lastReportedPercent) {   // atualiza UI só a cada 1%
        dispatchToUi(ctx, workSetProgress, new int(percent), freeInt);
        lastReportedPercent = percent;
    }
}
```

Padrões notáveis:

- **Validação pré-transferência**: `parseImageHeader()` (`EspNowBridge.cpp:129`) confere o magic
  `ESP_IMAGE_HEADER_MAGIC` e rejeita imagem de chip errado (`chip_id != ESP_CHIP_ID_ESP32C6`)
  **antes** de gastar o link lento.
- **Leitor de tabela de partição** (`findAppPartitionInMergedBin`, linha 76) para aceitar também
  bin "merged/factory" (registros de 32 bytes little-endian, magic `0x50AA`, MD5 `0xEBEB`).
- **Timeout de transporte**: `TRANSPORT_WAIT_TIMEOUT_MS = 5000` no `wait_ready()`.
- **Task de fundo dedicada**: `startUpdateTask()` cria `xTaskCreate(updateTaskEntry,
  "espnow_bridge_ota", 8192, ..., tskIDLE_PRIORITY + 1, ...)`.
- **Sincronização de UI**: `dispatchToUi()` (`EspNowBridge.cpp:273`) usa `lvgl_try_lock(500)` +
  `lv_async_call(...)`, e **checa `liveInstance == ctx` e `ctx->isShown`** antes de tocar
  qualquer `lv_obj_t*` — protege contra janela fechada/buried durante a transferência.
- **Guarda RAII** `AutoScanPauseGuard` (`EspNowBridge.h:18`) pausa o auto-scan WiFi durante o OTA
  (`wifi_auto_scan_set_paused(true/false)`).
- **Término de vida**: `espNowBridgeTeardown()` zera `liveInstance` e espera `outstandingTasks`
  chegar a 0 via semáforo binário (`xSemaphoreTake(taskDoneSemaphore, 1000ms)`), antes de liberar
  o `Context` — evita *use-after-free* de task de fundo.

**Conclusão sobre ESP-NOW**: no escopo dos apps, o único contato com ESP-NOW é *indireto* (via o
firmware do C6). Não há, no código dos apps, enquadramento (*framing*) ou parsing de payload
ESP-NOW; isso fica no binário do slave.

---

## 2. Rede WiFi / HTTP / TCP / UDP

### 2.1 WebServer e o módulo `webserver-module` (HTTP sobre TCP)

**Arquivos:** `FlowAPP_Hub/Apps/WebServer/common/webserver.h`,
`.../webserver-module/main/Source/WebServer.cpp`, `Handlers.cpp`, `Settings.cpp`, `Util.cpp`,
`module.cpp`; app de UI em `.../webserver/main/Source/main.cpp`; painel em
`.../assets/dashboard.html`.

**Arquitetura**: o pacote tem duas partes — o **app** `webserver` (só UI de configuração) e o
**módulo** `webserver-module` (que roda o servidor como serviço do sistema). O app resolve os
símbolos do módulo em tempo de execução via `module_resolve_symbol_global_get` (ver
`webserver/main/Source/main.cpp:91-117`), exportados por
`module.cpp` (`webserver_settings_load/save`, `webserver_is_enabled`, `webserver_set_enabled`).

**Servidor HTTP**: `WebServer.cpp:106-112` cria um `HttpServerConfig` com `port`, `address =
"0.0.0.0"`, `stack_size = 8192` e uma tabela de rotas (um handler pode cobrir vários caminhos):

```cpp
// WebServer.cpp:94-104
static const HttpServerRequestHandler handlers[] = {
    { "/",          HTTP_METHOD_GET,  handleRoot,      nullptr },
    { "/filebrowser", HTTP_METHOD_GET, handleFileBrowser, nullptr },
    { "/fs/*",      HTTP_METHOD_GET,  handleFsGet,     nullptr },
    { "/fs/*",      HTTP_METHOD_POST, handleFsPost,    nullptr },
    { "/admin/*",   HTTP_METHOD_POST, handleAdminPost, nullptr },
    { "/api/*",     HTTP_METHOD_GET,  handleApiGet,    nullptr },
    { "/api/*",     HTTP_METHOD_POST, handleApiPost,   nullptr },
    { "/api/*",     HTTP_METHOD_PUT,  handleApiPut,    nullptr },
    { "/*",         HTTP_METHOD_GET,  handleAssets,    nullptr },
};
```

**Modos de rede** (`webserver.h:23`): `WEBSERVER_WIFI_MODE_STATION` (usa a conexão STA existente)
ou `WEBSERVER_WIFI_MODE_ACCESS_POINT` (a própria placa vira AP em `192.168.4.1`, via
`wifi_access_point_start` com `WifiAccessPointConfig` — `WebServer.cpp:53`).

**Autenticação HTTP Basic** (`Handlers.cpp:58-102`): lê o header `Authorization: Basic ...`,
decodifica base64 (`util::base64Decode`), separa `user:pass` e compara com
`util::secureCompare` (comparação em **tempo constante**, `Util.cpp:174-184`). Responde `401` com
`WWW-Authenticate: Basic realm="FlowLAB-OS"` se falhar.

**Framing / recepção e envio** (`Util.cpp`):

- *Upload*: grava em arquivo `.part` e só faz `rename()` ao final (`Handlers.cpp:246-266`), para
  não corromper o arquivo existente em falha. Limite `MAX_UPLOAD_SIZE = 10 MB`.
- *Download/streaming*: `sendFileChunked()` (`Util.cpp:346-359`) lê 512 bytes por vez e usa
  `http_server_request_send_chunk_start/chunk/chunk_end`.
- *Recebimento exato*: `receiveExact()` (`Util.cpp:396-406`) trata o fato de
  `http_server_request_receive()` poder retornar **menos** bytes que o pedido.
- *Multipart*: `getMultiPartBoundaryOrSendError()` extrai o `boundary=` do `Content-Type`;
  `receiveTextUntil()` lê até o terminador `"\r\n\r\n"` com limite `MAX_PREAMBLE_LENGTH = 8192`
  (evita crescimento ilimitado de buffer); `parseContentDisposition()` extrai `filename`.
- *Path traversal*: `normalizePath()` + `isAllowedBasePath()` (`Util.cpp:90-133`) restringem a
  `/data` e `/sdcard` e rejeitam `..`.

**Threads/estado**: o servidor roda nas threads internas do `http_server`; o estado é protegido
por dois mutexes (`settingsMutex`, `serverMutex` — `WebServer.cpp:20-30`). As configurações
persistem em `webserver.properties` (`Settings.cpp`), com geração de credenciais aleatórias via
`esp_random()` quando faltam (`settingsGenerateMissingCredentials`).

> Nota: não há UDP/TCP-socket "cru" (raw) nos apps; toda a rede TCP é feita via HTTP(S) sobre as
> APIs `http_server`/`esp_http_client`. Não encontrei nenhum uso de `lwip/sockets.h` direto.

### 2.2 Maps (HTTPS/TLS, `esp_http_client`)

**Arquivo central:** `FlowAPP_Hub/Apps/Maps/main/Source/app/Downloader.cpp` (+ `Downloader.h`,
`IoTask.cpp`, `RootCertificates.h`).

O Maps usa **`esp_http_client` diretamente** (não o módulo `http/download`). Principais pontos
levantados no código:

- **Transferências TLS/HTTPS** para: tiles do OpenFreeMap, elevação do AWS Terrain Tiles e o
  Overpass API. `esp_http_client_config_t config = {}; config.timeout_ms = HTTP_TIMEOUT_MS;`
  (`HTTP_TIMEOUT_MS = 15000`, linha 96).
- **Pool de conexões keep-alive** para amortizar o custo de handshake TLS (2–3,6 s de CPU):
  `takeClient`/`giveClient`/`dropClient`/`closeIdleClients` (`Downloader.cpp:238-308`).
  Comentário em `Downloader.h:32-33`: *"A TLS handshake costs 2-3.6s of CPU (...), so connections
  are pooled"*.
- **Uma transferência HTTPS por vez** por semáforo (`transferLock`) porque duas ao mesmo tempo
  esgotam a RAM interna dos buffers AES (`Downloader.cpp:215-217`).
- **Tasks de rede pinadas em core dedicado** com stack em PSRAM:
  `xTaskCreatePinnedToCoreWithCaps(..., Downloader::NETWORK_CORE, MALLOC_CAP_SPIRAM)`
  (`Downloader.cpp:76-81`), para não travar o loop de render.
- **HTTP ranges** para arquivos grandes de elevação: `esp_http_client_set_header(client, "Range",
  range)` (`Downloader.cpp:1933`).
- **gzip**: `esp_http_client_set_header(client, "Accept-Encoding", "gzip")`.
- **Retry/backoff**: falha de tile registra `HTTP %d` e tenta de novo (`connectionLoop`,
  `runDownload`); falhas de terreno esperam `TERRAIN_RETRY_MS`; a UI re-agenda em
  `RETRY_AFTER_MS` com `MAX_RETRIES` (`MapDownloads.cpp:243-259`).
- **Download incremental persistente**: progresso salvo em `meta.json` para continuar após
  reboot.
- **I/O de SD card em task separada** (`IoTask.cpp`): a única task que lê/escreve o cartão
  enquanto o mapa roda, com prioridades (`IoPriority::Visible`/`Prefetch`) e cancelamento por
  geração (`prefetchGeneration`).

### 2.3 SatelliteTracker (HTTPS via módulo `http/download`)

**Arquivos:** `FlowAPP_Hub/Apps/SatelliteTracker/main/Source/Downloads.cpp/h`, `main.cpp`,
`SatelliteTracker.cpp`.

Diferente do Maps, o SatelliteTracker usa o **módulo de download do SDK** em vez de
`esp_http_client`:

```cpp
// Downloads.cpp:11-12
constexpr const char* BASE_URL = "https://celestrak.org/NORAD/elements/gp.php";
constexpr const char* CERTIFICATE_FILE = "celestrak.pem";   // pinning de certificado
```

Fluxo (`Downloads.cpp:83-130`):

```cpp
HttpDownloadEvent event;
if (http_download_poll(&subscription, &event) != ERROR_NONE) return false;
http_download_unsubscribe(&subscription);
out.success = event.type == HTTP_DOWNLOAD_EVENT_SUCCESS && finishFile(current.target);
// ...
subscription = HttpDownloadSubscription {};
bool started = http_download_subscribe(&subscription, group) == ERROR_NONE;
if (started && http_download_start(current.url, certificate, partPath, &subscription) != ERROR_NONE) {
    http_download_unsubscribe(&subscription);
}
```

Padrões:

- **Download para `.part` + `rename`** (`finishFile`, linha 18-20): download falho não destrói a
  cópia anterior.
- **Certificado pinado** `assets/celestrak.pem` para validar o host do CelesTrak.
- **Fila sequencial** (`std::deque<DownloadJob> queue`, `enqueue`/`process`): downloads rodam um
  por vez na **task principal do app**, com o resultado entregue via `DownloadResult`.
- **Retry com backoff** (`SatelliteTracker.cpp:262`):
  `entry.retryAt = now + (downloadFailures < MISSING_ORBIT_QUICK_ATTEMPTS ?
  MISSING_ORBIT_RETRY_SECONDS : REFRESH_RETRY_SECONDS)`.
- Respeito à política de *rate-limit* do CelesTrak (não baixa dados com menos de 2 h — ver
  `SettingsView.cpp:187`).
- O app distingue falha de rede por código: `"Download failed (HTTP %d)"` vs
  `"Download failed: %s. Check Wi-Fi."` (`SatelliteTracker.cpp:658-660`).

---

## 3. UART / serial

### 3.1 SerialConsole (ConnectView / ConsoleView)

**Arquivos:** `FlowAPP_Hub/Apps/SerialConsole/main/Source/SerialConsole.cpp`,
`ConnectView.cpp`, `ConsoleView.cpp/h`.

É o exemplo mais limpo de **leitura serial em segundo plano com buffer circular** no repositório.

**Configuração** (`ConnectView.cpp:83-99`): enumera os dispositivos `UART_CONTROLLER_TYPE`,
aplica `UartConfig { baud, 8 data bits, no parity, 1 stop bit }` via `uart_controller_set_config`
e abre com `uart_controller_open`. Baud padrão 115200, persistido em `serial_console.properties`.

**Duas threads dedicadas** (`ConsoleView.cpp:158-233`):

```cpp
state->uartThread = std::make_unique<tt::Thread>("SerConsUart", 4096,
    [app] { return uartThreadMain(app); });
state->uartThread->setPriority(tt::Thread::Priority::High);   // leitura
state->viewThread  = std::make_unique<tt::Thread>("SerConsView", 4096,
    [app] { return viewThreadMain(app); });
state->viewThread->setPriority(tt::Thread::Priority::Higher); // refresh de UI
```

**Buffer circular** (`ConsoleView.h:13-14`, `ConsoleView.cpp:84-106`):

```cpp
constexpr size_t receiveBufferSize = 512;
constexpr size_t renderBufferSize = receiveBufferSize + 2; // +1 '\n' +1 NUL

int32_t uartThreadMain(Context* app) {
    while (!isUartThreadInterrupted(state)) {
        uint8_t byte;
        error_t err = uart_controller_read_byte(state->uartDev, &byte, tt::kernel::millisToTicks(50));
        if (isUartThreadInterrupted(state)) break;
        if (err == ERROR_NONE) {
            state->mutex.lock();
            state->receiveBuffer[state->receiveBufferPosition++] = byte;
            if (state->receiveBufferPosition == receiveBufferSize)
                state->receiveBufferPosition = 0;   // wrap-around
            state->mutex.unlock();
        }
    }
    return 0;
}
```

- **Leitura byte-a-byte** com timeout de 50 ms por byte (o loop também serve para checar o flag de
  interrupção).
- A thread de **view** copia o buffer circular para um `renderBuffer` contíguo (reordenando a
  partir da posição de wrap, `ConsoleView.cpp:49-58`), sob o mesmo mutex, e só então atualiza o
  `lv_textarea` (a cada ~500 ms, com `lvgl_try_lock`).
- **Envio** (`onSendClicked`, `ConsoleView.cpp:108-131`): `uart_controller_write_bytes(...,
  millisToTicks(100))`, com terminador configurável `\n` ou `\r\n`.
- **Parada** (`stopLogic`/`stopViews`/`stopUart`, `ConsoleView.cpp:235-281`): seta
  `uartThreadInterrupted = true`, move o `unique_ptr` para fora, `join()` na thread, e fecha a
  UART — ordem cuidadosa para não usar memória já liberada.

### 3.2 Rcc700 e Xcc700 — descoberta importante: **não são protocolos de comunicação**

A tarefa pediu para "ler o código para descobrir o protocolo exato". A leitura mostra que **esses
dois apps não implementam nenhum protocolo serial**:

- `rcc700.c` é um **mini-compilador C self-hosted para RISC-V (RV32)**: `FlowAPP_Hub/Apps/Rcc700/main/Source/rcc700.c:1-3`
  diz *"A self-hosting mini C compiler for RISC-V / RV32. Tested on ESP32-P4 with ESP-IDF 5.5
  elf_loader."* Ele faz lexer → parser → emissor RV32I → **gravador de ELF** (`write_elf()`).
- `xcc700.c` é o equivalente para **Xtensa**: `FlowAPP_Hub/Apps/Xcc700/main/Source/xcc700.c:1`
  (*"A mini C compiler for esp32 / Xtensa"*).
- Ambos são executados **pelo Terminal** (não por uma porta serial própria) e apenas usam I/O de
  arquivos POSIX (`open/read/write/lseek/close`), com shims em `tactility.c` que traduzem as
  flags `O_CREAT`/`O_TRUNC` hardcoded (Newlib no rcc700, Linux no xcc700) para as flags da
  plataforma (`Rcc700/main/Source/tactility.c:16-25`).
- Os `CMakeLists.txt` renomeiam `main`→`rcc700_main` e `open`→`rcc700_open` via
  `-Dmain=...`/`-Dopen=...` para manter o fonte upstream intacto.

**Protocolo exato**: nenhum. O único "framing" relevante é o formato **ELF** que eles emitem
(`e_machine=EM_RISCV`/`EM_XTENSA`, `PT_LOAD`, seções `.text/.rodata/.rela.dyn/.symtab`), que é
carregado pelo `elf_loader` do ESP-IDF — não é um protocolo de comunicação de dados.

---

## 4. GPS NMEA (GpsViewer)

**Arquivos:** `FlowAPP_Hub/Apps/GpsViewer/main/Source/core/{NmeaWriter,GnssModel,GnssTypes,
SatelliteDb,Format}.cpp`, `.../app/{Sources,Recorder}.cpp`, `.../app/Main.cpp`.

### Onde acontece o parsing

O parsing de NMEA **não é feito pelo app**: ele consome sentenças **já parseadas** pelo driver de
GPS do SDK. O app subscreve `gps_event_subscribe(found, &subscription)` e recebe um `GpsEvent`
com campos `minmea_sentence_rmc/gga/gsv/gsa` (a biblioteca **minmea** é o parser do SDK — o app
inclui `<minmea.h>` em `GnssTypes.h:4`). O README (`GpsViewer/README.md:12-13`) confirma que o
app depende de `GpsEvent` com o *talker ID* (PR do Tactility).

Conversão de `GpsEvent` → `GnssEvent` do app em `Sources.cpp:33-56` (RMC/GGA/GSV/GSA; outras
sentenças são descartadas).

### Geração de sentenças NMEA (checksum próprio)

O app **re-serializa** eventos em NMEA 0183 para gravar o log. `NmeaWriter.cpp:166-202`
(`formatNmeaLine`) monta `$<talker><type>,...` e calcula o **checksum XOR** dos bytes entre `$`
e `*`:

```cpp
// NmeaWriter.cpp:192-196
unsigned checksum = 0;
for (size_t i = 1; i < o.len; i++) {
    checksum ^= static_cast<unsigned char>(out[i]);
}
put(o, "*%02X\r\n", checksum);
```

Campos numéricos são representados como `minmea_float { int value; int scale; }`
(`putFloat`, `NmeaWriter.cpp:36-60`); hemisfério carrega o sinal nas coordenadas (`putCoord`);
tempo/date vêm de `minmea_time`/`minmea_date`.

### Consumo e modelo

- **Reader task + fila FreeRTOS** (`Sources.cpp`):
  `xQueueCreate(QUEUE_LENGTH=48, sizeof(QueuedEvent))`; a task `gpsviewer_rx` (stack 3072,
  prioridade 6, acima da thread do driver) faz `gps_event_await(...)` e `xQueueSend(queue,
  &queued, 0)` — fila cheia **descarta o evento** (o próximo epoch repete o dado).
- **Task do app drena a fila** em `poll()` (`Sources.cpp:192-216`) com `xQueueReceive` (timeout
  `POLL_MS = 50`) e alimenta `GnssModel::onEvent(...)` + `Recorder::write(...)`.
- **Reconexão**: `tryConnect()` (`Sources.cpp:74-115`) re-tenta `CONNECT_INTERVAL_MS = 250` se
  não há receptor/`location` desligado; `GPS_EVENT_UNSUBSCRIBED` marca `lost = true` e volta a
  tentar.
- **Expiração de dados** (`GnssModel.cpp` e `SatelliteDb.cpp`): fix é considerado válido só se
  `FIX_TIMEOUT_MS = 5000`; satélites expiram com `EXPIRY_MS = 10000` e flags `used` com
  `USED_EXPIRY_MS = 3000` (`SatelliteDb.h:32-33`). GSV de um mesmo epoch são fundidos em janela de
  `SAME_EPOCH_MS = 500`.
- **Gravação** (`Recorder.cpp`): buffer de 4096 bytes, flush a cada `FLUSH_INTERVAL_MS = 2000`
  com `fsync()` (para FAT persistir tamanho/dados em caso de queda de energia).

---

## 5. I2C (M5UnitModules e M5UnitTest)

**Arquivos:** `FlowAPP_Hub/Libraries/M5UnitModules/{Include,Source}/UnitCommon.h`,
`Unit8Encoder.*`, `UnitPaHub.*`, `UnitLcd.*`, `UnitRfid2.*`, `UnitMidi.*`; app de teste em
`FlowAPP_Hub/Apps/M5UnitTest/main/Source/TestUnit8Encoder.cpp` e
`TestUnitPaHub.cpp`/`TestUnitRfid2.cpp`.

### Protocolo I2C compartilhado (`UnitCommon.h`)

O detalhe central (bem documentado no próprio código) é o **padrão STOP + delay** exigido pelos
M5 Units com STM32 interno:

```
Pattern: write(reg) → STOP → vTaskDelay(3ms) → read(data)
```

```cpp
// UnitCommon.h:180-188
inline bool unitReadReg(Device* dev, uint8_t addr, uint8_t reg,
                        uint8_t* buf, uint16_t len) {
    if (len > 0 && buf == nullptr) return false;
    if (!unitWriteRegPtr(dev, addr, reg)) return false;
    vTaskDelay(pdMS_TO_TICKS(UNIT_STM32_READ_DELAY_MS));   // 3 ms
    return i2c_controller_read(dev, addr, buf, len,
                               pdMS_TO_TICKS(UNIT_I2C_TIMEOUT_MS)) == ERROR_NONE;
}
```

Constantes (`UnitCommon.h:19-35`): `UNIT_I2C_TIMEOUT_MS = 20`,
`UNIT_I2C_PROBE_TIMEOUT_MS = 10`, `UNIT_MAX_WRITE_PAYLOAD = 32`,
`UNIT_I2C_PROBE_ATTEMPTS = 5`, `UNIT_I2C_PROBE_RETRY_DELAY_MS = 2`.

**Probing robusto** (`unitProbeOnce`, `UnitCommon.h:74-148`): **não** usa
`i2c_controller_has_device_at_address` (no ESP-IDF 6.1 o `i2c_master_probe` pode dar falso ACK
atrás do PaHub). Em vez disso lê **registros de identidade**: versão `0xFE` (1..15) para
8Encoder/Scroll/ByteButton/Joystick2; ID de 4 bytes `0x04 → 0x77 0x89` para o LCD; versão `0xF1`
para CardKB2; `VersionReg 0x37` (`0x15`/`0x88`/`0x90`/`0x91`/`0x92`/`0x12`) para RFID2. Um probe
bem-sucedido é ainda **confirmado por leitura real em `begin()`**.

### Exemplos de registro de dispositivos

- **Unit8Encoder** (addr `0x41`, `Unit8Encoder.h:1-30`): mapa de registradores com contadores
  absolutos int32 (`0x00/0x10`), incrementos que zeram após leitura (`0x20/0x30`), botões
  (`0x50+i`), chave (`0x60`), LEDs RGB (`0x70+i*3`). `readAll()` (`Unit8Encoder.cpp:85-106`) lê 4
  bytes por encoder e divide por 4 (pulsos por detent), depois 8 botões. `begin()` valida
  identidade (versão + registrador de endereço `0xFF`) e faz **retry** nas escritas de init.
- **UnitPaHub** (addr `0x70`, PCA9548AP, `UnitPaHub.h:1-18`): mux de 6 canais; `select(ch)`
  escreve `1<<ch`, **pula escrita se o canal já está selecionado** (reescrever o mesmo mask
  derruba o barramento), retry 3×, `vTaskDelay(3ms)` para o barramento downstream estabilizar, e
  readback apenas diagnóstico (um STM32 pode segurar SCL e bloquear o readback — ver
  `UnitPaHub.cpp:35-73`).
- **UnitRfid2** (addr `0x28`, WS1850S/MFRC522): protocolo ISO/IEC 14443 Type A por registradores
  (CommandReg `0x01`, FIFO `0x09`, BitFraming `0x0D`, CRC `0x21/0x22`). `readCard()` roda
  anticolisão/SELECT, `transceive()` faz TX/RX no FIFO com timeout, `transceiveCRC()` adiciona e
  verifica CRC. Ver `UnitRfid2.h:186-291`.
- **UnitLcd** (addr `0x3E`, ESP32-PICO interno): **exceção** — protocolo de comandos
  (buffer de comandos), sem o padrão STOP+delay e sem register map; ver `UnitLcd.h:5-32`.
- **UnitMidi** (SAM2695): não é I2C, é **UART MIDI a 31250 bps 8N1** (ver seção 6).

### Padrão de polling (M5UnitTest)

`TestUnit8Encoder.cpp:50-54` usa **`lv_timer` de 50 ms** no task LVGL para chamar `update()`, que
seleciona o canal do PaHub (se presente), chama `enc_.readAll(...)` e `flushLeds(...)`. O timer é
destruído em `testUnit8EncoderStop` (linha 187), que também desliga LEDs e deseleciona o mux.

---

## 6. MIDI via USB (MidiController) — e MIDI UART (UnitMidi)

**Arquivos:** `FlowAPP_Hub/Apps/MidiController/main/Source/MidiController.cpp/h`; biblioteca
`FlowAPP_Hub/Libraries/M5UnitModules/{Include,Source}/UnitMidi.h/cpp`.

### Transportes do MidiController

O app suporta **dois transportes**, selecionáveis em `MidiTransport { BLE = 0, USB = 1 }`
(`MidiController.h:22-25`), e `sendMidi()` despacha para o ativo:

```cpp
// MidiController.cpp:318-333 (resumo)
void MidiController::sendMidi(uint8_t cmd, uint8_t d1, uint8_t d2) {
    uint8_t msg[3] = { cmd, d1, d2 };
    if (bleRunning_) {
        Device* dev = bluetooth_midi_get();
        if (dev) { bluetooth_midi_send(dev, msg, 3); device_put(dev); }
    } else if (usbRunning_) {
        Device* dev = usb_midi_device_get();
        if (dev) { usb_midi_device_send(dev, msg, 3); device_put(dev); }
    }
}
```

- **USB MIDI** (`MidiController.cpp:135-164`): `usb_midi_device_get()` →
  `usb_midi_device_set_name(dev, "Tactility MIDI")` → `usb_midi_device_start(dev)`; parada com
  `usb_midi_device_stop`. Cabeçalhos: `tactility/drivers/usb_midi_device.h` (ver include em
  `MidiController.h:9`). O comentário `"slot busy?"` indica que só uma classe pode segurar o slot
  USB de cada vez.
- **BLE MIDI** (`MidiController.cpp:92-133`): `bluetooth_midi_get/start/stop/send`, com
  gerenciamento do rádio BT via `bluetooth_event_subscribe/poll` e `bluetooth_set_radio_enabled`
  (padrão "MediaKeys": liga o rádio se estava desligado e devolve ao estado anterior ao sair).
- **Estado cross-task**: `bleRunning_`/`usbRunning_` são `std::atomic<bool>`; a *task LVGL* pede a
  mudança (`transportRequest_`), a *task do app* a aplica (`applyTransport()`), porque start/stop
  de transporte fazem I/O de flash/NVS que a task LVGL (stack em PSRAM) não pode fazer
  (`MidiController.cpp:228-248`).

### Mensagens MIDI

Bytes são sempre **3 bytes** (`status | channel`, `data1`, `data2`). Limpeza ao parar/trocar de
modo usa `CC 123 = All Notes Off` (`sendMidi(0xB0, 123, 0)`) em vez de 128 note-offs
(`MidiController.cpp:125`).

### UnitMidi — MIDI sobre UART (SAM2695)

Diferente do app acima, o `UnitMidi` da biblioteca envia MIDI por **UART a 31250 bps 8N1** para o
chip SAM2695:

```cpp
// UnitMidi.cpp:11-31
bool UnitMidi::begin(Device* dev) {
    UartConfig cfg = { BAUD /*31250*/, UART_CONTROLLER_DATA_8_BITS,
                       UART_CONTROLLER_PARITY_DISABLE, UART_CONTROLLER_STOP_BITS_1 };
    if (uart_controller_set_config(dev, &cfg) != ERROR_NONE) return false;
    if (uart_controller_open(dev) != ERROR_NONE) return false;
    ...
    vTaskDelay(pdMS_TO_TICKS(100));   // power-up do SAM2695
    reset();                          // 0xFF
    return true;
}
```

`noteOn/noteOff/programChange/controlChange/pitchBend` montam os bytes MIDI 1.0 (por ex.
`noteOn → {0x90|ch, note&0x7F, vel&0x7F}`) e chamam `send()` →
`uart_controller_write_bytes(..., pdMS_TO_TICKS(20))` (`UnitMidi.cpp:45-93`).

---

## Padrões transversais de parsing, framing, threads, erro/timeout e reconexão

| Padrão | Onde está | Detalhe |
|---|---|---|
| **Framing por delimitador + checksum** | `NmeaWriter.cpp` | `$...*XX\r\n`; checksum XOR byte a byte |
| **Framing por comprimento exato** | `Util.cpp` (receiveExact), `EspNowBridge.cpp` | recebe/grava exatamente N bytes; uploads gravam `.part` + `rename` |
| **Multipart MIME** | `Util.cpp` (getMultiPartBoundary, receiveTextUntil, parseContentDisposition) | boundary do Content-Type; limite de preamble 8192 |
| **Buffer circular** | `SerialConsole` (ConsoleView) | `receiveBuffer[512]` + wrap com mutex |
| **Fila FreeRTOS produtor→consumidor** | `GpsViewer` (Sources.cpp) | `xQueue` de 48; descarta em overflow |
| **Thread de leitura dedicada** | SerialConsole (`tt::Thread`), GpsViewer (`xTaskCreate`), Maps (`xTaskCreatePinnedToCoreWithCaps`), EspNowBridge (`xTaskCreate`) | desacopla driver do loop LVGL |
| **Marshal de UI de outra task** | EspNowBridge `dispatchToUi`, SerialConsole `updateViews` | `lvgl_try_lock` + `lv_async_call` + checagem `isShown`/`liveInstance` |
| **Timeout por operação** | todos os controladores I2C/UART (`pdMS_TO_TICKS`), `esp_http_client` (`timeout_ms`) | evita travar o barramento/thread |
| **Retry com backoff** | Maps (tile/terrain), SatelliteTracker (retryAt), M5UnitModules (probe/init) | re-tentativa espaçada, com teto de tentativas |
| **Validação de identidade do dispositivo** | `UnitCommon.h` unitProbe, `Unit8Encoder::begin` | lê registros de versão/ID, não confia em ACK |
| **Escrita atômica** | WebServer (`*.part`), SatelliteTracker (`*.part`), Maps (`writeFile` temporário) | `rename()` só após sucesso |
| **Pooling/reuso de conexão** | Maps Downloader | keep-alive + semáforo de 1 transferência TLS |
| **Reconexão** | GpsViewer `tryConnect` (250 ms), Maps retry, WebServer AP | re-tenta periodicamente com estado explícito |

---

## Recomendações para o app CelulaCarga

Com base nos padrões reais do repositório, estas são as recomendações concretas para o app
**CelulaCarga** (leitura de célula de carga).

1. **Use HX711 via GPIO bit-bang (clock + data), seguindo o padrão de "thread dedicada + fila" do
   GpsViewer.** O HX711 é um ADC de 24 bits com interface serial síncrona de 2 fios (PD_SCK e
   DOUT) que **não é I2C nem SPI padrão** — precisa de *bit-bang* de clock. Espelhe a arquitetura
   de `GpsViewer/main/Source/app/Sources.cpp`: uma task (`xTaskCreate`, prioridade alta, stack
   pequena ~3072) faz a leitura e envia amostras por `xQueueCreate`/`xQueueSend`; a task do app
   drena com `xQueueReceive` em um loop com timeout curto (padrão `POLL_MS` de `Main.cpp:27`).
   Isso mantém o bit-bang com timing estável, longe do jitter do loop LVGL.

2. **Colete leituras por "rajada" e use mediana/média móvel, como o GpsViewer acumula
   `speedSum/speedSamples`.** O HX711 usa ganho e taxa configuráveis; ler N amostras (ex. 8–16)
   por ciclo e descartar *outliers*/spikes antes de publicar suaviza o valor sem bloquear a UI.
   Aplique o mesmo princípio de **expiração de dado** do `GnssModel` (`FIX_TIMEOUT_MS`): se não
   houver conversão concluída em X ms, marque a leitura como "sem dado" (ex. `NAN`, como o app faz
   com `toFloatOrNan`).

3. **Detecção de "data ready" com timeout, no estilo das operações I2C/UART do repositório.**
   O HX711 sinaliza prontidão baixando DOUT; o código deve **aguardar DOUT com timeout**
   (por ex. `pdMS_TO_TICKS(...)` ou um loop de polling com `esp_timer`/`get_millis()`), e **nunca
   bloquear indefinidamente** — o mesmo princípio de `UNIT_I2C_TIMEOUT_MS` e de
   `firmwareOps->wait_ready(ctx, TRANSPORT_WAIT_TIMEOUT_MS)` no `EspNowBridge`. Em timeout,
   reporte estado "sem leitura" em vez de travar.

4. **Isolar a calibração/tara e a conversão de unidades do loop de leitura, e persistir em
   preferências como os demais apps.** Guarde *offset* (tara) e *fator de escala* (gramas por
   contagem de 24 bits) em um arquivo de preferências (`preferences_open/put/opt_int32`, como
   `ConnectView.cpp:196-204` e `MidiController::loadSettings`), recarregando na inicialização.
   A leitura bruta é do tipo `int32_t` com sinal (complemento de 2 de 24 bits); aplique a fórmula
   `massa = (raw - offset) * scale` na task do app, nunca na task de bit-bang.

5. **Se optar por ADC externo I2C/SPI (ex. ADS1232/ADS1262, HX711 em breakout, ou INA/ADS1115),
   reutilize o padrão I2C de `M5UnitModules`.** Para I2C: use `i2c_controller_read/write` com
   timeout e o mesmo estilo `unitReadReg` (escrever ponteiro de registrador → ler dados), com
   retries e **validação de identidade** (ler um registrador de ID/versão do ADC antes de confiar
   nele, como `unitProbeOnce`). Para SPI, siga a disciplina do `EspNowBridge`/`Maps`: operação em
   bloco com timeout e sem transferências em *busy-wait* no loop de UI. A escolha I2C/SPI só é
   vantajosa se a placa já expuser um desses barramentos para o pino da célula; senão, o bit-bang
   de GPIO (recomendação 1) é o caminho mais simples e já suportado pelo `gpio_controller`
   (`FlowAPP_Hub/Apps/GPIO/main/Source/Gpio.cpp` mostra o padrão de leitura de pino por timer).

6. **Integre ao loop do app sem tocar widgets a partir da task de leitura.** Reproduza o padrão
   de `EspNowBridge::dispatchToUi` / `SerialConsole::updateViews`: a task de fundo **nunca chama
   LVGL diretamente**; ela sinaliza (fila/evento/flag) e a task do app atualiza o label de peso
   sob `lvgl_try_lock`, checando se a janela ainda está visível (`window_manager_get_state(...) ==
   WINDOW_STATE_GRANTED`, como `ConsoleView.cpp:43`). Para atualização periódica leve (ex. 10 Hz),
   um `lv_timer` na task LVGL que apenas lê o último valor publicado (via `std::atomic`/mutex) é o
   equivalente do `TestUnit8Encoder.cpp:50` e do `Gpio.cpp` (sampling com `INTERVALS_MS`).

---

*Análise baseada exclusivamente nos arquivos-fonte reais de `FlowAPP_Hub/Apps` e
`FlowAPP_Hub/Libraries`. O diretório `FlowAPP_Hub/Apps/CelulaCarga` não foi inspecionado.*

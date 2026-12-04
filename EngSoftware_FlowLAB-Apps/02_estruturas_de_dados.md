# Estruturas de dados nos apps do FlowLAB-OS

> Análise das estruturas de dados usadas nos apps do ecossistema **FlowLAB-OS** (fork/rebrand do framework Tactility, rodando em ESP32-P4 na placa Guition JC8012P4A1C). Baseada exclusivamente no código-fonte real de `FlowAPP_Hub/Apps` e `FlowAPP_Hub/Libraries`. O app-alvo **CelulaCarga** foi citado apenas pelo nome (não analisado), conforme regra da tarefa.

## Visão geral

Os apps do FlowLAB-OS convivem com **dois estilos de código**:

1. **Apps C++ modernos** (`Calculator`, `GpsViewer`, `Calendar`, `MidiController`, `TodoList`, `Diceware`): usam `enum class`, `std::string`, contêineres da STL, `std::atomic`, `std::mutex`, RAII e namespaces.
2. **Apps com "núcleo de jogo" em C puro** (`Snake`, `TwoEleven`): o estado do jogo fica em arquivos `.c`/`.h` com `extern "C"`, `typedef struct`, `typedef enum` e alocação via `lv_malloc`/`lv_free` (ex.: `SnakeLogic.c`, `TwoElevenLogic.c`), enquanto a "casca" C++ (`Snake.h`/`.cpp`) cuida de UI e persistência.

Um padrão transversal muito forte é o **struct de contexto por instância de app**, criado no `main()` e passado como `void* userData` para as funções de criação de widgets (`window_manager_create`). Dentro dele ficam o `appInstanceId`, os ponteiros de widgets LVGL, o estado de domínio e os primitivos de sincronização com as tarefas FreeRTOS.

Alguns pontos comuns a todos:

- **Memória escassa e fragmentação evitada**: arrays de tamanho fixo (`SatelliteDb`, `CalendarEvent`, `MidiController` inner structs) são preferidos a alocações dinâmicas quando o tamanho máximo é conhecido.
- **Modelo/UI separados**: o estado de domínio nunca fica dentro de widgets LVGL; os widgets só refletem uma cópia.
- **Concorrência explícita**: `std::atomic` para flags simples entre tarefas, `SemaphoreHandle_t`/`std::mutex` para blocos maiores, sempre com comentário dizendo qual tarefa escreve e qual lê.

---

## 1. Structs de contexto de app

### 1.1 Calculator — contexto mínimo com buffers de texto

`FlowAPP_Hub/Apps/Calculator/main/Source/Calculator.h`

```cpp
struct Context {
    uint32_t appInstanceId;

    lv_obj_t* displayLabel = nullptr;
    lv_obj_t* historyLabel = nullptr;
    lv_obj_t* resultLabel = nullptr;
    char formulaBuffer[128] = {0}; // Stores the full input expression
    bool newInput = true;
    bool showingResult = false;    // the input is the last result, untouched
    char lastResult[32] = {0};     // Last computed result, empty if none available
    bool hasLastResult = false;
    // The last calculation and its result, as shown above the input
    std::string history;
    std::string historyResult;
};
```

Padrão notável: **misto de `char[]` fixo e `std::string`** dentro do mesmo contexto — o buffer de entrada é fixo (tamanho conhecido e limitado pela UI), enquanto o "histórico" exibido usa `std::string` por ser derivado e de tamanho variável. O contexto é instanciado no stack do `main()` (`Calculator/main/Source/main.cpp:20` — `Context ctx {};`) e passado para `calculatorCreateWidgets`.

### 1.2 GpsViewer — contexto grande com mutex e atomics

`FlowAPP_Hub/Apps/GpsViewer/main/Source/app/AppContext.h`

```cpp
struct AppContext {
    AppInstanceId appInstanceId = 0;
    char dataDirectory[PATH_LENGTH] = "";

    // Guards everything up to the end of this block, between the app task and the LVGL thread
    SemaphoreHandle_t mutex = nullptr;
    GnssModel model;
    Settings settings;
    SourceStatus status = SourceStatus::NoReceiver;
    uint32_t session = 0;               // Counts receiver connections
    char receiverName[32] = "";
    bool recording = false;
    char recordingName[40] = "";
    uint32_t recordedLines = 0;

    std::atomic<uint32_t> requests {0};        // REQUEST_* bits, set by UI, taken by app task
    std::atomic<uint32_t> recordingToggles {0};

    lv_obj_t* ui = nullptr; // LVGL thread only
};
```

Destaques:

- **RAII de lock** (`ContextLock`), um guard que faz `xSemaphoreTake/Give` no construtor/destrutor, copiável desabilitado:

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

- **Fila de comandos por bits** (`enum Request : uint32_t { REQUEST_SAVE_SETTINGS = 1U << 0, REQUEST_RESET_SPEED = 1U << 1, ... }`), consumida no loop da app task em `app/Main.cpp` com `context.requests.exchange(0)`.
- O contexto é alocado no **heap externo** porque é grande: `auto* context = tt::newObject<AppContext>();` (`app/Main.cpp:152`), com comentário "The app state is large, so it goes to external memory".

### 1.3 Calendar — contexto com mutex C++ e vetores

`FlowAPP_Hub/Apps/Calendar/main/Source/CalendarApp.h`

```cpp
struct CalendarContext {
    AppInstanceId appInstanceId = 0;
    WindowId window = 0;
    TaskEventGroup* eventGroup = nullptr;
    uint32_t requestBit = 0;
    std::atomic<uint32_t> requests {0};
    std::atomic<uint32_t> settingsGeneration {0};

    std::mutex settingsMutex;
    char calendarUrl[256] {};
    char username[96] {};
    char password[96] {};
    char cacheIdentity[17] {};
    char status[256] = tr_noop("Configure a CalDAV calendar to get started.");
    std::vector<CalendarEvent> events;
    std::vector<CalendarEvent> upcomingEvents;
    // ... dezenas de ponteiros lv_obj_t* e flags de UI
    CalendarDate selectedDate {};
    MonthGrid monthGrid {};
};
```

Aqui o padrão `char[]` domina (URL, credenciais, status), enquanto as listas de eventos usam `std::vector<CalendarEvent>`. O campo `status[256]` é inicializado com `tr_noop(...)` — uma constante de tradução "marcada" mas não traduzida ainda.

### 1.4 Jogos Snake/TwoEleven — contexto com diálogo atômico

`FlowAPP_Hub/Apps/Snake/main/Source/Snake.h` (idêntico em `TwoEleven.h`):

```cpp
struct Context {
    AppInstanceId appInstanceId = 0;
    WindowId window = 0;

    lv_obj_t* scoreLabel = nullptr;   // invalidated on rebuild
    lv_obj_t* toolbar = nullptr;
    // ...
    bool highScoresLoaded = false;
    int32_t currentDifficulty = -1;   // -1 = none

    int32_t highScoreEasy = 0;        // loaded from preferences
    int32_t highScoreMedium = 0;
    int32_t highScoreHard = 0;
    int32_t highScoreHell = 0;

    TaskEventGroup* eventGroup = nullptr;
    uint32_t dialogBit = 0;
    std::atomic<GameDialog> dialog { GameDialog::None };
    std::atomic<int32_t> dialogResult { 0 };
};
```

O resultado do diálogo é publicado via `std::atomic<GameDialog>`/`std::atomic<int32_t>` para a app task acordar no `dialogBit` — um padrão de "produtor/consumidor de um único slot" sem mutex.

### 1.5 TodoList — contexto com fila de ações

`FlowAPP_Hub/Apps/TodoList/main/Source/TodoList.h`

```cpp
struct Action {
    ActionType type;
    uint32_t value = 0; // a task id, tab index or dialog button
    std::string text;
};

struct Context {
    AppInstanceId appInstanceId = 0;
    TodoStore store;
    bool storageFailed = false;
    std::vector<std::string> groups;
    size_t group = 0;
    std::vector<Task> tasks;       // of the selected group
    // ...
    std::vector<Action> actions;   // queued by widgets, run on the app task
    TaskEventGroup* eventGroup = nullptr;
    uint32_t actionBit = 0;
    // ... lv_obj_t* pointers
};
```

Em vez de bits (GpsViewer) ou um único slot (Snake), o TodoList usa um **`std::vector<Action>`** como fila de comandos, mais adequado quando a ordem e o conteúdo dos comandos importam.

### 1.6 Diceware — contexto com thread própria

`FlowAPP_Hub/Apps/Diceware/main/Source/Diceware.h`

```cpp
struct Context {
    uint32_t appInstanceId;
    uint32_t wordCount = DEFAULT_WORDS;
    std::vector<std::string> words;
    bool failed = false; // the word list couldn't be read
    lv_obj_t* phraseLabel = nullptr;
    lv_obj_t* meter[METER_SEGMENTS] = {};
    lv_obj_t* strengthLabel = nullptr;
    lv_obj_t* countLabel = nullptr;
    std::unique_ptr<tt::Thread> jobThread = nullptr;
    std::atomic<bool> busy { false };
};
```

A leitura da wordlist (I/O) roda numa thread separada (`jobThread`), e `std::atomic<bool> busy` evita corridas entre a thread e a UI.

### 1.7 MidiController — classe (não struct) com inner structs por modo

`FlowAPP_Hub/Apps/MidiController/main/Source/MidiController.h` agrupa todo o estado em uma classe com **structs aninhados por modo de UI** (`KeysState`, `BeatsState`, `ArpState`, `GridState`, `LfoState`, `ZenState`, `DropState`, `RngState`, `RagaState`, `DimensionsState`, `Baby8State`, `Tb3poState`, `EuclidState`). Exemplo:

```cpp
struct KeysState {
    int octave = 4, scale = 0, key = 0;
    int lastNote[LVGL_POINTER_MAX_SLOTS] = { -1, -1, -1, -1, -1 };
    static_assert(LVGL_POINTER_MAX_SLOTS == 5, "update the lastNote initializer above to match");
    lv_obj_t* pianoArea = nullptr;
    lv_obj_t* whiteKey[7] = {};
    lv_obj_t* blackKey[5] = {};
    // ...
} keys_;
```

O comentário sobre `lastNote` é exemplar: o `-1` é um **sentinela** ("nenhuma nota pressionada no slot"), e um `static_assert` garante que a inicialização literal acompanhe a macro do LVGL. Isso contrasta com inicializar com `= {}` (que daria nota `0`, uma nota real tocável).

---

## 2. Modelos de domínio

### 2.1 GpsViewer (`core/`)

O app separa claramente: **tipos** (`GnssTypes.h`), **modelo** (`GnssModel`), **snapshot** para UI, **banco de satélites** (`SatelliteDb`), **configuração** (`Settings`), **cálculo puro** (`SunTimes`).

#### GnssTypes.h — enum class + union

`FlowAPP_Hub/Apps/GpsViewer/main/Source/core/GnssTypes.h`

```cpp
enum class GnssSystem : uint8_t { Unknown, Gps, Glonass, Galileo, Beidou, Qzss, Sbas, Navic, };
constexpr int GNSS_SYSTEM_COUNT = 8;

enum class GnssEventType : uint8_t { Rmc, Gga, Gsv, Gsa, };

struct GnssEvent {
    GnssEventType type;
    char talker[3];
    union {
        minmea_sentence_rmc rmc;
        minmea_sentence_gga gga;
        minmea_sentence_gsv gsv;
        minmea_sentence_gsa gsa;
    } data;
};
```

A **union sobre structs do minmea** é o padrão para "uma das N mensagens", evitando quatro ponteiros. Os enums declaram explicitamente o tipo subjacente `uint8_t` para controlar o tamanho.

#### GnssModel.h — modelo com estado + snapshot

`FlowAPP_Hub/Apps/GpsViewer/main/Source/core/GnssModel.h`

```cpp
struct GnssSnapshot {
    FixType fix;
    int satellitesUsed;
    int satellitesInView;
    float pdop, hdop, vdop;      // NAN when unknown
    bool hasTtff; uint32_t ttffMs; uint32_t listeningMs;
    bool hasPosition; double latitude; double longitude;
    bool hasAltitude; float altitudeMeters;
    bool hasSpeed; float speedMps; float maxSpeedMps; float averageSpeedMps;
    float courseDegrees;         // NAN while slower than COURSE_MIN_SPEED_MPS
    UtcDateTime utc;
    int satelliteCount;
    Satellite satellites[SatelliteDb::MAX_SATELLITES];
};

class GnssModel {
    // ... estado privado: SatelliteDb satellites; FixType gsaFix; float pdop; double latitude; ...
    void snapshot(GnssSnapshot& out, uint32_t nowMs);
};
```

O padrão **modelo → snapshot** é central: o modelo guarda o estado acumulado com timestamps (`gsaAtMs`, `ggaAtMs`, `rmcAtMs`) para **expirar dados velhos** (`fresh()`), e a UI recebe uma cópia plana de uma vez (`snapshot()`). Uso de **`NAN` como sentinela de "desconhecido"** em vez de flags separadas para cada float, e flags `hasX` apenas quando o valor pode ser confundido com dado válido (posição, altitude, velocidade).

Média móvel de velocidade incremental (O(1) sem armazenar amostras):

```cpp
// GnssModel.h
double speedSum = 0;
uint32_t speedSamples = 0;
// GnssModel.cpp
speedSum += speedMps;
speedSamples++;
// ...
out.averageSpeedMps = speedSamples == 0 ? 0.0f : static_cast<float>(speedSum / speedSamples);
```

#### SatelliteDb.h/.cpp — arrays fixos + expiração

`FlowAPP_Hub/Apps/GpsViewer/main/Source/core/SatelliteDb.h`

```cpp
struct Satellite {
    GnssSystem system;
    uint8_t group;
    int16_t id;
    int16_t elevation;   // -1 when no position
    int16_t azimuth;
    int16_t snr;         // 0 when not tracked
    bool used;
    GnssSystem usedBy;
    uint32_t lastSeenMs;
    uint32_t usedAtMs;
};

class SatelliteDb {
    static constexpr int MAX_SATELLITES = 72;
    static constexpr int MAX_GROUPS = 8;
    static constexpr uint32_t EXPIRY_MS = 10000;
    // ...
private:
    struct PendingSet {
        char talker[3];
        int totalMessages; int nextMessage; int count;
        Satellite satellites[MAX_SATELLITES];
        uint32_t epochStartMs;
        bool committed;
    };
    Satellite satellites[MAX_SATELLITES] {};
    int satelliteCount = 0;
    PendingSet groups[MAX_GROUPS] {};
    int groupCount = 0;
    // ...
};
```

É um **array de tamanho fixo + contador** (não um `std::vector`), com **busca linear** `find(system, id)` e **expiração por compactação in-place** (`expire()` remove os expirados deslocando `satellites[kept++] = satellites[i]`). Sentinela `-1` para elevação/azimute ausentes. Este é o modelo de referência para "coleção limitada com envelhecimento" no dispositivo.

#### SunTimes.h — struct simples + função pura

`FlowAPP_Hub/Apps/GpsViewer/main/Source/core/SunTimes.h`

```cpp
enum class SunDay { Normal, PolarDay, PolarNight, };

struct SunTimes {
    SunDay day;
    double sunriseUtcMinutes;  // can be below 0 or above 1440
    double sunsetUtcMinutes;
};

SunTimes computeSunTimes(int year, int month, int day, double latitude, double longitude);
```

Domínio matemático encapsulado como **função pura** (sem estado) — ideal para teste.

#### Settings.h/.cpp — struct + parse/serialize em texto

`FlowAPP_Hub/Apps/GpsViewer/main/Source/core/Settings.h`

```cpp
struct Settings {
    Units units = Units::Metric;
    CoordinateFormat coordinateFormat = CoordinateFormat::Degrees;
    bool nightMode = false;
};

Settings parseSettings(const char* text);
size_t serializeSettings(const Settings& settings, char* out, size_t outSize);
```

Formato de texto `key=value` por linha (`units=metric|imperial|nautical`, `coordinates=dd|dm|dms`, `night=0|1`). O parser ignora chaves desconhecidas e valores inválidos (mantém defaults) — robustez contra arquivos corrompidos. A serialização rejeita estouro:

```cpp
const int written = std::snprintf(out, outSize, "units=%s\ncoordinates=%s\nnight=%d\n", ...);
if (written < 0 || static_cast<size_t>(written) >= outSize) { out[0] = '\0'; return 0; }
```

### 2.2 Calendar — `CalendarData.h`, `CalendarDate`, `CalendarIcs`

#### CalendarData.h — domínio com `char[]` fixos

`FlowAPP_Hub/Apps/Calendar/main/Source/CalendarData.h`

```cpp
struct CalendarTimeZoneTransition {
    char start[16] {};
    int32_t offsetFrom = 0; int32_t offsetTo = 0;
    int8_t recurrenceMonth = 0; int8_t recurrenceMonthDay = 0;
    int8_t recurrenceWeekday = -1; int8_t recurrenceOrdinal = 0;
    bool repeatsYearly = false;
};

struct CalendarEvent {
    char uid[256] {}; char occurrenceId[40] {};
    char startDate[11] {}; char endDateExclusive[11] {};
    char start[48] {}; char summary[112] {};
    char timingStart[17] {}; char timingEnd[17] {}; char timingDuration[40] {};
    // ...
    char recurrenceRule[192] {}; char recurrenceLocalId[20] {};
    char recurrenceTimeZone[96] {}; char excludedDates[128] {};
    CalendarTimeZoneTransition timeZoneTransitions[4] {};
    uint8_t timeZoneTransitionCount = 0;
    // ... bool flags: recurrenceOverride, cancelled, recurrenceUnsupported, ...
};
```

O `CalendarEvent` é **todo de tamanho fixo**, serializável byte a byte para o cache (veja §7). Datas são strings ISO `YYYY-MM-DD` (`startDate[11]`) e `YYYYMMDDTHHMMSSZ` (`timingStart[17]`) em vez de `time_t`/`tm` — troca eficiência de CPU por simplicidade de persistência e comparação lexicográfica.

O `CalendarResponseParser` é uma **máquina de estados** de streaming:

```cpp
class CalendarResponseParser {
    enum class Error { None, Invalid, EntryTooLarge, OutOfMemory };
    using MemoryCheck = bool (*)(std::size_t bytes);
    // ...
private:
    enum class State { BeforeRoot, InRoot, Done };
    std::vector<CalendarEvent>& events;
    std::string buffer; std::string rootName;
    std::size_t searchFrom = 0; std::size_t loaded = 0;
    State state = State::BeforeRoot;
    Error failure = Error::None;
};
```

O `MemoryCheck` é um callback injetado para **recusar crescer** quando a RAM externa está acabando (o `hasMemoryForEvents` em `CalendarSync.cpp`).

#### CalendarDate.h — struct valor com operadores

`FlowAPP_Hub/Apps/Calendar/main/Source/CalendarDate.h`

```cpp
struct CalendarDate {
    int year = 0; int month = 0; int day = 0;
    bool operator==(const CalendarDate& other) const { ... }
    bool operator!=(const CalendarDate& other) const { ... }
};
CalendarDate calendarAddDays(const CalendarDate& date, int days);
CalendarDate calendarAddMonths(const CalendarDate& date, int months);
int calendarWeekday(const CalendarDate& date);   // 0 is Monday
void calendarDateKey(const CalendarDate& date, char (&key)[11]); // "YYYY-MM-DD"
```

Padrão "struct valor + funções livres" (não classe com métodos), com `operator==` para comparação direta.

#### CalendarIcs.cpp — parsing pesado com `std::string`

`FlowAPP_Hub/Apps/Calendar/main/Source/CalendarIcs.cpp` é um parser ICS/CalDAV manual de ~2200 linhas, todo em cima de `std::string` (`substr`, `find`, `compare`) e `std::vector`:

```cpp
struct IcsDateTime { /* ... */ };
struct TimeZoneTransition { std::string tzid; std::string start; /* ... */ };
struct RecurrenceRule {
    std::string frequency; std::string until;
    std::vector<int> byMonth; std::vector<int> byMonthDay;
    std::vector<RecurrenceDay> byDay; // ...
};
std::vector<TimeZoneTransition> parseTimeZoneTransitions(const std::string& unfolded);
```

Os structs intermediários do parser (`IcsDateTime`, `TimeZoneTransition`, `RecurrenceRule`) usam `std::string`/`std::vector` **durante o parse**, e só no final copiam para o `CalendarEvent` de tamanho fixo via `copyText(target, size, source)` (com `snprintf`). Isso isola a alocação dinâmica no momento do parse, mantendo o domínio persistível compacto.

### 2.3 MidiController — `MidiScales.h`, `Sequencer`

#### MidiScales.h — tabela constexpr + funções inline

`FlowAPP_Hub/Apps/MidiController/main/Source/MidiScales.h`

```cpp
struct MidiScale {
    const char* name;
    uint8_t intervals[12];
    int numNotes;
};

static constexpr MidiScale MIDI_SCALES[] = {
    { "Major",  { 0, 2, 4, 5, 7, 9, 11 }, 7 },
    { "Minor",  { 0, 2, 3, 5, 7, 8, 10 }, 7 },
    { "Penta",  { 0, 2, 4, 7, 9 },         5 },
    { "Blues",  { 0, 3, 5, 6, 7, 10 },     6 },
    { "Chrome", { 0,1,2,3,4,5,6,7,8,9,10,11 }, 12 },
};
static constexpr int NUM_MIDI_SCALES = sizeof(MIDI_SCALES) / sizeof(MIDI_SCALES[0]);

inline int getNoteInScale(int scaleIdx, int degree, int octave, int keyTranspose = 0) { ... }
inline const char* midiNoteName(int note, char* buf, int bufLen) {
    snprintf(buf, bufLen, "%s%d", NAMES[note % 12], octave);
    return buf;
}
```

Tabela de escalas como **`static constexpr`** (fica em flash/RO-data, sem RAM), com funções `inline` que escrevem em buffer fornecido pelo chamador (nunca alocam). O `numNotes` diz quantas entradas de `intervals[12]` são válidas.

#### Sequencer.h/.cpp — atomics + mutex sobre matriz fixa

`FlowAPP_Hub/Apps/MidiController/main/Source/Sequencer.h`

```cpp
class Sequencer {
public:
    static constexpr int NUM_TRACKS = 4;
    static constexpr int NUM_STEPS  = 16;
    using StepCallback = std::function<void(int step, int track)>;
    using TickCallback  = std::function<void(int step)>;
    // ...
    std::atomic<int> currentStep{-1};
    StepCallback onStep; TickCallback onTick;
private:
    bool steps_[NUM_TRACKS][NUM_STEPS] = {};
    std::atomic<float> bpm_{120.0f};
    std::atomic<bool> playing_{false};
    std::mutex mutex_;  // guards steps_
    esp_timer_handle_t timer_ = nullptr;
};
```

A matriz `bool steps_[4][16]` é protegida por `std::mutex` (o timer dispara em task `esp_timer`, a UI edita em task LVGL), enquanto `playing_`, `bpm_` e `currentStep` usam `std::atomic` para leitura/escrita sem lock. O timer é `esp_timer` periódico calculado de BPM: `intervalUs = 15000000.0f / bpm` (`Sequencer.cpp:80`). Callbacks `std::function` permitem injetar a lógica de UI.

---

## 3. Estado de jogos/ferramentas

### 3.1 Snake — lista duplamente ligada em C puro

`FlowAPP_Hub/Apps/Snake/main/Source/SnakeHelpers.h`

```cpp
typedef enum { SNAKE_DIR_UP = 0, SNAKE_DIR_DOWN, SNAKE_DIR_LEFT, SNAKE_DIR_RIGHT } snake_direction_t;

typedef struct snake_segment {
    int16_t x; int16_t y;          // grid position
    lv_obj_t* obj;                 // LVGL object for this segment
    struct snake_segment* prior;   // towards tail
    struct snake_segment* next;    // towards head
} snake_segment_t;

typedef struct {
    snake_segment_t* head;         // linked list
    lv_obj_t* widget; lv_obj_t* container; lv_obj_t* food;
    lv_timer_t* timer;
    snake_direction_t direction;
    snake_direction_t next_direction;  // buffered (prevents 180° reversal)
    uint16_t grid_width; uint16_t grid_height; uint16_t cell_size;
    uint16_t score; uint16_t length;
    int16_t food_x; int16_t food_y;
    bool game_over; bool paused; bool wall_collision_enabled;
} snake_game_t;
```

- O corpo da cobra é uma **lista duplamente ligada** alocada com `lv_malloc`/`lv_free` (`SnakeLogic.c`), com `prior`/`next` para permitir mover "da cauda para a cabeça" (cada segmento copia a posição do anterior).
- `next_direction` é o padrão de **"direção bufferizada"** que evita reversão de 180° com inputs rápidos.
- Alocação por segmento pode fragmentar; para uma cobra o número de segmentos é pequeno e limitado pela grade, então é aceitável.

### 3.2 TwoEleven (2048) — matriz dinâmica + score "expoente"

`FlowAPP_Hub/Apps/TwoEleven/main/Source/TwoElevenHelpers.h`

```cpp
struct twoeleven_t {
    lv_obj_t * btnm;
    uint16_t score;
    uint16_t map_count;
    uint16_t matrix_size;
    uint16_t **matrix;
    char ** btnm_map;
    bool game_over;
};
```

O tabuleiro é um `uint16_t**` alocado dinamicamente. Dois detalhes de implementação:

- As células armazenam **expoentes**, não valores: `1` = tile "2", `2` = tile "4", e o valor exibido é `1 << best_tile` (`TwoElevenLogic.c:161`).
- `add_random` usa um **VLA (Variable Length Array) no stack**:

```cpp
uint16_t empty[matrix_size * matrix_size][2];  // TwoElevenLogic.c:32
```

Isso é um **anti-padrão** em embarcado: o tamanho depende de entrada de usuário (grid 3x3..6x6) e consome stack da task. Também usa `srand(time(NULL))`/`rand()` com `static bool initialized` (não reentrante, semente única por processo).

### 3.3 TodoList — `Task` + `TodoStore`

`FlowAPP_Hub/Apps/TodoList/main/Source/TodoStore.h`

```cpp
struct Task {
    uint32_t id = 0;       // unique across all groups, and the order of the tasks
    std::string title;
    std::string details;
    bool done = false;
    long long created = 0;   // seconds since 1970
    long long completed = 0; // 0 when not done
    std::vector<std::string> unknownLines;
};

class TodoStore {
    std::string root;
    uint32_t nextId = 1;
    // ...
};
```

- `unknownLines` preserva campos futuros (forward compatibility): linhas de cabeçalho desconhecidas são mantidas e reescritas.
- `nextId` não é persistido em si — é **recalculado do maior `<id>.task` do diretório** no `init()` (`TodoStore.cpp:157`), e `id == 0` significa "ainda não salvo, atribua um id".
- Persistência é **um arquivo por tarefa** (`<user data>/tasks/<grupo>/<id>.task`), com escrita atômica via `.tmp` + `rename` (§7).

### 3.4 Diceware — `std::vector<std::string>` + thread

O estado "jogo" é trivial: `std::vector<std::string> words` e `uint32_t wordCount`. A wordlist (7776 palavras) **não é carregada inteira**; em vez disso, `readWordAtLine` faz seek linha a linha no arquivo em disco (I/O lento compensado por rodar em thread). `wordCount` é clampeado por constantes (`MIN_WORDS=4`, `MAX_WORDS=12`).

---

## 4. Buffers de string: `char[]` fixo vs `std::string`; `snprintf`

A regra de ouro observada: **`char[]` fixo para o que é persistido/limitado/enviado a APIs C; `std::string` para texto derivado, temporário ou de tamanho verdadeiramente variável.** Ambos convivem no mesmo app.

### 4.1 `char[]` de tamanho fixo

- **Calculator**: `formulaBuffer[128]`, `lastResult[32]` — entrada limitada pela UI; a concatenação é guardada por verificação de tamanho antes de `strcat`:

```cpp
if (strlen(ctx->formulaBuffer) + strlen(txt) < sizeof(ctx->formulaBuffer) - 1) {
    // ...
    strcat(ctx->formulaBuffer, txt);
}
```

- **CalendarEvent**: `uid[256]`, `summary[112]`, `recurrenceRule[192]`, `start[48]` etc. — tamanhos escolhidos para caber o pior caso do CalDAV/ICS e permitir serialização direta no cache.
- **WebServerSettings** (`common/webserver.h`): `username[33]`, `password[65]`, `ap_ssid[33]`, `ap_password[64]` — limites derivados dos padrões HTTP/Wi-Fi, declarados como macros `#define WEBSERVER_USERNAME_MAX_LENGTH 32` etc.
- **GpsViewer AppContext**: `receiverName[32]`, `recordingName[40]`, `dataDirectory[192]`.

### 4.2 `snprintf` (sempre com tamanho explícito)

Padrão universal; **nunca `sprintf`**. Exemplos:

- Formatação de resultado: `snprintf(ctx->lastResult, sizeof(ctx->lastResult), "%.8g", result);` (`Calculator.cpp:188`).
- Formatação de coordenadas/speeds em `GpsViewer/core/Format.cpp` (funções `formatCoordinate`, `formatSpeed`, `formatDuration`) — todas recebem `char* out, size_t outSize` e escrevem com `std::snprintf(out, outSize, ...)`.
- `midiNoteName(note, buf, bufLen)` em `MidiScales.h` — buffer do chamador.
- Cópia segura de string em `CalendarSync.cpp`/`CalendarIcs.cpp`:

```cpp
void copyText(char* target, size_t size, const char* source) {
    if (size == 0) return;
    snprintf(target, size, "%s", source == nullptr ? "" : source);
}
```

- `WebServer` `Util.h` declara um `format` tipo printf para `std::string` com atributo de verificação: `std::string format(const char* format, ...) __attribute__((format(printf, 1, 2)));`.

### 4.3 `std::string`

- **Calculator**: `history`/`historyResult` (texto derivado para exibição, com `spaced()` e concatenação `"= " + tr("Error")`).
- **TodoList**: `Task::title`, `Task::details`, `std::string draft`, e toda a manipulação de arquivos (`parseTask`, `formatTask` montam strings por concatenação).
- **Calendar**: `CalendarResponseParser::buffer`, `CalendarIcs.cpp` (parse pesado com `substr`/`find`), `calendarDayLabel`/`calendarMonthLabel` retornam `std::string`.
- **WebServer**: `Util.cpp` (`escapeJson`, `percentDecode`, `normalizePath`, `split`, `base64Decode`) — manipulação de caminhos e payload HTTP inteira em `std::string`.

### 4.4 Considerações de segurança/tamanho

- `WebServer Settings.cpp` usa `strncpy` manual + NUL no final para copiar em buffers fixos:

```cpp
void copyString(char* destination, size_t destinationSize, const std::string& source) {
    strncpy(destination, source.c_str(), destinationSize - 1);
    destination[destinationSize - 1] = '\0';
}
```

- `serializeSettings` e `makeFullCalendarReport` **detectam estouro de `snprintf`** e tratam como erro em vez de escrever texto parcial (evita arquivo corrompido).

---

## 5. Contêineres da STL e onde são usados

| Contêiner | Onde | Uso real |
|---|---|---|
| `std::deque` + `std::stack` | `Calculator.cpp` | RPN (notação polonesa): `infixToRPN` produz `std::deque<std::string>`, `evaluateRPN` usa `std::stack<double>`; a deque é consumida com `pop_front()` |
| `std::deque` | `SatelliteTracker/Downloads.h` | `std::deque<DownloadJob> queue` — fila de downloads |
| `std::vector` | `TodoList`, `Calendar`, `Diceware`, `WebServer Util`, `SerialConsole`, `Voidskim`, `SatelliteTracker` | listas de eventos, tarefas, grupos, palavras, linhas, objetos de render |
| `std::vector` + **allocator custom** | `SatelliteTracker` | `std::vector<orbit::Tle, LargeAllocator<orbit::Tle>>` — mantém elementos em **RAM externa (PSRAM)** |
| `std::string` | em quase todos | texto, caminhos, payloads, buffers de parse |
| `std::map` | `WebServer Settings.cpp`, `Voidskim/Game.h` | `std::map<std::string, std::string> properties` (parse de properties); `std::map<std::string, Record> records` |
| `std::array` | `Screensaver`, `SatelliteTracker/TrackerModel.h` | `std::array<uint32_t, 8> COLORS`, `std::array<std::unique_ptr<TrackedSatellite>, MAX_TRACKED> satellites` |
| `std::unique_ptr` | `MidiController`, `Diceware`, `SerialConsole`, `Voidskim` | ownership de `Sequencer`, `tt::Thread`, objetos de render |
| `std::optional` | `EspNowBridge.h` | `std::optional<AutoScanPauseGuard>` |
| `std::function` | `Sequencer.h` | callbacks `StepCallback`/`TickCallback` |
| `std::pair` | `WebServer Util.h`, `CalendarIcs.cpp` | `std::vector<std::pair<std::string, std::string>> parseContentDisposition(...)`, `std::vector<std::pair<int64_t, size_t>> matching` |

**Anti-padrão/limitação relevante — `GPIO` abre mão da STL**: `GPIO/main/Source/Gpio.h:52` diz

```cpp
// new[] instead of std::vector: this app links with -nostdlib (elf_loader.cmake), so libstdc++
// is never linked in. Size is pinCount. Guarded by the LVGL lock.
Pin* pins = nullptr;
```

Ou seja: apps que usam `elf_loader.cmake` (carregamento como ELF) **não linkam libstdc++**, então devem usar `new[]`/`delete[]` em vez de `std::vector`. É uma restrição real a considerar ao projetar o app de célula de carga.

**Allocator de RAM externa** (`SatelliteTracker/LargeMemory.h`) — o `std::vector` recebe um allocator que aloca em PSRAM e **aborta o app** se não houver memória (exceções desabilitadas, `std::vector` não trata `nullptr`):

```cpp
template <typename T>
struct LargeAllocator {
    T* allocate(size_t count) { return static_cast<T*>(largeAllocOrCrash(count * sizeof(T))); }
    void deallocate(T* pointer, size_t) { largeFree(pointer); }
    // ...
};
```

---

## 6. Enums, flags e máquinas de estado

### 6.1 Enums

**`enum class` (com tipo subjacente quando importa):**

- `GnssSystem : uint8_t`, `GnssEventType : uint8_t` (`GnssTypes.h`)
- `FixType : uint8_t` (`GnssModel.h`)
- `Units`, `CoordinateFormat` (`Format.h`)
- `MidiMode` (`MidiController.h`), `MidiTransport`
- `CalendarPage` (`CalendarApp.h`), `DateFormat` (`ClockSettings.h`), `SunDay` (`SunTimes.h`)
- `GameDialog` (Snake/TwoEleven), `Dialog`, `ActionType` (TodoList)
- `CalendarResponseParser::Error`, `CalendarResponseParser::State`

**`typedef enum` C** (quando o arquivo é C puro):

- `snake_direction_t` (`SnakeHelpers.h`)
- `WebServerWifiMode` (enum global C em `common/webserver.h`, com valores `WEBSERVER_WIFI_MODE_STATION = 0`/`_ACCESS_POINT = 1`)

### 6.2 Flags de bit

- `AppContext::Request` (GpsViewer): `REQUEST_SAVE_SETTINGS = 1U << 0`, `REQUEST_RESET_SPEED = 1U << 1`, `REQUEST_OPEN_LOCATION_SETTINGS = 1U << 4`. Consumidas com `requests.exchange(0)` e `(requests & REQUEST_X) != 0`.
- `SatelliteDb::combinedGsaSystems` — **bitmask por sistema GNSS** (`1U << static_cast<uint32_t>(system)`), usando `systemBit()` para rastrear quais sistemas já foram vistos numa época GSA combinada.

### 6.3 Máquinas de estado

- **`CalendarResponseParser::State { BeforeRoot, InRoot, Done }`** — o parser de resposta CalDAV avança de estado conforme o XML chega em streaming.
- **`GnssModel` fix state** — não é um enum, mas uma máquina de estado baseada em **timestamps + expiração**: `gsaFix`/`ggaFix` com `gsaAtMs`/`ggaAtMs`, combinados em `currentFix(nowMs)` com janela `FIX_TIMEOUT_MS = 5000`. Um GGA recente sem fix "overrides" um GSA com fix; TTFF é decidido uma única vez (`hasTtff`).
- **`Snake`/`TwoEleven`** — `GameDialog { None, Selection, Help, GameOver }` é um estado de UI persistido em `std::atomic`.

### 6.4 Sincronização entre tarefas

O framework roda **LVGL em uma task e o app em outra**, e os apps deixam isso explícito:

- `std::atomic<bool> playing_`, `std::atomic<float> bpm_`, `std::atomic<int> currentStep` no `Sequencer` (escritos na task `esp_timer`, lidos na task LVGL).
- `std::atomic<uint32_t> requests` no `AppContext` (setado pela UI, consumido pela app task).
- `SemaphoreHandle_t mutex` + `ContextLock` (GpsViewer), `std::mutex settingsMutex` (Calendar), `std::mutex mutex_` (Sequencer) para estruturas maiores.
- `TaskEventGroup` + `app_event_subscribe` para acordar o loop principal no fechamento/eventos.

---

## 7. Persistência de configurações (Settings/Preferences)

Existem **quatro mecanismos** de persistência, em ordem crescente de complexidade.

### 7.1 API `Preferences` (`tactility/preferences.h`) — chave/valor tipado

A forma mais comum para configurações pequenas. Exemplo em `Snake/Snake.cpp`:

```cpp
Preferences* prefs = preferences_open(path.c_str());
preferences_opt_int32(prefs, PREF_HIGH_EASY, &ctx->highScoreEasy);
// ...
preferences_put_int32(prefs, PREF_HIGH_EASY, score);
preferences_close(prefs);
```

- **Snake/TwoEleven**: high scores (`preferences_opt_int32`/`preferences_put_int32`).
- **Clock** (`ClockSettings.cpp`): modo analógico `clock.properties` (`preferences_opt_bool`/`preferences_put_bool`, chave `"analog"`).
- **TodoList** (`TodoList.cpp`): `group`, `hide_done` em `settings.properties`.
- **MidiController** (`MidiController.cpp`): transporte salvo (`PREF_TRANSPORT`).
- **TamaTac**, **AirMouse**, **SerialConsole**, **GPIO**, **SatelliteTracker**: mesmos padrões.
- Tipos disponíveis: `opt/put_int32`, `opt/put_int64`, `opt/put_bool`, `opt/put_string`.

Observação importante do **TamaTac** (`PetLogic.cpp`): como a API `Preferences` só tem `int32_t`, campos `uint32_t` (millis) são **armazenados como `int32_t` e reconvertidos com cast**, com comentário explícito — e os valores carregados são **clampeados a faixas válidas** ("Clamp loaded values to valid ranges (guard against corrupted preferences)").

### 7.2 `properties_file` (`tactility/properties_file.h`) — leitura de properties do sistema

Usado pelo **Clock** para ler configurações globais do sistema (`system.properties`) com `properties_file_open/get/close` e `PropertiesFile*`.

### 7.3 Arquivo texto `key=value` escrito manualmente

**GpsViewer** (`core/Settings.cpp` + `app/Main.cpp`): formato texto em `settings.txt`, com `parseSettings`/`serializeSettings` (§2.1). Carregado no `main()` e salvo quando o bit `REQUEST_SAVE_SETTINGS` é consumido.

**WebServer** (`webserver-module/Settings.cpp`): lê `webserver.properties` para um `std::map<std::string, std::string>` e reescreve com `fprintf`. Validação de inteiros com `strtol` + limites:

```cpp
int parseInteger(const std::map<std::string, std::string>& properties, const char* key, int minimum, int maximum, int fallback) {
    const auto iterator = properties.find(key);
    if (iterator == properties.end()) return fallback;
    char* end = nullptr;
    const long value = strtol(iterator->second.c_str(), &end, 10);
    if (end == iterator->second.c_str() || *end != '\0' || value < minimum || value > maximum) return fallback;
    return static_cast<int>(value);
}
```

Credenciais vazias são **geradas com `esp_random()` e salvas** para que cargas posteriores retornem as mesmas.

### 7.4 Arquivos estruturados com escrita atômica

**TodoList** (`TodoStore.cpp`): um arquivo por tarefa com header `key: value` + linha vazia + detalhes. Escrita **atômica** (`.tmp` + `rename`), com recuperação de `.tmp` órfãos:

```cpp
static bool writeFile(const std::string& path, const std::string& content) {
    const std::string temporary = path + ".tmp";
    FILE* file = fopen(temporary.c_str(), "wb");
    // ...
    // FAT can't rename onto an existing file
    unlink(path.c_str());
    return rename(temporary.c_str(), path.c_str()) == 0;
}
```

**Calendar** (`CalendarSync.cpp`): cache binário `calendar.cache` com **magic versionado** (`TACTILITY_CALENDAR_CACHE_V8\n`), campos **length-prefixed** (`fprintf("%zu\n", length)` + `fwrite`), escrita em `.tmp` + `rename`, e **migração entre versões** (`V4`..`V8`) no `loadCalendarCache`. O `cacheIdentity` garante que o cache só é usado se a URL/usuário baterem.

**SatelliteTracker** (`Storage.cpp`): converte coordenadas em **micro-graus `int32_t`** antes de persistir para evitar ponto flutuante no arquivo:

```cpp
preferences_put_int32(preferences, "latMicro", (int32_t)(settings.latitudeDeg * 1.0e6));
// ...
if (preferences_opt_int32(preferences, "latMicro", &latMicro)) settings.latitudeDeg = latMicro / 1.0e6;
```

---

## Padrões e anti-padrões identificados

### Padrões (a imitar)

1. **Snapshot plano para a UI** (`GnssSnapshot`): copia o estado do modelo de uma vez, fora do lock, para não travar a UI nem expor o estado interno.
2. **Sentinelas em vez de flags redundantes**: `NAN` para "desconhecido", `-1` para "sem posição/sem nota/sem step", `0` para "sem timestamp".
3. **Tabelas `constexpr`/`static constexpr`** para dados imutáveis (escalas, cores, names), mantendo-os fora da RAM.
4. **Arrays fixos + contador + expiração** (`SatelliteDb`) para coleções limitadas com envelhecimento, com compactação in-place.
5. **Média incremental O(1)** (`GnssModel::speedSum/speedSamples`) em vez de armazenar todas as amostras.
6. **Escrita atômica `.tmp` + `rename`** com recuperação de órfãos (TodoList, Calendar).
7. **Validação/clampeamento na carga** (TamaTac, WebServer, GpsViewer `parseSettings` ignora chaves/valores inválidos).
8. **`snprintf` com tamanho explícito + checagem de estouro**, nunca `sprintf`/`strcpy`/`strcat` sem guarda.
9. **Enums `enum class : uint8_t`** para estado compacto; flags de bit para filas de comandos.
10. **Separação modelo/UI e documentação de qual task escreve cada campo** (comentários "LVGL thread only", "guards steps_").

### Anti-padrões (a evitar)

1. **VLA no stack** (`TwoElevenLogic.c:32` `uint16_t empty[matrix_size*matrix_size][2]`) — tamanho dependente de entrada, consome stack da task.
2. **`srand`/`rand` com `static bool`** (`TwoElevenLogic.c:27-31`) — não reentrante, seed por processo; em embarcado prefira `esp_random()` (como faz `Diceware.cpp` e `WebServer Settings.cpp`).
3. **Semântica confusa de `score`** no TwoEleven: `uint16_t` guarda soma de expoentes (`1<<n`), truncável, em vez de um `uint32_t` com o valor real do placar.
4. **`char[]` oversized em domínio serializável** (`CalendarEvent::uid[256]`, `summary[112]`) multiplicado pelo número de eventos: gasta RAM e, no cache binário, espaço em flash. É uma troca deliberada por simplicidade de persistência, mas deve ser justificada.
5. **`const_cast` em acessor `const`** (`Sequencer::getStep` faz `const_cast<std::mutex&>(mutex_)`) — quebra a intenção de `const` e exige cuidado com sincronização.
6. **STL indisponível em alguns targets** (`GPIO` usa `new[]` por `-nostdlib`) — a escolha de contêiner não é livre; depende de como o app é linkado.

---

## Recomendações para o app CelulaCarga

Com base nos padrões observados, estas são as estruturas de dados recomendadas para o app de célula de carga (leituras de peso, média móvel, tara/calibração, limite, modos aluno/professor):

1. **Modelo de domínio com `Snapshot`, como o `GnssModel`/`GnssSnapshot` do GpsViewer.**
   Crie uma classe/função pura `LoadCellModel` que mantenha o estado bruto e derivado (raw ADC, tara, fator de calibração, média móvel, flag de limite) e um struct plano `LoadCellSnapshot { bool stable; float weightKg; float raw; bool overLimit; }` copiado de uma vez para a UI. Isso separa a aquisição da renderização e permite testar o modelo sem LVGL (padrão `SunTimes`/`computeSunTimes`). Use `NAN`/`hasX` para "sem leitura ainda", e sentinelas (`-1`/`0`) para tara/limite não configurados.

2. **Média móvel com buffer circular de tamanho fixo (não `std::deque`/`std::vector`).**
   Use `std::array<float, N>` (ou `float buf[N]` + índice + contagem) com N pequeno (8–32) e **soma incremental** para média O(1), exatamente como `GnssModel::speedSum`/`speedSamples`. Isso evita alocação por amostra (o ADC pode produzir dezenas de amostras/s) e mantém o padrão de "array fixo + contador" do `SatelliteDb`.

3. **Calibração/tara/limite persistidos como inteiros escalados, via API `Preferences`.**
   Siga o padrão do `SatelliteTracker/Storage.cpp` (`latMicro`/`lonMicro` em micro-graus): guarde peso em **gramas ou décimos/milésimos de grama como `int32_t`** (ex.: `tare_g`, `calibFactor_micro`, `limit_g`) e não `float` (a API `Preferences` só tem `int32_t`/`int64_t`/`bool`/`string`, conforme visto no TamaTac). No `loadSettings`, **clampe a faixas válidas** e ignore valores corrompidos (padrão `parseSettings`/TamaTac). Separe as chaves por modo (`aluno.limit_g`, `professor.limit_g`, `professor.calib_*`).

4. **Modo aluno/professor como `enum class : uint8_t` + bitmask de permissões; calibração como máquina de estados.**
   Declare `enum class AccessMode : uint8_t { Student, Teacher };` e um `enum Permission : uint32_t { PERM_TARE = 1U<<0, PERM_CALIBRATE = 1U<<1, PERM_SET_LIMIT = 1U<<2, ... }` no estilo dos `Request`/`REQUEST_*` do `AppContext`. Para a calibração, use uma máquina de estados explícita `enum class CalibrationState { Idle, Zeroing, CollectingReference, Confirming }` (como `CalendarResponseParser::State`), em vez de flags booleanas soltas.

5. **Contexto de app com separação de tarefas e fila de comandos, como o `AppContext` do GpsViewer.**
   Crie `struct Context { AppInstanceId appInstanceId; SemaphoreHandle_t mutex; LoadCellModel model; LoadCellSnapshot snapshot; AccessMode mode; std::atomic<uint32_t> requests; ... }` com um guard RAII `ContextLock` (`xSemaphoreTake/Give`). Faça a leitura periódica do ADC numa task/timer própria (padrão `Sequencer` com `esp_timer`, ou task FreeRTOS), que atualiza apenas o `model` sob lock e publica o `snapshot`; a UI apenas lê o snapshot e enfileira comandos via `requests`. Use buffers de exibição com `snprintf(..., "%0.1f g", ...)` e tamanho explícito (padrão `Format.cpp`).

6. **Para histórico/gráfico, use `std::vector<float>` com `LargeAllocator` (PSRAM) ou buffer circular fixo com limite documentado — nunca VLA no stack.**
   Se o app exibir histórico de peso, prefira um buffer circular fixo (`std::array` + índice) com tamanho máximo constante; se precisar de tamanho variável, use `std::vector<T, LargeAllocator<T>>` como no `SatelliteTracker`, e **recuse crescer** quando a memória externa faltar (padrão `CalendarResponseParser::MemoryCheck`/`hasMemoryForEvents` e `MAX_FILE_SIZE` do TodoStore). Evite os anti-padrões vistos: VLA no stack (`TwoEleven`) e `srand`/`rand` (`TwoEleven`) — use `esp_random()` (`Diceware`/`WebServer`). Verifique, antes de tudo, se o app será linkado com `elf_loader.cmake` (`-nostdlib`): nesse caso troque `std::vector`/`std::string` por buffers C e `new[]` (restrição real do `GPIO`).

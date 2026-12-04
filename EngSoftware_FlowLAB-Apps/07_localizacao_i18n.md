# Localização (i18n/L10n) no FlowLAB-OS

## Visão geral

O ecossistema FlowLAB-OS (rebrand do Tactility) usa um modelo de localização baseado em **catálogos no formato gettext (`.po`)** e um módulo do SDK chamado **`localisation-module`**, acessado pelos apps por meio da biblioteca compartilhada **`AppLocalisation`**.

Os pontos centrais da convenção são:

- Os textos são marcados no código-fonte com as macros **`tr("...")`** (uso direto) e **`tr_noop("...")`** (textos em tabelas/constantes que só serão traduzidos no momento da exibição).
- O **`msgid` é sempre em inglês**; a tradução fica no **`msgstr`** de cada arquivo `translations/<locale>.po`.
- **Fallback**: se não houver catálogo para o idioma ativo (ou a chave não existir), o texto exibido é o próprio `msgid` (inglês). Isso está explícito no comentário de `AppLocalisation.c`: *"Without translations the texts stay in English"*.
- São mantidos **8 locales** por app localizado: `de-DE`, `es-ES`, `fr-FR`, `ja-JP`, `ko-KR`, `pt-BR`, `zh-CN`, `zh-TW`.
- O domínio aberto deve casar com o `id`/`app.0.id` do `manifest.properties` (ex.: `flowlab.helloworld`).

> Nota de escopo: o app-alvo **CelulaCarga** não foi analisado nesta entrega (regra do painel); ele é citado apenas pelo nome, na seção final de recomendações.

---

## 1. A biblioteca AppLocalisation

Arquivos reais:

- `FlowAPP_Hub/Libraries/AppLocalisation/Include/AppLocalisation.h`
- `FlowAPP_Hub/Libraries/AppLocalisation/Source/AppLocalisation.c`
- `FlowAPP_Hub/Libraries/AppLocalisation/README.md`

### 1.1 Cabeçalho (`Include/AppLocalisation.h`)

O cabeçalho documenta a convenção no próprio comentário de topo:

```c
// FlowAPP_Hub/Libraries/AppLocalisation/Include/AppLocalisation.h (linhas 4-8)
/**
 * The translations of an app package: translations/<locale>.po, which "tt app build" packages as assets/lang/.
 * Include this header in every source file that translates, and use tr() for the texts.
 * Use tr_noop() for texts in constant tables and tr() where they are shown.
 */
#include <localisation/localisation.h>
```

Elementos centrais:

```c
extern struct L10nDomain* app_l10n_domain;   // domínio de traduções do app

void app_l10n_open(const char* app_id);      // abre as traduções (ler arquivo); chamar na task do app, antes dos widgets
void app_l10n_close(void);                   // fecha as traduções; chamar depois que os widgets sumiram
```

E, no final, a ligação do domínio com a macro `tr`:

```c
#define L10N_DOMAIN app_l10n_domain
#include <localisation/tr.h>
```

Para C++, há ainda um helper RAII:

```cpp
struct AppL10nScope {
    explicit AppL10nScope(const char* app_id) { app_l10n_open(app_id); }
    ~AppL10nScope() { app_l10n_close(); }
    AppL10nScope(const AppL10nScope&) = delete;
    AppL10nScope& operator=(const AppL10nScope&) = delete;
};
```

> Importante: `localisation/localisation.h` e `localisation/tr.h` **não estão neste checkout** — são headers do módulo `localisation-module` do SDK Tactility/FlowLAB, apontados no build por `$ENV{FLOWLAB_SDK_PATH}/Modules/localisation-module/include` (ou via `REQUIRES localisation-module`, que exporta o include público). A macro `tr`/`tr_noop` e as funções `localisation_domain_open/close` vêm desse módulo; aqui não há fonte local para inspecionar a implementação de `tr`.

### 1.2 Implementação (`Source/AppLocalisation.c`)

```c
// FlowAPP_Hub/Libraries/AppLocalisation/Source/AppLocalisation.c (arquivo inteiro, 30 linhas)
#include <AppLocalisation.h>
#include <app/paths.h>
#include <stddef.h>

struct L10nDomain* app_l10n_domain = NULL;
static int users = 0;

void app_l10n_open(const char* app_id) {
    if (users++ > 0) {
        return;
    }
    char directory[256];
    // Without translations the texts stay in English
    if (app_paths_get_assets_path(app_id, "lang", directory, sizeof(directory)) == ERROR_NONE) {
        localisation_domain_open(directory, &app_l10n_domain);
    }
}

void app_l10n_close(void) {
    if (users == 0 || --users > 0) {
        return;
    }
    if (app_l10n_domain != NULL) {
        localisation_domain_close(app_l10n_domain);
        app_l10n_domain = NULL;
    }
}
```

Observações de comportamento:

- `app_l10n_open()` resolve o caminho dos assets do app via `app_paths_get_assets_path(app_id, "lang", ...)` — ou seja, procura a subpasta **`assets/lang`** do pacote do app (gerada pelo `tt app build` a partir de `translations/*.po`).
- Há um **contador de usuários (`users`)**: múltiplas chamadas de `open` sem `close` correspondente não abrem o domínio de novo; o domínio só é realmente fechado quando o contador volta a zero. Isso torna o uso seguro tanto com chamadas pareadas quanto com o `AppL10nScope`.
- Se `app_paths_get_assets_path()` falhar (não há `assets/lang`), `app_l10n_domain` permanece `NULL` e o `tr()` se comporta como fallback para o `msgid`.

### 1.3 README da biblioteca

```markdown
# AppLocalisation

Opens the translations of an app package (`translations/<locale>.po`) with Tactility's `localisation-module`.

In `main/CMakeLists.txt`, add `Source/AppLocalisation.c` to the sources, `Include` and the SDK's
`Modules/localisation-module/include` to the include directories and `localisation-module` to `REQUIRES`.
```

E o exemplo de uso:

```cpp
#include <AppLocalisation.h>

AppL10nScope l10n("com.example.myapp"); // first in main(). C: app_l10n_open() and app_l10n_close()
lv_label_set_text(label, tr("Delete"));
```

E a ferramenta de template:

```
`tt app translations` writes `translations/messages.pot`, the template for a new language.
```

---

## 2. Uso de `tr()` e `app_l10n_open()`/`app_l10n_close()`

### 2.1 Padrão mínimo em C — HelloWorld

O app mais simples usa o estilo C com `app_l10n_open()`/`app_l10n_close()` pareados:

```c
// FlowAPP_Hub/Apps/HelloWorld/main/Source/main.c (linhas 16-27 e 54-55)
static void create_widgets(lv_obj_t* parent, void* userData) {
    lv_obj_t* toolbar = lvgl_toolbar_create(parent, tr("Hello World"));
    lv_obj_align(toolbar, LV_ALIGN_TOP_MID, 0, 0);

    lv_obj_t* label = lv_label_create(parent);
    lv_label_set_text(label, tr("Hello, world!"));
    lv_obj_align(label, LV_ALIGN_CENTER, 0, 0);
}

int main(int argc, char* argv[]) {
    AppInstanceId app_instance_id = app_scheduler_current_app_id();
    app_l10n_open("flowlab.helloworld");
    // ... cria window, loop de eventos ...
    app_l10n_close();
    return 0;
}
```

A string `"flowlab.helloworld"` bate com o manifesto:

```properties
# FlowAPP_Hub/Apps/HelloWorld/manifest.properties (linhas 4 e 10-11)
id=flowlab.helloworld
app.0.id=flowlab.helloworld
app.0.name=Hello World
app.0.binary=helloworld
```

### 2.2 Padrão C++ com RAII — AppL10nScope

Apps em C++ usam o `AppL10nScope` declarado **como primeira variável de `main()`** (para manter o domínio aberto durante toda a vida do app):

```cpp
// FlowAPP_Hub/Apps/MediaKeys/main/Source/main.cpp (linha 18)
AppL10nScope l10n("flowlab.mediakeys");
```

O mesmo padrão aparece em Calendar, Doom, GfxBenchmark, WebServer, SerialConsole, AirMouse, GpsViewer, Screensaver, Voidskim, UnitLcdGfxDemo, TodoList, Tone, Snake, TwoEleven e MystifyDemo.

Variação com constante de ID: alguns apps centralizam o ID numa constante:

```cpp
// FlowAPP_Hub/Apps/GpsViewer/main/Source/app/AppContext.h (linha 16)
constexpr const char* APP_ID = "flowlab.gpsviewer";
```

```cpp
// FlowAPP_Hub/Apps/GpsViewer/main/Source/app/Main.cpp (linha 149)
AppL10nScope l10n(APP_ID);
```

Já o Clock usa o estilo C com chamada explícita e comenta o motivo:

```cpp
// FlowAPP_Hub/Apps/Clock/main/Source/Clock.cpp (linhas 47-48)
AppInstanceId appInstanceId = app_scheduler_current_app_id();
app_l10n_open("flowlab.clock");
```

### 2.3 `tr_noop()` para tabelas/constantes

O comentário do header orienta: *"Use tr_noop() for texts in constant tables and tr() where they are shown"*. Ou seja, `tr_noop()` **marca** o texto para extração (para ele aparecer no `.pot`/`.po`), mas **não traduz**; a tradução é aplicada depois com `tr(...)` no ponto de exibição.

Exemplo real — Screensaver, que guarda listas de opções como uma única string com `\n`:

```cpp
// FlowAPP_Hub/Apps/Screensaver/screensaver/main/Source/main.cpp (linhas 28-33)
// Tables of pointers aren't relocated when the app is loaded, so the names are one string
constexpr char TIMEOUT_NAMES[] = tr_noop("15 seconds\n30 seconds\n1 minute\n2 minutes\n5 minutes");
constexpr uint32_t TIMEOUT_MS[] = { 15000, 30000, 60000, 120000, 300000 };
constexpr char TYPE_NAMES[] = tr_noop("None\nBouncing Balls\nMystify\nMatrix Rain\nStackChan");
```

E o uso na exibição:

```cpp
// FlowAPP_Hub/Apps/Screensaver/screensaver/main/Source/main.cpp (linhas 198 e 205)
lv_dropdown_set_options(ctx->timeoutDropdown, tr(TIMEOUT_NAMES));
lv_dropdown_set_options(ctx->typeDropdown, tr(TYPE_NAMES));
```

Calendar usa `tr_noop` para dias da semana e meses:

```cpp
// FlowAPP_Hub/Apps/Calendar/main/Source/CalendarDate.cpp (linhas 12-19)
constexpr const char* WEEKDAYS[] = {
    tr_noop("Mon"), tr_noop("Tue"), tr_noop("Wed"), tr_noop("Thu"),
    tr_noop("Fri"), tr_noop("Sat"), tr_noop("Sun")
};
constexpr const char* MONTHS[] = {
    tr_noop("Jan"), tr_noop("Feb"), tr_noop("Mar"), tr_noop("Apr"), tr_noop("May"), tr_noop("Jun"),
    tr_noop("Jul"), tr_noop("Aug"), tr_noop("Sep"), tr_noop("Oct"), tr_noop("Nov"), tr_noop("Dec")
};
```

### 2.4 `tr()` combinado com `lv_label_set_text_fmt` (formatação)

A `tr()` devolve a **string de formato já traduzida**, que o app repassa a `lv_label_set_text_fmt(...)` ou `snprintf(...)`:

```cpp
// FlowAPP_Hub/Apps/Snake/main/Source/Snake.cpp (linha 123)
lv_label_set_text_fmt(ctx->scoreLabel, tr("SCORE: %u"), snake_get_score(ctx->gameObject));
```

```cpp
// FlowAPP_Hub/Apps/GPIO/main/Source/Gpio.cpp (linhas 82-86)
lv_label_set_text_fmt(ctx->detailName, tr("GPIO %u: %s"),
                      static_cast<unsigned>(ctx->selected),
                      pin.high ? tr("HIGH") : tr("LOW"));
lv_label_set_text_fmt(ctx->detailChanges, tr("%u changes, %u s ago"),
                      static_cast<unsigned>(pin.changes), ...);
```

Consequência prática: **os placeholders (`%s`, `%u`, `%d`, `%zu`, `%lu`, `%02d`, …) precisam casar entre `msgid` e `msgstr`**, senão o `printf`/`set_text_fmt` lê argumentos errados.

---

## 3. Formato dos arquivos `translations/*.po`

### 3.1 Estrutura do arquivo

Todo `.po` começa com um bloco de cabeçalho vazio (`msgid ""` / `msgstr ""`) que carrega os metadados; em seguida vêm os pares `msgid`/`msgstr`:

```po
# FlowAPP_Hub/Apps/HelloWorld/translations/pt-BR.po (arquivo inteiro)
msgid ""
msgstr ""
"Content-Type: text/plain; charset=UTF-8\n"

msgid "Hello World"
msgstr "Olá, Mundo"

msgid "Hello, world!"
msgstr "Olá, mundo!"
```

O mesmo arquivo em outras línguas:

```po
# FlowAPP_Hub/Apps/HelloWorld/translations/de-DE.po (linhas 5-9)
msgid "Hello World"
msgstr "Hallo Welt"

msgid "Hello, world!"
msgstr "Hallo, Welt!"
```

```po
# FlowAPP_Hub/Apps/HelloWorld/translations/zh-CN.po (linhas 5-9)
msgid "Hello World"
msgstr "你好世界"

msgid "Hello, world!"
msgstr "你好，世界！"
```

### 3.2 Os 8 locales presentes

Todos os apps localizados mantêm exatamente 8 arquivos, com os mesmos nomes:

| Locale | Arquivo |
|--------|---------|
| Alemão | `de-DE.po` |
| Espanhol | `es-ES.po` |
| Francês | `fr-FR.po` |
| Japonês | `ja-JP.po` |
| Coreano | `ko-KR.po` |
| Português (Brasil) | `pt-BR.po` |
| Chinês simplificado | `zh-CN.po` |
| Chinês tradicional | `zh-TW.po` |

Cobertura no hub: **23 apps** têm `translations/` com os 8 locales (184 arquivos `.po` no total). **9 apps não têm `translations/`** (M5UnitTest, Maps, MidiController, MystifySpiDemo, Neatvi, Rcc700, SatelliteTracker, TamaTac, Xcc700) — nestes os textos permanecem hardcoded. Exemplo: `FlowAPP_Hub/Apps/Maps/main/Source/ui/SettingsList.cpp` usa `list.add("Pointer speed", ...)` literal, sem `tr()`.

### 3.3 Placeholders, escapes e variações entre apps

Os `.po` preservam os formatos printf nos dois lados. Exemplos reais:

```po
# FlowAPP_Hub/Apps/TodoList/translations/pt-BR.po (linhas 17-21)
msgid "Delete \"%s\" and its %u task(s)?"
msgstr "Excluir \"%s\" e suas %u tarefa(s)?"

msgid "Delete \"%s\"?"
msgstr "Excluir \"%s\"?"
```

```po
# FlowAPP_Hub/Apps/Calendar/translations/pt-BR.po (linhas 50 e 107, 134)
msgid "CalDAV server returned HTTP %d."
msgid "Downloaded %zu calendar events."
msgid "Loaded %zu cached events. Sync to update."
```

```po
# FlowAPP_Hub/Apps/GPIO/translations/pt-BR.po (linhas 5, 14, 17, 32)
msgid "%u changes, %u s ago"
msgid "Every %s"
msgid "GPIO %u: %s"
msgid "Shows %s"
```

Convenções de escape observadas:

- **Aspas duplas literais** dentro do texto: `\"` (ex.: `Delete \"%s\"...` no TodoList).
- **Quebra de linha**: `\n` (ex.: `Max %s\nAvg %s` no GpsViewer; as listas do Screensaver em `tr_noop`).
- **Percentual literal** (sem conversão): aparece como `%` simples, ex.: `msgid "Sensitivity (%)"` em `FlowAPP_Hub/Apps/AirMouse/translations/pt-BR.po` (linha 44).

Tipos de placeholder encontrados nos apps: `%s`, `%u`, `%d`, `%zu`, `%lu`, `%02d` (GpsViewer `Rise %02d:%02d`), `%d°` (GpsViewer `Course %d° %s`).

### 3.4 Variação de densidade de strings entre apps

A quantidade e a complexidade variam muito:

- **HelloWorld**: 2 strings (`Hello World`, `Hello, world!`).
- **TodoList**: ~26 strings, com placeholders `%s`/`%u`.
- **Calendar**: dezenas de strings, incluindo datas (`tr_noop` de dias/meses), `%d`, `%zu`, `%s`.
- **GpsViewer**: o mais denso em formato (`%02d:%02d`, `%d`, `%lu`, `\n`, etc.).
- **AirMouse / Diceware / Snake / GPIO / Tone / EspNowBridge**: strings de UI com formatos variados.

Isso confirma que a regra é uniforme (msgid inglês + msgstr por locale), variando apenas o número de entradas e o uso de placeholders.

---

## 4. Como as traduções são compiladas

### 4.1 O que dizem as fontes do workspace

O comentário do header da biblioteca é a fonte mais direta:

> `translations/<locale>.po`, which **"tt app build" packages as assets/lang/**.

Ou seja: o comando **`tt app build`** empacota os `.po` de `translations/` para a pasta **`assets/lang/`** do pacote do app. É exatamente essa pasta que `app_l10n_open()` resolve via `app_paths_get_assets_path(app_id, "lang", ...)`.

Para **novos textos** (extração do template), o README indica:

> `tt app translations` writes `translations/messages.pot`, the template for a new language.

### 4.2 Onde fica a lógica de compilação

A lógica de compilar `.po` → catálogo binário está no **SDK**, não neste repositório:

- `FlowAPP_Hub/tt.py` é um *wrapper* que apenas localiza e executa as ferramentas do SDK (`tt <comando>` roda `<comando>.py` de `sdk/<version>/tools/`). Ele **não contém** código de tradução (nenhuma ocorrência de `.po`, `msgfmt`, `.tlc`, `translations` além da limpeza da variável `TT_LOCAL` na linha 485).
- O `FLOWLAB_SDK_PATH` está **vazio** no ambiente atual, e não há cache em `~/.flowlab` nesta máquina, então o módulo `localisation-module` (headers `localisation/localisation.h`/`tr.h` e o comando `app` do SDK) **não está disponível para inspeção aqui**.
- Não há arquivos `.pot` nem `.tlc` commitados no repositório — eles são gerados sob demanda pelos comandos do SDK.

> Transparência sobre `.tlc`: a extensão exata do catálogo compilado (`.tlc`) só aparece documentada, neste workspace, no README do próprio app-alvo CelulaCarga — que está fora do escopo desta análise. As fontes gerais (header/README da biblioteca) referem-se apenas ao diretório `assets/lang/`. Portanto, registro aqui a referência confiável como "compila para `assets/lang/`" e aponto que o nome/extensão do catálogo é definido pelo comando `app` do SDK.

### 4.3 Integração no build (CMake)

Cada app inclui a biblioteca no componente. Padrão mínimo (HelloWorld):

```cmake
# FlowAPP_Hub/Apps/HelloWorld/main/CMakeLists.txt (arquivo inteiro)
include("$ENV{FLOWLAB_SDK_PATH}/FlowLABSDK.cmake")

file(GLOB_RECURSE SOURCE_FILES Source/*.c*)
set(L10N_DIR ../../../Libraries/AppLocalisation)

tactility_component_register(
    SRCS ${SOURCE_FILES} ${L10N_DIR}/Source/AppLocalisation.c
    INCLUDE_DIRS ${L10N_DIR}/Include $ENV{FLOWLAB_SDK_PATH}/Modules/localisation-module/include
    REQUIRES localisation-module
)
```

Variação recomendada na documentação de troubleshooting (Calculator) — **remover o include redundante do SDK**, porque `REQUIRES localisation-module` já exporta o include público:

```cmake
# FlowAPP_Hub/Documentation/build-windows-troubleshooting.md (linhas 68-72)
tactility_component_register(
    SRCS ${SOURCE_FILES} ${L10N_DIR}/Source/AppLocalisation.c
    INCLUDE_DIRS "${L10N_DIR}/Include"
    REQUIRES localisation-module
)
```

Motivo (mesma doc, linhas 59-60): o `cmake_parse_arguments` re-parseia os argumentos e `C:\Users` vira escape inválido `\U` quando `$ENV{FLOWLAB_SDK_PATH}` é embutido no `INCLUDE_DIRS`. A verificação esperada é:

```
# build-windows-troubleshooting.md (linhas 97-98)
__component_set_property(___idf_main REQUIRES "TactilitySDK;localisation-module")
__component_set_property(___idf_main INCLUDE_DIRS "../../../Libraries/AppLocalisation/Include")
```

---

## 5. Convenção e passo a passo para adicionar textos traduzíveis

### 5.1 Convenção (resumo normativo)

1. **`msgid` em inglês**; tradução só no `msgstr` de cada `translations/<locale>.po`.
2. **Fallback = msgid**: sem catálogo (ou sem a chave) o app mostra o inglês.
3. **`tr("...")`** para textos exibidos diretamente; **`tr_noop("...")`** para textos em tabelas/constantes, aplicando `tr(...)` no ponto de exibição.
4. **`app_l10n_open("<id>")` / `app_l10n_close()`** (C) ou **`AppL10nScope l10n("<id>")`** (C++, primeira variável de `main()`); o `<id>` deve ser o `id`/`app.0.id` do `manifest.properties` (`flowlab.<app>`).
5. **Placeholders printf (`%s %u %d %zu ...`) iguais** no `msgid` e no `msgstr`; escapas com `\"` e `\n`.
6. **8 locales** por app localizado (`de-DE`, `es-ES`, `fr-FR`, `ja-JP`, `ko-KR`, `pt-BR`, `zh-CN`, `zh-TW`).
7. Textos do **catálogo/manifesto** (nome e descrição do app) **não** passam pelos `.po` — são únicos e, hoje, em pt-BR (ver `FlowAPP_Hub/Documentation/publish-app.md`, linhas 222-223).

### 5.2 Passo a passo

1. **Escrever o texto no código** com `tr("Novo texto")` (ou `tr_noop("...")` + `tr(...)` para tabelas). Não usar strings literais em widgets.
2. **Regenerar o template**: rodar `tt app translations` (gera/atualiza `translations/messages.pot` com os `msgid` extraídos).
3. **Propagar para os 8 locales**: mesclar o `.pot` em cada `translations/<locale>.po` (novas entradas entram com `msgstr ""`).
4. **Preencher os `msgstr`** em cada idioma, preservando placeholders e escapes. Se um idioma não tiver tradução pronta, deixar `msgstr ""` (o app cai no `msgid`).
5. **Rebuild/pack**: `tt app build`, que empacota os `.po` em `assets/lang/` para o pacote.
6. **Testar o fallback**: simular um locale sem catálogo e conferir que o inglês aparece (e não string vazia/quebrada).

---

## Recomendações para o app CelulaCarga

1. **Adotar o padrão RAII `AppL10nScope` como primeira linha de `main()`** (como MediaKeys/GpsViewer) ou o par `app_l10n_open("flowlab.celulacarga")`/`app_l10n_close()` (como HelloWorld/Clock). O ID passado **deve casar** com `id`/`app.0.id` do `manifest.properties` do CelulaCarga — caso contrário `app_paths_get_assets_path` não acha o `assets/lang` e o app fica sempre em inglês.

2. **Marcar todos os rótulos visíveis com `tr()`** — títulos de telas, botões, unidades de medida, estados e mensagens de erro. Para listas de opções (ex.: unidades, modos de leitura) usar `tr_noop("...")` na tabela e `tr(...)` na exibição, como fazem Screensaver, Calendar (dias/meses) e Tone.

3. **Criar/atualizar `translations/pt-BR.po` com prioridade** (textos de medição, tara, calibração, status da célula de carga) e replicar os mesmos `msgid` nos outros 7 locales (`de-DE`, `es-ES`, `fr-FR`, `ja-JP`, `ko-KR`, `zh-CN`, `zh-TW`) — mesmo que inicialmente com `msgstr ""` (fallback para o inglês). Manter `msgid` em inglês e **nunca** colocar o texto em pt-BR dentro do `tr()`.

4. **Preservar placeholders e escapes nos `msgstr`**: se uma medida for exibida via `lv_label_set_text_fmt(tr("Peso: %.1f g"), value)`, o `msgstr` precisa manter o mesmo `%.1f` (e `g`/`kg` conforme a unidade). Cuidado com `\"`, `\n` e com `%` literal (usar `%%` apenas se o texto passar por `printf` com mais de um argumento).

5. **Executar o fluxo completo de extração/empacotamento**: `tt app translations` (template), mesclar no `.po`, preencher `msgstr`, `tt app build` (gera `assets/lang/`). Validar no dispositivo que a troca de idioma reflete no app e que o fallback mostra inglês quando o locale não tem catálogo.

6. **Não traduzir nome/descrição pelo `.po`**: a descrição curta/longa do catálogo (manifesto) é única e não passa pelo sistema de localização (conforme `publish-app.md`, linhas 222-223). Textos traduzíveis são **apenas** os que estão dentro do app via `tr()`.

# Publicar um app no FlowApp Hub

Passo a passo do que funcionou para o **Calculator** (v33, SDK 0.8.0-dev, ESP32-P4), na ordem em que as coisas
precisam acontecer. Use como receita para o próximo app.

## Como o aparelho encontra o app

O `tt.py` aponta o catálogo para o repositório:

```
https://raw.githubusercontent.com/eduardoludgero/FlowLAB-OS/main/hub
```

O hub lê a lista da sua arquitetura em `hub/apps/<sdk>/list-<arch>-<pagina>.json`, e dessa lista tira o id de cada
app. Com o id, baixa o `<id>.json` (detalhes), os ícones e o pacote `<id>-<versao>.app`. Publicar é **commitar esses
arquivos em `main`**: não existe upload separado.

| Arquivo em `hub/apps/0.8.0/` | Papel |
|---|---|
| `list-esp32p4-1.json` | catálogo da arquitetura (até 20 apps por página, depois `list-esp32p4-2.json`…) |
| `<id>.json` | detalhes do app: versão, plataformas, nome do pacote |
| `<id>-<code>.app` | o pacote em si (tar com `manifest.properties`, ícones, assets, `bin/<arch>/<binário>`) |
| `<id>-<code>-icon.svg` / `-icon-mono.svg` | ícones, com a versão no nome para o cache não confundir |

A pasta é a **versão do SDK** do aparelho (`0.8.0`). O `manifest.properties` diz `target.sdk=0.8.0-dev`, mas o
AppPublisher remove o sufixo `-dev`; por isso a pasta não tem `-dev`.

## Passo a passo

### 1. Subir a versão no manifesto

Em `FlowAPP_Hub/Apps/<App>/manifest.properties`:

```properties
version.name=0.30.3   # aparece na interface; mude sempre que publicar
version.code=33       # inteiro; é o que decide se o hub oferece atualização
```

O `version.code` **precisa** ser maior que o publicado, senão o aparelho não vê novidade. Confira também
`target.sdk` (a pasta do catálogo) e `target.platforms` (deve listar só o que o pacote realmente contém — o
Calculator declara `esp32p4` porque o `.app` só traz `bin/esp32p4`).

### 2. Compilar

```powershell
cd "C:\Users\Eduardo Ludgero\FlowLAB OS Configs\FlowLAB-OS\FlowAPP_Hub"
build.cmd Calculator esp32p4
```

Saída esperada: `✅ Building esp32p4 ELF` e `✅ Building package with ['esp32p4']`, com o pacote em
`Apps/Calculator/build/flowlab.calculator.app`.

### 3. Conferir o binário antes de publicar

```powershell
# ISA sem bitmanip (a placa é P4 eco2, rev < 3)
Get-Content Apps\Calculator\build\cmake-build-esp32p4\toolchain\cflags
# esperado: -march=rv32imafc_zicsr_zifencei_zaamo_zalrsc_xesploop_xespv2p1

# 0 instruções Zba e 0 da palavra que falhava
powershell -File Scripts\check-elf-isa.ps1
```

Esse passo existe porque o mesmo app já foi publicado com bitmanip e reiniciava no `=` na placa. Se o `cflags` tiver
um `b` depois de `imafc`, pare e veja a seção 3 do
[build-windows-troubleshooting.md](build-windows-troubleshooting.md#3-guru-meditation--illegal-instruction-ao-calcular).

### 4. Copiar o pacote para o catálogo

```powershell
$app  = "flowlab.calculator"
$code = 33
Copy-Item "Apps\Calculator\build\$app.app" "..\hub\apps\0.8.0\$app-$code.app"
```

O nome **tem** que ser `<id>-<version.code>.app`, igual ao campo `file` do `<id>.json`.

### 5. Copiar os ícones

Os ícones do catálogo são cópia direta dos ícones do app, renomeados com a versão:

```powershell
Copy-Item "Apps\Calculator\icon.svg"      "..\hub\apps\0.8.0\$app-$code-icon.svg"
Copy-Item "Apps\Calculator\icon_mono.svg" "..\hub\apps\0.8.0\$app-$code-icon-mono.svg"
```

Já existiam para a v32; o `Get-FileHash` confirmou que são idênticos aos do app.

### 6. Atualizar o `<id>.json`

```json
{
  "appId": "flowlab.calculator",
  "appVersionName": "0.30.3",
  "appVersionCode": 33,
  "appName": "Calculator",
  "appDescription": "Calculadora básica com teclado na tela para contas do dia a dia. Funciona com toque e com teclado.",
  "shortDescription": "Calculadora simples",
  "targetSdk": "0.8.0-dev",
  "targetPlatforms": ["esp32p4"],
  "requiresDeviceId": [],
  "requiresRam": 0,
  "file": "flowlab.calculator-33.app"
}
```

Tem que bater com o `manifest.properties` **de dentro do pacote**: nome, código, `targetPlatforms` e `file`. Se você
mudar o manifesto, recompile antes de publicar (o `.app` carrega uma cópia do manifesto).

### 7. Atualizar a lista da arquitetura

`hub/apps/0.8.0/list-esp32p4-1.json`:

```json
{
  "page": 1,
  "pageCount": 1,
  "appCount": 1,
  "apps": [
    { "id": "flowlab.calculator", "name": "Calculator", "version": 33, "description": "Calculadora simples" }
  ]
}
```

`version` é o `version.code`. Acima de 20 apps, o AppPublisher pagina em `list-esp32p4-2.json` e ajusta
`pageCount`/`appCount`; mantendo o mesmo nome de arquivo por página, o aparelho encontra as próximas.

### 8. Commitar e enviar

```powershell
git add FlowAPP_Hub/Apps/Calculator/manifest.properties hub/apps/0.8.0
git commit -m "hub: Calculator 0.30.3 (v33) para esp32p4"
git push origin main
```

O `raw.githubusercontent.com` pode continuar servindo a versão antiga por alguns minutos (cache). Logo depois do
push, o hub do aparelho ainda pode estar com o catálogo velho: force um refresh nele (seção
[Se o app não aparecer no hub](#se-o-app-não-aparecer-no-hub)).

### 9. Testar no aparelho

No **FlowApp Hub** do P4, use a ação de **atualizar/refresh** (reabrir a tela não baixa o catálogo de novo), depois
instale/atualize o app. Teste o caminho que quebrava antes (no Calculator, uma conta com `=`), porque é ali que o
bitmanip aparecia.

## Se o app não aparecer no hub

Aconteceu com o CelulaCarga: GitHub servindo a lista com 4 apps (conferido), e o hub do aparelho ainda com 3.

**Causa**: o catálogo é baixado e **guardado no aparelho**; ele só é substituído por um refresh bem-sucedido, e um
refresh que falha mantém o catálogo anterior. Reabrir o app do hub não força o download.

Diagnóstico, nesta ordem:

1. **Servidor** — abra a URL da lista com um parâmetro qualquer, para furar o cache, e confira o `appCount`:
   ```
   https://raw.githubusercontent.com/eduardoludgero/FlowLAB-OS/main/hub/apps/0.8.0/list-esp32p4-1.json?cachebust=<commit>
   ```
   Também vale conferir que `<id>.json`, `<id>-<code>.app` e os dois ícones respondem 200.

2. **Aparelho** — force o refresh e veja o que ele pensa do app:
   ```
   apphub refresh
   apphub search <id>
   apphub info <id>
   ```
   O `info` mostra a versão do catálogo e `compatible: true/false`.

3. **Se `compatible: false`**, o problema é metadado do `<id>.json`, não cache: `targetPlatforms` (tem que conter
   `esp32p4`), `targetSdk` (comparado **sem** o sufixo `-dev`), `requiresRam` (`0` = sem exigência) e
   `requiresDeviceId` (vazio = qualquer aparelho).

O que o firmware faz, para não confundir com cache do GitHub (módulo `app-hub-module`):

- A URL da página é `<base>/<versão>/list-<plataforma>-<página>.json` — hoje `.../0.8.0/list-esp32p4-1.json`.
- O catálogo fica no diretório de dados do serviço e continua disponível offline depois do primeiro refresh.
- Refresh que falha mantém o catálogo anterior.
- Com mais de um repositório cadastrado, vale o app do primeiro repositório da lista.

## Checklist

| # | Item | Como conferir |
|---|---|---|
| 1 | `version.code` maior | `manifest.properties` |
| 2 | Build ok | `build.cmd <App> esp32p4` sem `❌` |
| 3 | ISA sem `b` | `toolchain\cflags` |
| 4 | 0 bitmanip | `Scripts\check-elf-isa.ps1` |
| 5 | `.app` no catálogo com o nome certo | `<id>-<code>.app` |
| 6 | Ícones `-<code>` presentes | `hub/apps/0.8.0/` |
| 7 | `<id>.json` bate com o pacote | `tar -xOf ... manifest.properties` |
| 8 | Lista com `version` novo | `list-esp32p4-1.json` |
| 9 | Push em `main` | `git log origin/main -1` |
| 10 | Refresh no aparelho | `apphub refresh` (reabrir a tela não baixa o catálogo) |
| 11 | Instalação no aparelho | FlowApp Hub no P4 |

## Alternativa: usar o AppPublisher

O repositório já tem o [TactilityAppPublisher](../TactilityAppPublisher/README.md) como submódulo. Ele faz o
empacotamento do catálogo (renomeia o `.app`, gera `<id>.json`, ícones e as listas):

```powershell
python FlowAPP_Hub\TactilityAppPublisher\apppublisher.py release <pasta com os .app>
python FlowAPP_Hub\TactilityAppPublisher\apppublisher.py publish pages <pasta> --sdk 0.8.0 --out <site>
```

O que ele gera a mais que o catálogo atual: `apps.json`, `index.json`, `list_<pagina>.json` e as listas das
plataformas de simulador (`linux-x86_64`, `macos-arm64`, …). Como o hub hoje funciona com a lista por arquitetura e
o `<id>.json`, o fluxo manual acima foi o usado na v32; se quiser adotar o AppPublisher, compare a saída com esses
arquivos antes de trocar (e note que ele exige `description.short` com no máximo 32 caracteres e roda dentro do
repositório Git, porque grava o commit de origem).

## Armadilhas que já custaram tempo

- **Build parando antes de compilar**: `IDF_TOOLS_PATH` e o `constraints` do ESP-IDF — seção 4 do
  [build-windows-troubleshooting.md](build-windows-troubleshooting.md#4-tool--has-no-installed-versions-na-ativação-do-esp-idf).
- **SDK reinstalada** (`tt update-sdk`): volta a compilar com bitmanip e o app reinicia na placa — confira o passo 3
  sempre.
- **Manifesto mudou, pacote não**: o `.app` guarda uma cópia do manifesto; recompile depois de mexer nele.
- **Versão que não aparece**: quase sempre `version.code` igual ao publicado, `file` do `<id>.json` diferente do
  nome real do `.app`, ou o catálogo do aparelho sem refresh — inclusive para app novo, que não aparece só por ter
  sido publicado. O `apphub info <id>` diz qual dos casos é.
- **Descrição do app**: o catálogo tem **uma** descrição (`description`/`description.short` do manifesto), sem
  variantes por idioma; todas estão em pt-BR. As traduções em `translations/*.po` valem só para textos dentro do app.

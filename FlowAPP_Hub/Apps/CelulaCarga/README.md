# CelulaCarga

App da célula de carga do FlowLAB OS. Estado atual (0.13.0):

- **Modo aluno**: pede o e-mail do aluno e depois abre a seleção de ensaio; o CSV herda o e-mail (sem `@`).
- **Modo professor**: controle total; também pede o e-mail do aluno no início. O CSV continua nomeado `professor_<data>`.
- **Botões com imagem**: só os ensaios **Tração** e **Flexão** estão ativos no app. Os demais `.svg`
  de `assets/btns_essays` continuam na pasta, mas não viram botões; o rótulo de cada botão ativo vem
  do próprio nome do arquivo. Na tela de escolha as imagens e os botões são exibidos em 1,5x o tamanho original.
  A grade se ajusta à quantidade de imagens (4 colunas no retrato, 7 na paisagem).
- **Curva própria por ensaio**: os perfis de curva de todos os 12 ensaios continuam em
  `main/Source/Assays.cpp`, mas apenas Tração e Flexão ficam disponíveis na interface.
- **Duração do ensaio**: a aquisição simulada termina sozinha em `RUN_DURATION_SEC` (5 s), fechando o CSV. Em aquisição real, o limite de segurança é o campo **Tempo máximo de teste** (padrão **10 min**) da aba Célula de Carga.
- **Movimento automático do motor**: ao pressionar **Iniciar ensaio**, o app também manda o motor girar na direção escolhida no campo **Motor direction** do ensaio. O motor para ao fim do ensaio, ao pressionar o botão de parar, ao sair da tela ou na emergência. A direção é configurável por ensaio (Subir/Descer); a escolha automática por tipo de ensaio pode substituir esse campo depois.
- **Critério de parada configurável**: tempo, força, deslocamento ou **ruptura**. Em ruptura, o app
  acompanha o pico de força e encerra quando ela cai um percentual configurável (padrão 25%) e
  permanece abaixo por um tempo de confirmação (padrão 150 ms); uma força mínima de pico
  (padrão 50 N) evita disparos em ruído ou com a célula descarregada. Os campos de confirmação e
  força mínima aparecem na configuração apenas quando o método Ruptura é selecionado.
- **Deslocamento real pelo motor**: se a calibração `mm/volta` foi feita na aba Driver Motor, o
  gráfico e o critério de parada por deslocamento usam a distância calculada pelas voltas/pulsos do
  motor durante o ensaio. Sem calibração, o eixo X continua sendo o tempo normalizado da simulação.
- **Tara**: em aquisição real, o primeiro `raw` válido depois de iniciar o ensaio vira a tara
  (`tareRaw_`); não é uma calibração de bancada, apenas o zero daquele ensaio.
- **Configuração persistente por ensaio**: critério de parada, valor do critério, forma/dimensões e
  os demais campos ficam gravados em `Preferences` (`assay.properties`). As configurações são
  pré-carregadas na task do app na inicialização, então abrir um ensaio na task LVGL não acessa
  flash. Ao voltar a Tração ou Flexão, cada ensaio usa a sua própria configuração; alterar um não
  altera o outro.
- **Relatório do modo professor**: o CSV traz um cabeçalho com a célula de carga ativa (capacidade,
  mV/V e N/count), o critério de parada completo, o corpo de prova e as medidas, e colunas com os
  resultados das equações: em tração, área, tensão, deformação e módulo de elasticidade; em flexão,
  inércia, distância da fibra externa, momento fletor, tensão de flexão e módulo de elasticidade.
  O campo **Comprimento inicial (mm)** aparece só no modo professor e alimenta a deformação de
  tração.
- **Cabeçalho no modo aluno**: o CSV do aluno recebe o mesmo cabeçalho de identificação (célula,
  critério de parada, corpo de prova e medidas), mas mantém somente as colunas de tempo, força e
  deslocamento, sem o bloco de geometria e sem os resultados das equações.
- **Gráfico** Deformação (mm) no eixo X e Força (N) no eixo Y, com escalas numéricas e legendas nos dois eixos, desenhado com a lib `gfx` (fora do LVGL), atualizado a **24 FPS**, com no máximo **60 pontos/s** (2,5 pontos por frame), ocupando ~45% da altura do conteúdo.
- **Driver Motor**: aba própria na engrenagem, com botões SVG **Subir**, **Descer** (pressão
  contínua) e **Emergência**. O motor usa GPIO02 como ENABLE do driver (relé de 24 V; ao desabilitar,
  o driver aciona o freio), GPIO03 como direção (opto) e GPIO04 como clock de pulso pelo LEDC em
  **50% de duty**. A frequência do pulso é ajustável de **1 Hz a 200 kHz** (limite da entrada
  single-ended do T3D; a diferencial suporta 500 kHz). A tela mostra
  `RPM = frequência × 60 / pulsos por volta` e permite calibrar o deslocamento: após girar X voltas,
  informa-se o deslocamento medido em mm e o app salva `mm/volta` em `motor.properties`.
  As polaridades assumidas no código são ENABLE ativo em alto e DIR alto = Subir; se o relé ou o
  opto estiverem invertidos na ligação, ajuste as constantes em `MotorControl.cpp`.
  O canal LEDC é habilitado uma vez por sessão; parar o motor coloca o duty em 0%, evitando que o
  driver PWM reserve GPIO04 repetidamente a cada acionamento. Os botões **Subir**, **Descer** e
  **Emergência** também aparecem centralizados abaixo do gráfico na tela do ensaio; **Subir/Descer**
  ficam desabilitados enquanto o teste está rodando. O botão de emergência para o motor e também
  encerra o ensaio em andamento. Ao iniciar um ensaio, o motor gira automaticamente na direção
  configurada no campo **Motor direction** do ensaio.
- **Leitura real do ADS1261** por SPI bit-bang nos GPIOs 28–33, a ~100 kHz; se o ID não responder,
  o app registra o motivo e volta para a curva simulada.
- **Combobox** com as taxas **válidas** do ADS1261 (2,5–1200 S/s) e **gravação CSV** (`;`) iniciada pelo botão "Iniciar ensaio...".
- **Envio automático por e-mail**: ao terminar o ensaio, o CSV é anexado e enviado ao e-mail informado, via um Web App do Google Apps Script. A engrenagem da tela inicial abre a configuração do `SHARED_SECRET`.

## ADS1261

| Sinal | GPIO |
|---|---|
| SCLK | 28 |
| MOSI | 29 |
| DRDY | 30 |
| MISO | 31 |
| RESET | 32 |
| CS | 33 |

| Entrada analógica | Ligação |
|---|---|
| AIN0 | +Sense / REFP0 |
| AIN1 | −Sense / REFN0 |
| AIN6 | +Signal |
| AIN7 | −Signal |

O driver faz um reset por hardware, lê o registrador de ID (`0x00`; ADS1261 = `0x8x`, ADS1260 = `0xAx`)
e configura: **taxa selecionada no combo (padrão 20 SPS), SINC4 até 100 SPS e SINC1 em 400/1200 SPS,
referência externa diferencial em AIN0/AIN1, ganho 128, sinal diferencial em AIN6/AIN7**. A taxa é
escrita em `MODE0` e relida; o log mostra o valor efetivo (`ADS1261 rate: requested ... -> ...`).
Valores fora da lista (ex.: 800 SPS) são mapeados para a taxa válida mais próxima com um aviso.
A leitura é feita por software (bit-bang) para ficar perto de 100 kHz, mais tolerante a cabo flat do que
o barramento I2C de 400 kHz. Só a **primeira** amostra espera o DRDY; depois a leitura é não bloqueante
e repete o último valor enquanto o ADC ainda converte. O laço de leitura fica entre **20 e 60 SPS**:
o ADS continua na taxa configurada, mas o gráfico consome no máximo 60 pontos/s (2,5 por frame a 24 FPS).
O log mostra `ADS1261 ID register = ...`, `ADS1261 ready...` e amostras `raw = ... counts` a cada
~10 leituras. Se a detecção falhar, o app continua com a curva simulada e registra
`ADS1261 unavailable; using simulated curve`.

### Chave 4/6 fios

| Posição | AIN0 / AIN1 | Modo |
|---|---|---|
| **1** | +Sense/REFP0 em **5 V**, −Sense/REFN0 em **GND** | **4 fios** — referência fixa de 5 V |
| **2** | deixa a referência fixa flutuando; AIN0/AIN1 vêm do **sense da célula** | **6 fios** — referência ratiométrica |

O driver usa a mesma configuração nos dois modos: sinal em **AIN6/AIN7**, referência externa em
**AIN0/AIN1**, ganho **128**. A tensão de excitação máxima é **5 V**; o AVDD do ADS1261 também precisa
ser 5 V para a referência de 5 V da posição 1. Cada célula cadastrada na aba **Célula de Carga** da
engrenagem tem capacidade (kg) e sensibilidade (mV/V), guardadas em `Preferences` (`cell.properties`).
A conversão usa excitação/referência de 5 V, ganho 128 e 2^23 códigos:
`N_por_count = capacidade_kg * 9,80665 / (sensibilidade_mV/V / 1000 * 5 V * 128 / 5 V * 2^23)`.
A calibração fina contra um dinamômetro/referência continua para uma próxima etapa.

### Modo bring-up do gráfico

Enquanto o canal de deformação não está ligado, o primeiro `raw` válido vira **tare** e o gráfico usa:

- **X:** tempo normalizado pela duração do ensaio (não é deformação real). Se o motor tiver
  calibração `mm/volta` e estiver sendo comandado pelo ensaio, o app substitui esse X pelo
  deslocamento calculado das voltas do motor;
- **Y:** `(raw - tare) * N_por_count`, com o perfil da célula ativa.

O rótulo **Force** mostra também o `ADC` em counts. O log registra `bring-up tare: raw=...` e
`bring-up plot: X=time...` no início do ensaio. Para a calibração real, basta trocar a escala e
passar a preencher `displacementMm` com o canal de deformação.

## E-mail

O CSV é enviado automaticamente quando o ensaio termina (ou é parado). O app usa um **Web App do
Google Apps Script** (`tools/email_relay.gs`) como relay: o P4 faz um POST HTTPS com o CSV em base64 e
o script chama `MailApp.sendEmail` com o anexo. A URL do Web App fica em `EmailConfig.h`; o único
segredo no aparelho é o `SHARED_SECRET`, guardado em `Preferences` (`email.properties`) e configurado
pela **engrenagem da tela inicial** (a tela pede apenas o segredo).

- O e-mail é pedido nos **dois modos**; no modo professor ele é o destinatário do CSV.
- O envio roda em uma task própria (`EmailSender`) e não bloqueia a LVGL.
- `Sending email...`, `Email sent`, `Email failed` e `Email not configured` aparecem no rodapé.
- O relay valida o destinatário e o `SHARED_SECRET`; a URL e o segredo precisam ser os mesmos do
  deployment. A senha do Gmail não é usada no aparelho.
- O segredo fica em texto no arquivo de Preferences; proteja o cartão SD e troque o segredo se ele
  vazar. A URL do Web App é pública, mas sem o segredo ela não envia e-mail.

Handoff detalhado (configuração, diagnóstico e plano da próxima etapa):
[docs/EMAIL_E_PROXIMOS_PASSOS.md](docs/EMAIL_E_PROXIMOS_PASSOS.md).

## Telas

```
Modo (btns_mode)  →  E-mail (aluno e professor)  →  Ensaio (btns_essays)  →  Ensaio em execução
     ↳ engrenagem: abas [E-mail], [Célula de Carga] e [Driver Motor]
```

A engrenagem abre a tela de configurações em abas: **E-mail** (SHARED_SECRET do relay), **Célula de
Carga** (células cadastradas, capacidade em kg, sensibilidade em mV/V, **Tempo máximo de teste** em
minutos e botão **Cadastrar**) e **Driver Motor**. A lista de células e o tempo máximo ficam salvos
em `cell.properties`, e a célula pode ser alternada pelo combobox.

O ensaio escolhido define o título da barra e a curva desenhada na tela de execução. A interface
mostra apenas Tração e Flexão; os demais arquivos de arte ficam guardados, mas não aparecem como
botões.

## Imagens dos botões

```
assets/
├── btns_essays/   imagens de ensaio; só Tração e Flexão viram botões   (12 arquivos hoje)
└── btns_mode/     1 imagem = 1 botão de modo     (aluno e professor)
```

Regras (implementadas em `main/Source/Assets.cpp`):

1. O app lista a pasta em tempo de execução, mas só cria botões para os ensaios ativos (hoje
   **Tração** e **Flexão**, filtrados em `main/Source/main.cpp`). Soltar um `.svg` novo na pasta não
   basta para ele aparecer: é preciso incluí-lo nesse filtro.
2. O **rótulo é o nome do arquivo**: `Ensaio-de-Tracao.svg` → `Tração`, `Ensaio-de-Tenacidade-a-Fratura.svg`
   → `Tenacidade a Fratura`. O prefixo `Ensaio de ` / `Modo ` é removido, `-` e `_` viram espaço e as
   palavras sem acento da tabela `WORDS` (em `Assets.cpp`) são acentuadas. Nomes fora da tabela
   aparecem como estão.
3. O SVG é rasterizado no aparelho (`lvgl_svg_rasterize_file`) e a margem transparente é recortada.
   O desenho nunca é ampliado: uma arte de 220×280 é desenhada em 220×280, e uma arte menor que a
   caixa fica centralizada.
4. Um **PNG com o mesmo nome** (`Modo_Aluno.png` ao lado de `Modo_Aluno.svg`) tem preferência e é
   decodificado pelo decodificador PNG do firmware. Ele só é necessário quando o SVG tem imagem
   embutida (`<image>`) ou passa de **200 KB** — nesses casos o rasterizador vetorial ignora o JPEG
   e/ou demora segundos e dispara o watchdog. Os avatares de modo atuais são vetoriais (5 KB), então
   **não precisam de PNG**.
5. O fundo branco das imagens de ensaio foi removido: os desenhos ficam soltos sobre o fundo do tema.

Os nomes dos arquivos são a chave: `Modo-Aluno.svg` vira o botão "Aluno" (o prefixo `Modo` sai e o
`-` vira espaço). Cuidado com nomes que só diferem em `-`/`_` (`Modo-Aluno.svg` e `Modo_Aluno.png`
são **dois** botões diferentes).

## Estrutura

```
CelulaCarga/
├── CMakeLists.txt          # projeto IDF: tactility_project_pre/project/post(celulacarga)
├── manifest.properties     # metadados do pacote (id flowlab.celulacarga, versão, plataformas)
├── icon.svg                # ícone colorido
├── icon_mono.svg           # ícone monocromático
├── assets/
│   ├── btns_essays/        # uma imagem por ensaio (o nome do arquivo é o rótulo)
│   ├── btns_mode/          # as imagens de modo aluno/professor
│   └── btns_motor/         # Subir, Descer e Emergência para a aba Driver Motor
├── translations/           # 8 idiomas: de-DE, es-ES, fr-FR, ja-JP, ko-KR, pt-BR, zh-CN, zh-TW
└── main/
    ├── CMakeLists.txt      # fontes + Gfx + AppLocalisation; REQUIRES lvgl/localisation/graphics/esp_driver_ppa
    └── Source/
        ├── main.cpp        # ciclo de vida do app, carrega os botões antes de abrir a janela
        ├── Types.h         # APP_ID, enums (modo/ensaio/tela), Sample, escalas
        ├── AppContext.h    # estado do app (Context) — tudo roda na thread LVGL
        ├── Assets.h/.cpp   # lista as imagens, rasteriza/decodifica e deriva o rótulo do nome
        ├── Layout.h        # métricas da grade de botões (compartilhadas com main.cpp)
        ├── Assays.h/.cpp   # perfil de cada ensaio: escalas, sentido e formato da curva
        ├── AssayConfigStore.h/.cpp  # configuração persistente e independente por ensaio
        ├── LoadCellStore.h/.cpp  # células cadastradas (Preferences) e N por count
        ├── MotorControl.h/.cpp  # GPIOs 02/03/04, PWM do motor, RPM e calibração mm/volta
        ├── SpecimenMath.h/.cpp  # área/inércia e equações de tração e flexão por forma
        ├── TeacherReport.h/.cpp  # cabeçalho e colunas calculadas do CSV do professor
        ├── SensorAds1261.h/.cpp  # driver ADS1261 bit-bang + fallback simulado
        ├── Plot.h/.cpp     # gráfico leve (lib gfx) Força×Deformação, polilinha cronológica
        ├── CsvWriter.h/.cpp # CSV ";" escrito na file_ops_task (nunca na thread LVGL)
        └── Ui.h/.cpp       # telas, navegação e timer de ~30 FPS
```

As imagens são carregadas em `main()`, na thread do app: ler arquivos e rasterizar SVG na thread do
LVGL travaria a interface. Os pixels ficam em PSRAM (`memory_alloc_with_policy`) e são liberados
quando a janela é destruída.

O app é **multilíngue**: os textos usam `tr()` com **msgid em inglês**, e cada `translations/<locale>.po`
traz a tradução. O `tt app build` compila os `.po` para `assets/lang/<locale>.tlc`, e o
`AppLocalisation` abre o catálogo do idioma do sistema — sem `.po` para o idioma, o texto cai no msgid
em inglês. Os rótulos dos ensaios vêm do nome do arquivo, então ficam em português em qualquer idioma.

## Build

```powershell
cd "C:\Users\Eduardo Ludgero\FlowLAB OS Configs\FlowLAB-OS\FlowAPP_Hub"
build.cmd CelulaCarga esp32p4
```

Pacote gerado em `Apps/CelulaCarga/build/flowlab.celulacarga.app`.

Antes de publicar, conferir os símbolos e a ISA (a placa é P4 eco2, rev < 3):

```powershell
python Scripts\check-app-symbols.py Apps\CelulaCarga\build\cmake-build-esp32p4\celulacarga.app.elf `
    --sdk "C:\Users\Eduardo Ludgero\FlowLAB OS\Tactility"
Get-Content Apps\CelulaCarga\build\cmake-build-esp32p4\toolchain\cflags   # sem o "b" em rv32imafc
powershell -File Scripts\check-elf-isa.ps1 -Elf Apps\CelulaCarga\build\cmake-build-esp32p4\celulacarga.app.elf
```

## Versão

Regra combinada: **cada compilação bem-sucedida sobe a numeração** (`version.name` e `version.code`), então o
manifesto já fica preparado para o próximo build. Mudanças significativas podem pular mais de um número.

| build | version.name | version.code |
|---|---|---|
| anterior | 0.06 | 6 |
| 0.2.0 (remodelação visual: botões com imagem) | 0.2.0 | 7 |
| 0.2.1 (clique dos botões, tamanhos fixos, logs) | 0.2.1 | 8 |
| 0.2.2 (medição de layout, borda de depuração) | 0.2.2 | 9 |
| 0.2.3 (grade pelo conteúdo, arte sem recorte) | 0.2.3 | 10 |
| 0.2.4 (altura da linha, limite de SVG, PNGs dos modos) | 0.2.4 | 11 |
| 0.2.5 (rótulos com a fonte do subtítulo, brancos no tema escuro) | 0.2.5 | 12 |
| 0.2.6 (avatares vetoriais 220×280, sem PNG) | 0.2.6 | 13 |
| 0.2.7 (grade de 4 colunas no retrato, rótulos sem quebra) | 0.2.7 | 14 |
| 0.2.8 (margem do tema zerada: 4 colunas de fato no retrato) | 0.2.8 | 15 |
| 0.2.9 (logs de depuração dos botões removidos) | 0.2.9 | 16 |
| 0.3.0 (curva por ensaio, gráfico pela metade, ensaio de 5 s) | 0.3.0 | 17 |
| 0.3.1 (30 px entre os botões de modo) | 0.3.1 | 18 |
| 0.3.2 (curva desenhada como polilinha cronológica, sem preenchimento) | 0.3.2 | 19 |
| 0.3.3 (eixos com escalas numéricas, X = deslocamento, legendas por eixo) | 0.3.3 | 20 |
| 0.3.4 (escalas em dobro, sem moldura, modos com 150 px e alinhados pela base) | 0.3.4 | 21 |
| 0.3.5 (curva a 10 FPS e tempo por etapa do timer) | 0.3.5 | 22 |
| 0.3.6 (rótulos herdam a cor do tema — escuro ficou azul, incorreto) | 0.3.6 | 23 |
| 0.3.7 (rótulos com cor fixa: branco no escuro, preto no claro) | 0.3.7 | 24 |
| 0.4.0 (tela de configuração do ensaio: parada por tempo/força/deslocamento, corpo de prova e área) | 0.4.0 | 25 |
| 0.4.1 (config em coluna com a arte do ensaio; dimensões conforme a forma) | 0.4.1 | 26 |
| 0.4.2 (arte central 100% + combos nos dois lados, paisagem/retrato) | 0.4.2 | 27 |
| 0.4.3 (combos com largura do texto, ancorados a 10 px da imagem) | 0.4.3 | 28 |
| 0.4.4 (imagem em dobro na paisagem; retrato com imagem original) | 0.4.4 | 29 |
| 0.4.5 (retrato também com imagem central e combos nos dois lados) | 0.4.5 | 30 |
| 0.4.6 (dimensões do corpo de prova digitadas em campo numérico) | 0.4.6 | 31 |
| 0.4.7 (teclado numérico nos campos de medida; e-mail volta ao texto) | 0.4.7 | 32 |
| 0.4.8 (ADS1261 real por bit-bang, ID e fallback simulado) | 0.4.8 | 33 |
| 0.4.9 (bring-up: tare, X=tempo, Y=(raw-tare)*0,1 N, ADC no rótulo) | 0.4.9 | 34 |
| 0.5.0 (sinal AIN6/AIN7 e referência externa AIN0/AIN1, 4/6 fios) | 0.5.0 | 35 |
| 0.5.1 (taxa SPS real no MODE0, lista válida até 1200 SPS) | 0.5.1 | 36 |
| 0.5.2 (gráfico a 24 FPS limitado a 60 pontos/s) | 0.5.2 | 37 |
| 0.5.3 (leitura não bloqueante após a primeira amostra) | 0.5.3 | 38 |
| 0.6.0 (e-mail obrigatório nos dois modos, envio automático do CSV e tela do SHARED_SECRET) | 0.6.0 | 39 |
| 0.6.1 (redirect 302 do Apps Script tratado como envio concluído, timeout maior) | 0.6.1 | 40 |
| 0.6.2 (somente Tração e Flexão ativos; demais imagens mantidas sem botão) | 0.6.2 | 41 |
| 0.7.0 (critério de parada por ruptura: queda do pico, confirmação e força mínima) | 0.7.0 | 42 |
| 0.8.0 (engrenagem em abas: e-mail e cadastro de células de carga com capacidade e mV/V) | 0.8.0 | 43 |
| 0.9.0 (configuração persistente e independente por ensaio) | 0.9.0 | 44 |
| 0.9.1 (botões de escolha de ensaio menores: 75% do tamanho original) | 0.9.1 | 45 |
| 0.10.0 (equações de tração/flexão e cabeçalho ampliado no CSV do modo professor) | 0.10.0 | 46 |
| 0.11.0 (cabeçalho no CSV do aluno, botões de escolha de ensaio em 1,5x) | 0.11.0 | 47 |
| 0.12.0 (aba Driver Motor: ENABLE/direção/clock, PWM, RPM, calibração e emergência) | 0.12.0 | 48 |
| 0.12.1 (layout do Driver Motor e GPIO04 do LEDC sem re-reserva a cada acionamento) | 0.12.1 | 49 |
| 0.12.2 (imagens da escolha de ensaio também em 1,5x) | 0.12.2 | 50 |
| 0.12.3 (configurações de ensaio pré-carregadas na task do app, sem flash na LVGL) | 0.12.3 | 51 |
| 0.12.4 (botões do motor abaixo do gráfico no ensaio; Subir/Descer desabilitados durante o teste) | 0.12.4 | 52 |
| 0.13.0 (motor automático no ensaio, tempo máximo de 10 min, deslocamento pela calibração mm/volta) | 0.13.0 | 53 |

## Publicação no FlowApp Hub

A instalação é sempre pelo **FlowApp Hub** (não por USB). Para publicar, seguir
[publish-app.md](../../Documentation/publish-app.md): copiar o `.app` como
`hub/apps/0.8.0/flowlab.celulacarga-<code>.app`, os dois ícones renomeados com a versão, criar o
`flowlab.celulacarga.json` e acrescentar a entrada em `list-esp32p4-1.json`.

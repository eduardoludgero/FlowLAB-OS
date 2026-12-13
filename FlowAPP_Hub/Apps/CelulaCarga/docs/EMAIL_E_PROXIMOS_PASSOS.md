# CelulaCarga — e-mail e próximos passos

**Handoff:** 2026-12-12  
**Versão validada:** 0.6.1 (code 40), commit `216bd25`  
**Estado:** envio automático do CSV por e-mail **validado no ESP32-P4**.

---

## 1. O que está pronto

- E-mail obrigatório nos **dois modos** (aluno e professor).
- No modo professor o CSV continua `professor_<data>`; o e-mail informado é o destinatário.
- Ao terminar ou parar o ensaio, o CSV é anexado e enviado automaticamente.
- Tela de configuração do app pedindo **apenas o `SHARED_SECRET`**.
- URL do Web App fixa em `main/Source/EmailConfig.h`.
- Segredo salvo em `Preferences` (`email.properties`), fora do código-fonte.
- Envio em task própria (`EmailSender`), sem bloquear a LVGL.
- Status no rodapé: `Sending email...`, `Email sent`, `Email failed`, `Email not configured`.

### Arquivos principais

| Arquivo | Função |
|---|---|
| `main/Source/EmailConfig.h` | URL do Web App e nome da propriedade do segredo |
| `main/Source/EmailSender.h/.cpp` | Task de envio, HTTPS, JSON, base64, Preferences |
| `main/Source/Ui.cpp` | Tela de settings, e-mail nos dois modos, status e envio no `stopRun` |
| `main/Source/AppContext.h` | `EmailSender`, cache `emailSecretConfigured` |
| `main/Source/main.cpp` | Carrega o segredo no boot e faz `emailSender.stop()` ao sair |
| `tools/email_relay.gs` | Código do Web App do Google Apps Script |
| `tools/email_probe.gs` | Probe de diagnóstico (não envia e-mail) |
| `tools/test_email.ps1` | Teste do relay no PC |

---

## 2. Como configurar no aparelho

1. Instale/atualize o CelulaCarga pelo **FlowAPP Hub → refresh**.
2. Abra o app.
3. Toque na **engrenagem** da tela inicial.
4. Em `SHARED_SECRET`, cole a mesma chave cadastrada nas **Script Properties** do Apps Script.
5. **Save** → o status deve mudar para `Configured`.
6. Escolha o modo, informe o e-mail, escolha o ensaio e inicie.
7. No fim, acompanhe o rodapé: `Sending email...` → `Email sent`.
8. Confira a caixa de entrada e o spam.

> A tela não mostra o segredo atual. Para trocar, digite o novo valor e salve.

---

## 3. Relay no Google Apps Script

O relay é um **Web App** que recebe JSON via POST e chama `MailApp.sendEmail` com o CSV em base64.

### Configuração

1. Abra [script.google.com](https://script.google.com) e crie/abra o projeto.
2. Cole o conteúdo de `tools/email_relay.gs` (build `mail-1`).
3. **Configurações do projeto → Propriedades do script**:
   - Nome: `SHARED_SECRET`
   - Valor: uma chave aleatória de 32+ caracteres, sem espaços.
4. **Implantar → Gerenciar implantações → editar → Nova versão → Implantar**.
5. Em **Quem pode acessar**, use **Qualquer pessoa** (o ESP32 não faz login Google).
6. Copie a URL que termina em `/exec` e coloque em `EmailConfig.h` se ela mudou.

### Teste no PC

```powershell
pwsh -File ".\FlowAPP_Hub\Apps\CelulaCarga\tools\test_email.ps1" `
  -Url 'https://script.google.com/macros/s/SEU_ID/exec' `
  -To 'aluno@exemplo.com' `
  -Secret '<SHARED_SECRET>'
```

Resposta esperada:

```json
{"ok":true,"build":"mail-1","sentTo":"aluno@exemplo.com","filename":"flowlab_test.csv"}
```

### Diagnóstico do relay

Use `tools/email_probe.gs` quando o retorno for `unauthorized`:

| Resultado do probe | Significado |
|---|---|
| `build` diferente de `probe-2` | A URL não é do deployment que você editou |
| `propertyKeys: []` / `expectedLength: 0` | O projeto dessa URL não tem `SHARED_SECRET` |
| `gotLength: 0` | O POST não mandou o campo `secret` |
| `expectedLength` ≠ `gotLength` | Espaço/quebra/truncamento na chave |
| `equal: true` | Segredo correto; o problema é outro |

O probe **não envia e-mail** de propósito. Ele só valida URL, projeto, propriedade e corpo do POST.

---

## 4. Teste de aceitação (fazer amanhã)

- [ ] Abrir o app e confirmar `Configured` na tela de settings.
- [ ] Rodar um ensaio de 20 S/s no modo aluno; confirmar CSV anexado no e-mail.
- [ ] Rodar um ensaio no modo professor; confirmar que ele pede e-mail e envia ao endereço informado.
- [ ] Parar um ensaio manualmente e confirmar que o CSV também é enviado.
- [ ] Testar sem Wi-Fi: o ensaio deve terminar e o status deve virar `Email failed` (sem travar a UI).
- [ ] Conferir no log:
  - `email: HTTP connected`
  - `email: HTTP status 302 (transport ESP_OK, errno 0)`
  - `email: CSV sent to ...`

---

## 5. Diagnóstico rápido de falhas

| Log/status | Causa provável | Ação |
|---|---|---|
| `Email not configured` | Segredo não salvo | Abrir engrenagem e salvar |
| `HTTP status -1 (transport 28676)` | `ESP_ERR_HTTP_FETCH_HEADER`; era o redirect 302 | Corrigido na 0.6.1; confirmar versão |
| `HTTP status 302` | Redirect normal do Apps Script | Considerado sucesso |
| `HTTP status 401/403` | URL/segredo/permissão | Revisar deployment e Script Properties |
| `HTTP status 200` sem `ok:true` | Resposta HTML/login ou erro do `MailApp` | Ver **Executions** no Apps Script |
| `email: send failed` | CSV não lido, task cheia ou rede | Ver linhas anteriores do log |
| E-mail não chega, mas `ok:true` | Spam/cota/fila do Gmail | Ver spam e Executions |

### Detalhes do 302

O Apps Script responde ao POST com **302** para `script.googleusercontent.com`. O POST inicial já executou o `doPost` e enviou o e-mail. Por isso o app:

- usa `disable_auto_redirect = true`;
- trata qualquer **3xx** como envio concluído;
- usa timeout de **25 s** para o `MailApp`.

---

## 6. Limitações conhecidas

1. **CSV limitado a 60 amostras/s**  
   O laço de leitura do ADS também alimenta o gráfico e está limitado a 60 S/s. Em 400/1200 S/s o ADS converte nessa taxa, mas o CSV **não** recebe todas as amostras. Em 20 S/s o CSV está completo.

2. **Sem retry automático**  
   Se a rede cair, o status vira `Email failed`; não há reenvio automático.

3. **Segredo em texto no SD**  
   `email.properties` não é criptografado. Proteger o cartão e trocar o segredo se ele vazar.

4. **URL fixa no firmware**  
   Se o deployment mudar, é preciso editar `EmailConfig.h` e recompilar.

5. **Validação de e-mail simples**  
   O app só exige e-mail não vazio; a validação de formato fica no Apps Script.

6. **Log verboso**  
   Cada header HTTP gera uma linha `email: HTTP header`. Reduzir depois.

7. **Sem anexo grande**  
   O limite atual é 2 MB de CSV; acima disso o envio falha.

---

## 7. Plano para amanhã — aquisição em taxa cheia

### Objetivo

Separar **aquisição** de **gráfico/UI** para o CSV receber todas as amostras em 400/1200 S/s, mantendo a interface leve.

### Arquitetura proposta

```text
Task de aquisição (prioridade alta)
  ├─ lê o ADS na taxa selecionada
  ├─ grava todas as amostras no CSV
  └─ publica amostras em um ring buffer

UI (24 FPS)
  ├─ consome o ring buffer
  ├─ decima para ~60 pontos/s no gráfico
  └─ atualiza labels/status
```

### Passos

1. Criar `AcquisitionTask` (ou `SensorTask`) com task própria, stack ~8–10 KB.
2. Remover o cap `MAX_READ_RATE_HZ = 60` do caminho de aquisição.
3. Fazer a task esperar `DRDY` e ler na taxa configurada; tratar timeout/DRDY preso.
4. Ring buffer com timestamp, `forceN` e `displacementMm`; proteger com mutex curto ou seqlock.
5. O CSV consome **todas** as amostras; a UI consome um snapshot e aplica decimação `round(SPS/60)`.
6. `stopRun` deve parar a task, aguardar o flush do CSV e só então enviar o e-mail.
7. Ajustar o `EmailSender` para ler o CSV depois do flush (já espera 300 ms + retries).
8. Medir: taxa real, perda de amostras, uso de CPU, `slow tick`, tempo de envio.
9. Rodar 20/100/400/1200 S/s e comparar contagem de linhas do CSV com a duração.

### Critérios de aceite

- [ ] Ensaio de 10 s a 1200 S/s gera ~12.000 linhas no CSV (tolerância de startup).
- [ ] Gráfico continua a 24 FPS e ~60 pontos/s, sem `slow tick`.
- [ ] Envio do CSV completo por e-mail funciona em 1200 S/s.
- [ ] Parar manualmente encerra a task e envia o CSV sem corromper o arquivo.
- [ ] Sem Wi-Fi, a UI continua respondendo.

---

## 8. Comandos úteis

### Build/publicação

```powershell
$env:PATH = "C:\Users\Eduardo Ludgero\AppData\Local\Programs\Python\Python313;" + $env:PATH
& "C:\Users\Eduardo Ludgero\AppData\Local\Programs\Python\Python313\python.exe" `
  build_and_publish.py publish CelulaCarga esp32p4
```

### Teste do relay no PC

```powershell
pwsh -File ".\FlowAPP_Hub\Apps\CelulaCarga\tools\test_email.ps1" `
  -Url 'https://script.google.com/macros/s/SEU_ID/exec' `
  -To 'aluno@exemplo.com' `
  -Secret '<SHARED_SECRET>'
```

### Validar ELF/ISA

```powershell
pwsh -NoProfile -ExecutionPolicy Bypass -File `
  ".\FlowAPP_Hub\Scripts\check-elf-isa.ps1" `
  -Elf ".\FlowAPP_Hub\Apps\CelulaCarga\build\cmake-build-esp32p4\celulacarga.app.elf"
```

---

## 9. Segurança

- **Nunca** commitar o `SHARED_SECRET` nem a senha do Gmail.
- A senha normal do Gmail não é usada no aparelho; o relay usa a conta Google via `MailApp`.
- A URL do Web App é pública; o segredo é a única barreira.
- Trocar o segredo periodicamente e após qualquer vazamento.
- Proteger o cartão SD: o `email.properties` fica em texto puro.
- O `test_email.ps1` pode ser usado no PC; não deixar segredo em histórico de shell compartilhado.

# TempTest

App de teste para o **MCP9600-E/MX** (conversor EMF→temperatura para termopar) no
**ESP32-P4 / Guition JC8012P4A1C**, com **termopar tipo T** e **conversão em 18 bits**
(resolução máxima do ADC).

Ao abrir, o app mostra uma **toolbar com o título e o botão Fechar** e, na área restante,
**um único `lv_textarea` centralizado** com a temperatura da junta quente em °C. Se o sensor
não responder, o campo mostra `NO SENSOR` (traduzido no locale ativo).

## Hardware

| Item | Valor |
|---|---|
| Sensor | Microchip **MCP9600-E/MX** |
| Endereço I²C (7 bits) | **0x67** |
| Barramento | `i2c0` — SDA GPIO 7, SCL GPIO 8, 400 kHz |
| Conector | “Expand IO” (CN1), pinos `RS_TSC_SDA` / `RS_TSC_SCL` |
| Termopar | Tipo **T** |
| Resolução do ADC | **18 bits** (máxima) |

O `i2c0` é o mesmo barramento do touch (GSL3680, 0x40) e do codec (ES8311, 0x18); o
MCP9600 não conflita com nenhum dos dois. O firmware não cria um nó `grove` nesta placa,
por isso o app descobre o barramento varrendo os controladores `I2C_CONTROLLER_TYPE` e
testando o endereço 0x67 — em vez de fixar `i2c1`.

## Protocolo usado

Registradores do MCP9600 (datasheet Microchip DS20005426):

| Registrador | Uso no app |
|---|---|
| `0x00` THMJ | temperatura da junta quente, `int16` big-endian, **0,0625 °C/LSB** |
| `0x05` Sensor Config | bits 6:4 = tipo do termopar (`010` = T); bits 2:0 = filtro (0) |
| `0x06` Device Config | bits 6:5 = resolução do ADC (`00` = 18 bits); bits 1:0 = modo (`00` = normal); bits 4:2 = amostras (0 = 1) |
| `0x20` Device ID | 2 bytes; byte alto `0x40` (MCP9600) ou `0x41` (MCP9601) |

No início, o driver lê o ID, grava `0x05 = 0x20` e `0x06 = 0x00`, e relê os dois
registradores para confirmar tipo T e 18 bits. A leitura é feita a cada **250 ms**; com
18 bits a conversão leva cerca de 63 ms (típico), então há folga para o valor estabilizar.
O valor é publicado como snapshot protegido por mutex; a UI só atualiza o texto quando ele
muda (máximo de 5 redraws/s).

## Estrutura

```
Apps/TempTest/
├── CMakeLists.txt
├── manifest.properties
├── icon.svg
├── icon_mono.svg
├── translations/*.po
└── main/
    ├── CMakeLists.txt
    └── Source/
        ├── main.cpp        # ciclo de vida, descoberta do barramento, task do sensor
        ├── AppContext.h    # Context + snapshot protegido
        ├── Mcp9600.h/.cpp  # driver do sensor (registradores acima)
        └── Ui.h/.cpp       # o único textarea central + timer de refresh
```

A leitura do sensor roda em uma **task dedicada** (`temptest_sensor`, 4096 bytes,
prioridade 4), nunca na task do LVGL. A UI lê o snapshot em um `lv_timer` de 200 ms. O
teardown para a task e só então libera o barramento e o mutex.

## Compilar

Na raiz do repositório, com o `env.local.cmd` configurado:

```powershell
python build_and_publish.py build TempTest esp32p4
```

O pacote sai em `FlowAPP_Hub/Apps/TempTest/build/flowlab.temptest.app`. Este app é de
teste e **não** foi publicado no catálogo; para publicar, suba `version.code` e use
`python build_and_publish.py publish TempTest esp32p4`.

Validação recomendada após o build:

```powershell
python build_and_publish.py check TempTest esp32p4
pwsh -File FlowAPP_Hub\Scripts\check-elf-isa.ps1 -Elf FlowAPP_Hub\Apps\TempTest\build\cmake-build-esp32p4\temptest.elf
```

Esperado: `Missing : 0` e `bitmanip (Zba) words : 0`.

## Diagnóstico

- **`NO SENSOR`**: o ID em 0x20 não foi lido como 0x40xx/0x41xx. Verifique alimentação,
  SDA/SCL, pull-ups e se o endereço é mesmo 0x67 (o MCP9600 permite 0x60–0x67).
- **Leituras intermitentes**: o app reconfigura o sensor após 3 falhas seguidas e tenta
  de novo a cada 1 s.
- **Temperatura errada**: confirme que o termopar é tipo T e que o firmware não está
  usando outro tipo. O tipo é gravado em `0x05` a cada `begin()`.

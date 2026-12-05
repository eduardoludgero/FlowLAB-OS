# BLE Mouse and Keyboard

Conecta um **teclado e/ou mouse Bluetooth** externos ao FlowLAB-OS. O app é a interface de
pareamento e status; o driver BLE HID host é nativo do firmware.

## Como usar

1. Ligue o Bluetooth no switch da toolbar.
2. Toque em **Procurar** e aguarde os dispositivos aparecerem.
3. Toque em um teclado ou mouse para conectar. O pareamento acontece na primeira conexão.
4. Use o campo **Teste** para verificar a digitação.

Depois de conectados, o teclado e o mouse valem para **todos os apps**:

- o teclado navega pela interface e digita nos campos de texto;
- o **teclado virtual some automaticamente** enquanto um teclado físico estiver conectado;
- o mouse move o cursor e clica, **em paralelo com o toque** na tela.

## Integração com o FlowLAB-OS

Este app não implementa BLE. Ele usa as APIs de kernel exportadas para apps:

- `bluetooth_scan_start()` / `bluetooth_scan_stop()` e os eventos `BT_EVENT_PEER_FOUND`;
- `bluetooth_host_connect()` / `bluetooth_host_disconnect()` com o perfil implícito
  `BT_PROFILE_HID_HOST`;
- os devices `ble_keyboard0` (`KEYBOARD_TYPE`) e `ble_mouse0` (`MOUSE_TYPE`) que o firmware cria
  quando o HID host conecta;
- o binding automático do módulo LVGL, que transforma esses devices em `lv_indev_t` e desabilita
  o teclado virtual via `lvgl_software_keyboard_is_enabled()`.

O driver pode ser trocado para o componente oficial `esp_hid` no firmware sem mudar este app,
desde que o contrato de devices e o serviço Bluetooth sejam mantidos.

O plano detalhado para essa troca — arquivos, APIs, riscos e checklist — está em
[`docs/FIRMWARE-ESP_HID.md`](docs/FIRMWARE-ESP_HID.md).

## Limitações atuais

- O firmware atual mantém **uma conexão HID host por vez**. Um teclado+mouse “combo” funciona;
  um teclado e um mouse separados simultâneos exigem mudança no serviço Bluetooth do firmware.
- O switch da toolbar liga/desliga o rádio nesta sessão; ele não altera a opção de “ligar no boot”
  das configurações de Bluetooth do sistema.
- A lista de pareados vem dos resultados de scan (`peer.paired`); o app não tem uma lista
  persistente própria. Dispositivos que não anunciam só aparecem quando voltam a anunciar.
- O mapeamento de teclas é **US**. Teclados ABNT2 precisam de uma camada de layout no firmware/app.
- O pareamento usa o fluxo automático do firmware (Just Works); dispositivos que exigem digitar ou
  confirmar um passkey não têm uma tela dedicada neste app.
- O app não mostra bateria dos dispositivos: o driver atual não expõe esse dado.

## Build

```sh
tt app build --path Apps/BLEMouseKey --architecture esp32p4
```

O app usa `target.platforms=esp32p4`, as APIs de Bluetooth exportadas pelo kernel e
`localisation-module`. Ele não depende de `bluetooth-module` (serviço interno do firmware).

# Serial Console

Terminal serial para uma UART do FlowLAB-OS. Escolha a UART e a velocidade, conecte e envie ou
receba texto — útil para conversar com módulos GPS, outros microcontroladores e dispositivos
seriais.

## Uso

- Selecione a **UART** e o **baud rate** na tela de conexão.
- Conecte para abrir o console: o texto recebido aparece na tela e o que você digita é enviado
  pela UART.
- A conexão pode ser encerrada a qualquer momento.
- A UART e a velocidade escolhidas ficam salvas em `serial_console.properties` e são restauradas
  na próxima abertura.

## Notas

- O app usa o controlador UART do kernel e mantém threads separadas para a leitura dos bytes e
  para a atualização da tela.
- O console é somente uma conexão por vez.

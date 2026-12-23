# Fotos nas notificações

O Gadgetbridge padrão envia ao perfil Bangle.js só o texto das notificações.
O fork **Gadgetbridge Chronvs** (pasta irmã `../chronvs-gadgetbridge`, branch
`chronvs`) acrescenta a foto anexada, como a de uma mensagem do WhatsApp.

## Fork do Gadgetbridge

Arquitetura, compilação e como evoluir o fork: [gadgetbridge-fork.md](gadgetbridge-fork.md).

- `devices/chronvs/ChronvsCoordinator.java`: tipo de dispositivo **Tempus**.
  Reconhece `Tempus*`, `Bangle.js Chronvs` e `Chronvs*` antes do Bangle.js (prioridade
  −1) e desliga recursos do Espruino que o relógio não tem (apps, atividade,
  frequência cardíaca, alarmes, GPS, navegação, capturas de tela).
- `service/devices/chronvs/ChronvsDeviceSupport.java`: herda o suporte
  Bangle.js. Depois da linha `notify`, envia a foto que o Gadgetbridge já
  extrai em `NotificationSpec.getPicturePath()`.
- Sabor `chronvs` (`assembleChronvsDebug`): `applicationId` com sufixo
  `.chronvs` e provider próprio, para instalar ao lado do app oficial. Desde
  22/12/2026 o relógio anuncia `Tempus`, e só o fork o reconhece.

## Protocolo

```text
GB({"t":"chronvs-img","id":ID,"w":W,"h":H,"n":BYTES})        início
GB({"t":"chronvs-img","id":ID,"o":OFFSET,"d":"BASE64"})      blocos em ordem
```

- JPEG baseline, lado maior de até 240 px (a tela inteira), até 24 KiB. O
  celular tenta as qualidades 90, 80, 70, 55 e 40 até caber.
- Cada bloco leva 1.536 bytes (2.048 caracteres Base64), bem abaixo da linha
  de recepção de 4 KB. Bloco fora de ordem, Base64 inválido ou dados além de
  `n` descartam a foto.

## Relógio

- Partição `photos` (`partitions.c3.csv`, 0x320000, 896 KiB desde a tabela
  com OTA de 22/12/2026; antes 0x310000, 960 KiB): seis slots de
  140 KiB. Cada slot guarda o JPEG (24 KiB) e os pixels RGB565 já
  decodificados (até 240 × 240 × 2), na ordem de bytes do LVGL. Desde
  23/12/2026 o último slot guarda a foto do mostrador
  ([watch-faces.md](watch-faces.md#foto-de-fundo)), e as notificações usam
  cinco: com mais de cinco fotos, a mais antiga é substituída; a
  notificação continua com o texto.
- Recepção (`c3/phone_photo.c`, tarefa NimBLE): grava cada bloco direto na
  flash e apaga um setor de 4 KiB por vez, sem buffer grande na RAM.
- Decodificação: o TJpgDec da ROM do ESP32-C3, numa tarefa `photo_jpeg`
  criada sob demanda (pilha de 3 KiB e 3,2 KiB de área de trabalho),
  encerrada ao esvaziar a fila.
- Exibição: o detalhe mapeia os pixels da flash (`esp_partition_mmap`) e o
  `lv_img` desenha direto deles, sem cópia no heap. No detalhe, o zoom do
  LVGL reduz a foto a 160 px no lado maior. O toque abre a página `PHOTO`,
  em 1:1. O slot mapeado não é
  reutilizado. A tabela de slots fica em RAM e é descartada ao reiniciar,
  como as notificações. Excluir a notificação no relógio libera o slot.
- A tabela de partições mudou com o OTA ([ota.md](ota.md#partições)); só
  uma gravação pelo USB troca a tabela (`pio run -t upload` grava tabela,
  bootloader e firmware).

## Validação e limites

- Testes de host: `tests/run_phone_protocol_tests.ps1` cobre o parser e o
  Base64.
- Teste físico em 21/12/2026 (Galaxy S22 Ultra, WhatsApp): o fork enviou um
  JPEG de 90 × 160 e 3.041 bytes. O relógio recebeu os 3 blocos e decodificou
  a foto em 180 ms, cerca de 0,4 s desde a linha inicial. A foto apareceu no
  detalhe, com as cores corretas, confirmadas pelo usuário (limite anterior
  de 160 px).
- Com 240 px e qualidade 90: JPEG de 135 × 240 e 7.046 bytes, decodificado em
  474 ms, cerca de 1,4 s desde a linha inicial. A RAM interna mínima da
  janela Bluetooth caiu de 42.516 para 35.680 bytes, cerca de 6,8 KB do
  decodificador. O usuário aprovou a nitidez no detalhe e em tela cheia.
- O WhatsApp anexa a foto só depois de baixá-la: com o download automático
  de fotos desligado, a notificação chega sem imagem. O Gadgetbridge lê o
  `content://` do `MessagingStyle`. Por padrão, ele também não repassa
  notificações com a tela do celular ligada.
- Pendente: mover a compressão do JPEG para fora da thread principal
  do app (alerta do StrictMode) e aplicar a orientação EXIF de fotos da
  câmera.

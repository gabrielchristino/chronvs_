# Chronvs

Relógio pessoal com firmware próprio para a **ESP32-2424S012C-I**: ESP32-C3,
tela redonda GC9A01 de 240 × 240 com touch CST816D, ESP-IDF 5.3.1 e
LVGL 8.3.11. O relógio se chama **Tempus** (o nome no Bluetooth e na
caixa). Conversa com o celular Android pelo fork Gadgetbridge Chronvs, com o
protocolo Bangle.js.

## O que tem

- **Mostrador** analógico com aro de data e submostradores de hora, dia da
  semana e temperatura.
- **Acessos rápidos** (brilho, ECO, perfil de tela, clima, desligar, Ajustes)
  e **launcher** em arco com rolagem circular.
- **Relogio** (cronômetro, timer e alarmes), **Calendario** (mês, lembretes e
  eventos do celular), **Notas**, **Calculadora**, **Clima**, **Música**,
  **Notificações**, **SMS** e **Ajustes**.
- Notificações do celular com cartão, histórico e resposta, emojis Twemoji,
  chamadas, alarmes e calendário do celular, controle de música e localizar
  o celular.
- Hora pelo Gadgetbridge, a cada conexão Bluetooth, ou ajustada à mão.
- Atualização do firmware pelo celular (OTA): cada tag `vX.Y.Z` gera uma
  release no GitHub, que o app baixa e envia sozinho, com progresso na tela
  do relógio e retorno automático à versão anterior se a nova não
  reconectar.

## Documentação

| Documento | Conteúdo |
| --- | --- |
| [`docs/esp32-2424s012c.md`](docs/esp32-2424s012c.md) | Placa, pinagem, Bluetooth e Gadgetbridge, memória, emojis e medições de fluidez. |
| [`docs/interface.md`](docs/interface.md) | Gestos, controles, painel rápido, energia e comportamento de cada tela. |
| [`docs/apps.md`](docs/apps.md) | Runtime de apps, como criar e registrar um app, Notas e agenda. |
| [`docs/weather.md`](docs/weather.md) | Clima pelo Gadgetbridge. |
| [`docs/watch-faces.md`](docs/watch-faces.md) | Mostradores escolhidos no celular: formato, elementos e prontos. |
| [`docs/gadgetbridge-fork.md`](docs/gadgetbridge-fork.md) | Fork Gadgetbridge Chronvs: mudanças, logs do relógio no celular, compilação e como evoluir. |
| [`docs/notification-pictures.md`](docs/notification-pictures.md) | Fotos nas notificações: protocolo, flash e exibição. |
| [`docs/ota.md`](docs/ota.md) | Atualização do firmware pelo Bluetooth: como usar, partições, protocolo e rollback. |
| [`docs/c3-revisao.md`](docs/c3-revisao.md) | Revisão e limpeza do código, com registro de cada etapa. |
| [`body/`](body/README.md) | Modelos da carcaça e do berço. |
| [`AGENTS.md`](AGENTS.md) | Regras para quem altera o código. |

## Compilar e gravar

Com o PlatformIO instalado, na raiz do repositório:

```powershell
pio run
pio run -t upload --upload-port COM4
pio device monitor -p COM4 -b 115200
```

Use a porta que o Windows atribuir à placa. Os testes no PC ficam em
`tests/run_*_tests.ps1` e usam o `gcc`. `tests/run_ui_render.ps1` desenha as
telas no PC com o mesmo LVGL do firmware, em `.pio/host-tests/ui-render/`.

## Histórico

O Chronvs começou na Waveshare ESP32-S3-Touch-LCD-1.46 (SPD2010 de
412 × 412), com GPS, corrida, voz e áudio. Essa placa quebrou em 21/12/2026,
e o C3 passou a ser o único relógio. Todo o código e os documentos daquele
perfil estão na branch `arquivo/waveshare-s3`. Os layouts continuam escritos
na referência de 412 px e são convertidos para a tela de 240 px.

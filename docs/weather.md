# App Clima

O Clima mostra a última leitura que o Gadgetbridge repassou do celular. O
relógio não busca clima pela internet: o HTTPS não cabia na RAM interna do
C3 ao lado da interface e do Bluetooth (em 19/12/2026 ele falhou por falta
de memória e, na sequência, o NimBLE reiniciou o relógio). Desde 22/12/2026
o firmware não tem Wi-Fi.

## Fluxo

1. Desde 24/12/2026 o Gadgetbridge Chronvs busca o clima sozinho
   (`ChronvsWeather`): quando o relógio pede e a última busca tem 25 min ou
   mais, ou ao tocar no card **Clima** do app. Depois de uma falha, espera
   5 min. Usa a localização do celular, arredondada para cerca de 1 km, e a
   Open-Meteo; o nome da cidade vem do geocodificador do Android. Com o app
   fechado, precisa da localização **o tempo todo**. A posição não vai para
   o log. A leitura guardada segue na hora e a nova vai assim que chegar.
   Em 24/12/2026 funcionou no celular e no relógio (`Phone weather applied`);
   falta confirmar a atualização com o app fechado.
   Sem a permissão de localização, vale um app provedor, que envia a leitura
   ao Gadgetbridge: em
   19/12/2026 funcionou o Breezy Weather do F-Droid (IzzyOnDroid), com a
   fonte Open-Meteo e o envio ao Gadgetbridge ativado em **Widgets**.
2. A cada conexão pronta, o relógio pede `{"t":"weather","v":1}`. O
   Gadgetbridge responde com a última leitura que tiver, ou ignora o pedido.
3. `c3/phone_features.c` converte a mensagem e chama
   `chronvs_weather_accept_phone()`. A serial registra `Phone weather
   applied` ou, se a leitura for recusada, `Weather not accepted`.
4. `services/weather_service.c` valida (temperaturas de −90 a 70 °C,
   mínima ≤ máxima, umidade até 100%, código WMO conhecido e data entre 2000
   e 2099), guarda em RAM e grava na NVS (`weather/snapshot_v1`, registro de
   largura fixa com versão). A leitura sobrevive ao reinício.

Com o app Clima na tela e o visor aceso, a conexão Bluetooth fica mantida.
Fora dele, a leitura chega pela conexão mantida (desde a v0.5.0) ou, no ECO
e no horário de sono, nas janelas de 15 s a cada 3 min. O
passo a passo do Android está em
[`esp32-2424s012c.md`](esp32-2424s012c.md#alarmes-clima-música-e-localização).

## Interface

Tela única: cidade, ícone vetorial, temperatura, condição, sensação,
umidade, mínima e máxima, idade da leitura (`Atualizado há 3 h`) e a fonte
**Gadgetbridge**. Sem leitura válida, mostra **Aguardando o celular**. A
idade conta desde a transferência e é revista ao abrir, ao acordar e a cada
minuto com a tela acesa. Arrastar para a direita volta ao launcher.

O círculo **Clima** do painel rápido mostra ícone e temperatura do cache,
ou `CLIMA` sem leitura, e o submostrador de temperatura do mostrador usa a
mesma leitura (`--` sem ela).

## Código e testes

| Arquivo | Papel |
| --- | --- |
| `services/weather_service.c` | Cache, validação, persistência e estado para o app. |
| `services/weather_data.c` | Validação, idade, condição e ícone por código WMO, data local. |
| `apps/weather_app.c` | Tela do app. |
| `ui/weather_icon.c` | Ícones vetoriais. |

`tests/run_weather_tests.ps1` compila o serviço no PC e confere a leitura do
celular, a validação, o cache após reinício, falhas de gravação e registros
corrompidos.

O fluxo antigo, com download HTTPS da Open-Meteo por Wi-Fi e as investigações
de listras e memória no painel da Waveshare, está na branch
`arquivo/waveshare-s3`.

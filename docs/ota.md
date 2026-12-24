# Atualização do firmware pelo Bluetooth (OTA)

A caixa do relógio pode impedir o encaixe do USB-C. Desde 22/12/2026, o
firmware pode ser atualizado pelo celular, com o fork Gadgetbridge Chronvs
([gadgetbridge-fork.md](gadgetbridge-fork.md)). Se a imagem nova não voltar
a falar com o celular, o relógio retorna sozinho à anterior.

## Release automática

O caminho normal é publicar uma release; o app faz o resto.

1. Com o código no GitHub, crie e envie uma tag de versão:

   ```powershell
   git tag v0.1.0
   git push origin v0.1.0
   ```

2. A esteira `.github/workflows/firmware-release.yml` compila o ambiente
   `esp32_2424s012c` do zero, grava a tag em `version.txt` (o ESP-IDF a usa
   como versão da imagem, no lugar do `git describe`) e confere a imagem
   com `scripts/release_manifest.py`. Ela publica a release com
   `chronvs-firmware.bin` e `chronvs-firmware.json` (versão, tamanho e
   SHA-256). Rodar a esteira à mão (**Run workflow**) só gera os arquivos
   como artefato, sem release.
3. Em cada conexão, o relógio informa a versão (`chronvs-ver`). O app
   consulta a última release do repositório (no máximo a cada 6 h), baixa a
   imagem uma vez, confere tamanho, SHA-256 e a versão gravada no cabeçalho,
   e a envia se for mais nova. O envio começa na mesma janela, e a
   notificação de instalação do app mostra o progresso.
4. Para não esperar as 6 h, sincronize com o relógio conectado, por
   exemplo logo depois de tocar em **Ajustes → Hora pelo celular**: arraste
   para baixo a lista de dispositivos do app ou use o botão de sincronizar
   do cartão do relógio. O app consulta o GitHub na hora (no máximo uma vez
   por minuto), envia se houver versão nova e avisa o resultado numa
   mensagem. Cada pedido ao GitHub tenta até 3 vezes, porque o DNS do
   celular às vezes falha por um instante.

A versão em uso aparece em **Ajustes → Firmware** no relógio e no cartão do
relógio no app.

Pelo relógio: em **Ajustes → Firmware**, toque em **Atualizar**. O relógio
mantém o Bluetooth aberto e, depois do hello do app e da linha de versão,
envia `{"t":"chronvs-ota","check":1}`. O app responde `checking` na hora e
faz a mesma consulta forçada do gesto de sincronizar. O relógio mostra a
resposta:

| Resposta do app | No relógio |
|---|---|
| `checking` | Procurando... |
| `latest` | Já está atualizado |
| `rolled` | A versão nova falhou antes (o app não a reenvia) |
| `offline` | Celular sem internet |
| `failed` | Falha ao baixar |
| `sending` | Baixando a versão nova... e depois a tela de progresso |

Se o app não aparece em 60 s, não responde em 15 s ao pedido ou não dá o
resultado em 90 s, o relógio mostra **O app não respondeu**. Sair da tela
cancela a espera.

Versões: a tag segue `vX.Y.Z`. Um build local depois da tag se apresenta
como `v0.1.0-3-gabc1234-dirty` e só é substituído por uma release mais nova;
um build sem nenhuma tag no histórico é substituído pela primeira release.
A versão de um build local é calculada quando o CMake configura o projeto.
Depois de um commit ou de uma tag, apague
`.pio/build/esp32_2424s012c/CMakeCache.txt` antes de compilar uma imagem
para o relógio. Senão ela leva a versão antiga, e o app pode trocá-la pela
release.
O app nunca reenvia uma release da qual o relógio voltou (rollback) e
desiste depois de 3 envios com falha, a cada 15 min ou mais.

Para testar sem publicar, coloque o endereço de um JSON no formato da API do
GitHub (`tag_name` e `assets` com `browser_download_url`) em
`files/chronvs-release-url.txt`, na pasta externa do app. Com esse arquivo,
o app consulta o endereço a cada conexão. Um servidor no PC funciona com
`adb reverse tcp:8765 tcp:8765` e `python -m http.server 8765`. Apague o
arquivo depois do teste.

## Tela de progresso

Durante a gravação, o relógio acende a tela e mostra um anel amarelo com
a porcentagem, **Atualizando** e **Mantenha o celular por perto**. A tela
consome os toques até o fim. Depois aparece **Atualizado** com
**Reiniciando...**; numa falha, **Falha na atualização** e **O firmware
atual continua** por 4 s. Detalhes visuais em
[interface.md](interface.md#atualização-do-firmware).

## Instalação manual

1. Compile normalmente (`pio run`). A imagem é
   `.pio/build/esp32_2424s012c/firmware.bin`, e não o `firmware.factory.bin`
   ou a imagem completa da flash.
2. Leve o arquivo ao celular e compartilhe-o com o **Gadgetbridge Chronvs**
   (ou abra-o pelo instalador de firmware do app). O instalador mostra
   **Chronvs firmware** com a data do build e espera o relógio conectar.
3. Quando o relógio conectar, numa janela periódica ou abrindo **Ajustes →
   Hora pelo celular**, toque em **Instalar**. A conexão fica aberta até o
   fim. A imagem de 1,28 MB levou 49 s (cerca de 26 KB/s).
4. O relógio confere a imagem, reinicia nela e a confirma quando o
   Gadgetbridge se apresentar de novo, na primeira janela (até 3 min). O
   cartão do relógio no app mostra a versão em uso (data do build e
   partição).

Pelo PC, com o celular no USB:

```powershell
$p = 'nodomain.freeyourgadget.gadgetbridge.chronvs'
& 'C:\Android\sdk\platform-tools\adb.exe' push .pio\build\esp32_2424s012c\firmware.bin "/sdcard/Android/data/$p/files/chronvs-firmware.bin"
& 'C:\Android\sdk\platform-tools\adb.exe' shell am start -n "$p/nodomain.freeyourgadget.gadgetbridge.activities.install.FileInstallerActivity" -a android.intent.action.SEND -t application/octet-stream --eu android.intent.extra.STREAM "file:///sdcard/Android/data/$p/files/chronvs-firmware.bin"
```

Depois toque em **Instalar** no celular quando o botão for liberado.

## Partições

A primeira gravação com esta tabela exige o USB. A NVS fica no mesmo
lugar, então alarmes, notas, contatos e ajustes são mantidos. As fotos em
flash são descartadas.

| Nome | Tipo | Início | Tamanho |
| --- | --- | --- | --- |
| `nvs` | dados | 0x9000 | 24 KB |
| `otadata` | dados (ota) | 0xF000 | 8 KB |
| `phy_init` | dados | 0x11000 | 4 KB |
| `ota_0` | app | 0x20000 | 1,5 MB |
| `ota_1` | app | 0x1A0000 | 1,5 MB |
| `photos` | dados | 0x320000 | 896 KB (seis vagas de 140 KB) |

O firmware ocupa 1,28 MB (81,6% de uma partição). Sem o Wi-Fi, que saiu no
mesmo dia, ele não caberia: com Wi-Fi tinha 1,71 MB.

## Protocolo

Linhas do protocolo do Gadgetbridge, como as fotos
([notification-pictures.md](notification-pictures.md)):

| Sentido | Linha | Significado |
| --- | --- | --- |
| celular → relógio | `GB({"t":"chronvs-ota","n":BYTES})` | Início. O relógio prepara a outra partição e responde `ack:0`. |
| celular → relógio | `GB({"t":"chronvs-ota","o":OFFSET,"d":"BASE64"})` | Bloco de 1.536 bytes, em ordem. |
| relógio → celular | `{"t":"chronvs-ota","ack":BYTES}` | Bytes gravados. O celular mantém no máximo 12 KB (8 blocos) à frente do último `ack`. |
| celular → relógio | `GB({"t":"chronvs-ota","end":1})` | Tudo confirmado: verificar e selecionar a imagem. |
| relógio → celular | `{"t":"chronvs-ota","ok":1}` | Imagem válida (cabeçalho e SHA-256 do ESP-IDF). O relógio reinicia 1,5 s depois, ou até 3 s mais tarde, se ainda houver log a enviar. |
| relógio → celular | `{"t":"chronvs-ota","err":"motivo"}` | Parou; o firmware atual continua. |
| celular → relógio | `GB({"t":"chronvs-ota","abort":1})` | Desistência (erro ou 20 s sem resposta). |
| relógio → celular | `{"t":"chronvs-ota","check":1}` | **Atualizar** no Ajustes: procurar release agora. |
| celular → relógio | `GB({"t":"chronvs-ota","state":"latest"})` | Resposta: `checking`, `latest`, `rolled`, `offline`, `failed` ou `sending`. |
| relógio → celular | `{"t":"chronvs-ver","v":"v0.1.0","fw":"DATA HORA","part":"ota_0"}` | Versão em uso (`git describe` do build ou a tag da release), data do build e partição, uma vez por conexão, depois da apresentação. |

No relógio, `src/c3/phone_ota.c` grava com `esp_ota_write` no modo
sequencial, que apaga setor por setor, dentro da tarefa NimBLE, como as
fotos. Durante a atualização a janela Bluetooth fica aberta e o laço da
sessão responde a cada 10 ms. Se a conexão cair, a atualização inacabada é
descartada. No fork, `ChronvsOtaSender` controla a janela,
`ChronvsFirmware` reconhece a imagem (magic 0xE9, chip ESP32-C3,
`esp_app_desc_t`) e `ChronvsInstallHandler` liga tudo ao instalador do app.

## Rollback

O bootloader tem `CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE`. A imagem nova
inicia em verificação. `Firmware confirmed` aparece no log quando o fork se
apresenta (`GB({"t":"chronvs",...})`), o que prova que a interface e o
Bluetooth funcionam. Sem isso em 10 min, `Firmware not confirmed by
Gadgetbridge: rolling back` reinicia na anterior. Um travamento antes da
confirmação também volta à anterior, no reset seguinte.

O repouso profundo também é um reset. Por isso, enquanto a imagem não é
confirmada, os modos de conexão e o horário de sono não dormem e a janela Bluetooth abre
mesmo à noite (`chronvs_phone_ota_unconfirmed`). Na v0.5.0 isso faltava:
uma atualização às 21:00, no começo da noite, dormiu antes da confirmação
e voltou à versão anterior.

O ambiente `esp32_2424s012c_ota_rollback_test` gera uma imagem que nunca se
confirma e desiste após 60 s. Envie-a por OTA para conferir o mecanismo e
nunca a deixe no relógio.

## Testes em 22/12/2026

- Gravação pelo USB com a tabela nova: o relógio iniciou em `ota_0` e
  manteve os dados da NVS.
- OTA da imagem "09:26:40" de `ota_0` para `ota_1`: 1.283.760 bytes em 49 s,
  `Firmware confirmed: ESP_OK` na primeira janela depois do reinício.
- Rollback: a imagem de teste foi aceita, iniciou em `ota_0` e não se
  confirmou. Depois de 60 s o relógio voltou para "09:26:40" em `ota_1`
  (motivo do reset 3, por software), confirmado pelo `chronvs-ver`.
- Versão final "09:48:27", de `ota_1` para `ota_0`: o log do relógio
  chegou ao celular até `Update verified` antes do reinício, e a imagem foi
  confirmada na primeira janela.
- Esteira simulada no PC: uma cópia limpa do worktree, num repositório novo
  com a tag `v0.0.1`, compilou do zero e gerou a imagem `v0.0.1` com o
  manifesto conferido. Uma recompilação incremental ignorou a troca do
  `version.txt`, e o manifesto recusou a imagem; na esteira o build é
  sempre do zero.
- Tela de progresso: a `v0.0.1` levou 50 s, o mesmo tempo de antes, com a
  tela desenhando o anel.
- Atualização automática, com um servidor no PC no lugar do GitHub: na
  conexão das 10:30, o relógio informou `v0.0.1`; o app achou a `v0.0.2`,
  baixou, conferiu e começou a enviar 0,1 s depois. A `v0.0.2` foi
  confirmada na janela seguinte, e o app passou a responder `UP_TO_DATE`.
- `tests/run_phone_protocol_tests.ps1` cobre o leitor das linhas, e
  `ChronvsOtaSenderTest` cobre a janela, os erros, o tempo esgotado e o
  reconhecimento da imagem. `ChronvsUpdatePolicyTest` cobre a comparação
  de versões, o rollback e as novas tentativas.

## Primeira release (v0.1.0, 22/12/2026)

| Etapa | Hora | Duração |
| --- | --- | --- |
| Tag enviada | 10:37:53 | |
| Release publicada (compilação de 2 min 23 s, sem cache) | 10:40:48 | 2 min 55 s |
| App acha a release na janela seguinte (o DNS do celular falhou uma vez; nova tentativa na janela seguinte) | 10:46:08 | 5 min 20 s |
| Download e conferência | 10:46:09 | 1,2 s |
| Envio e verificação no relógio | 10:47:01 | 51 s |
| Reinício e confirmação na janela seguinte | 10:50:07 | 3 min 6 s |

Da tag à versão confirmada: 12 min 14 s. Nesse teste, a marca da última
consulta do app foi zerada à mão; no uso normal, o app consulta o GitHub no
máximo a cada 6 h, e essa espera domina o tempo.

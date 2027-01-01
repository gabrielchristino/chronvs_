# Fork do Gadgetbridge (Gadgetbridge Chronvs)

O Chronvs conversa com o Android pelo Gadgetbridge, no protocolo do
Bangle.js (Nordic UART, linhas `GB({...})`). Para recursos que o Gadgetbridge
padrão não tem, como a foto das notificações, mantemos um fork próprio:
**Gadgetbridge Chronvs**. Este documento registra o que mudou, como
funciona e como evoluí-lo. O protocolo das fotos está em
[notification-pictures.md](notification-pictures.md).

## Onde está

| Item | Valor |
|---|---|
| Pasta | `F:\Projetos\chronvs-gadgetbridge` (irmã deste repositório) |
| Branch | `chronvs`, criada a partir do `master` de 20/12/2026 (`fa2d43ff0`, versão 2026.11.0) |
| `origin` | Gadgetbridge oficial no Codeberg, de onde vêm as atualizações |
| `github` | `github.com/gabrielchristino/chronvs-gadgetbridge`, privado, branch padrão `chronvs`. A branch local acompanha `github/chronvs`. |
| App no celular | `nodomain.freeyourgadget.gadgetbridge.chronvs`, nome **Gadgetbridge Chronvs** |

O app do F-Droid (`nodomain.freeyourgadget.gadgetbridge`) continua
instalado ao lado e funciona com o relógio, mas sem fotos. Só um dos dois
deve ter o relógio cadastrado, para não disputarem a conexão Bluetooth.

## O que mudamos

O fork altera o mínimo possível do código original, para continuar
acompanhando o upstream sem conflitos.

| Arquivo (em `app/src/`) | Mudança |
|---|---|
| `main/.../devices/chronvs/ChronvsCoordinator.java` | Novo. Tipo de dispositivo **Chronvs**. |
| `main/.../service/devices/chronvs/ChronvsDeviceSupport.java` | Novo. Protocolo Bangle.js mais as mensagens do Chronvs. |
| `main/.../model/DeviceType.java` | Entrada `CHRONVS(ChronvsCoordinator::new)`. O nome do enum vai para o banco: não renomear. |
| `main/.../service/devices/chronvs/ChronvsLogWriter.java` | Novo. Grava os logs do relógio em arquivos por dia. |
| `main/.../devices/chronvs/ChronvsDiagnosticsActivity.java`, `ChronvsLogHistory.java` | Novos. Tela **Diagnóstico**: as últimas 48 h do log, para copiar ou compartilhar em arquivo. Teste em `test/.../devices/chronvs/ChronvsLogHistoryTest.java`. |
| `main/.../service/devices/chronvs/ChronvsOtaSender.java`, `ChronvsFirmware.java` | Novos. Envio do firmware por OTA e reconhecimento da imagem. |
| `main/.../devices/chronvs/ChronvsInstallHandler.java` | Novo. Liga o `firmware.bin` do Chronvs ao instalador de firmware do app. |
| `main/.../service/devices/chronvs/ChronvsFirmwareUpdater.java`, `ChronvsUpdatePolicy.java` | Novos. Busca a última release do firmware no GitHub, baixa, confere e decide se envia (sem repetir uma release que voltou por rollback). |
| `chronvs/AndroidManifest.xml` | Novo. Permissão de internet, só no flavor Chronvs, para baixar as releases. |
| `chronvs/res/` (ícone), `chronvs-artwork/` | Ícone do app com o logo do Chronvs: ícone adaptativo vetorial sobre fundo branco, versão monocromática, tela de abertura e PNGs; o SVG mestre fica em `chronvs-artwork/`. |
| `main/.../service/devices/banglejs/BangleJSDeviceSupport.java` | `uartTxJSON(TransactionBuilder, JSONObject)` e `handleUartRxJSON(JSONObject)` passaram de `private` para `protected`. São as únicas mudanças no código do Bangle.js. |
| `test/.../service/devices/chronvs/ChronvsLogWriterTest.java`, `ChronvsOtaSenderTest.java`, `ChronvsUpdatePolicyTest.java` | Novos. Testes do gravador de logs, do OTA e da política de atualização. |
| `main/res/values/strings.xml` | `devicetype_chronvs` = "Tempus" e os textos da tela Tempus (`chronvs_*`). |
| `main/.../service/devices/chronvs/ChronvsPhoneStatus.java` | Novo. Bateria, carga, modo de toque e próximo alarme do celular (`chronvs-phone`). |
| `main/.../service/devices/chronvs/ChronvsScreenshot.java` | Novo. Monta a captura de tela do relógio em PNG. |
| `main/.../devices/chronvs/ChronvsDeviceSettings.kt` | Novo. Tela **Tempus** nas configurações do dispositivo: brilho, tela acesa, contatos do SMS e notas, antes das opções do Bangle.js. |
| `main/.../devices/chronvs/ChronvsNotes.java` | Novo. Cópia das notas do relógio no celular. A lista e a edição ficam em `devices/tdeck/SharedListActivity.java`, junto das notas do T-Deck. |
| `test/.../chronvs/ChronvsPhoneStatusTest.java`, `ChronvsScreenshotTest.java`, `devices/chronvs/ChronvsNotesTest.kt` | Novos. |
| `chronvs/res/values/strings.xml` | Novo sabor: nome do app e authority própria do provider. |
| `main/.../devices/chronvs/ChronvsHomeActivity.java` | Novo. Tela inicial do app no sabor Chronvs: cards nas cores do relógio, alguns com valor ao vivo (mostrador com prévia, brilho, tela acesa, sono, as duas primeiras notas e firmware com **Atualizar**) e atalhos para contatos, notificações, diagnóstico e o Gadgetbridge completo. |
| `main/.../activities/ControlCenterv2.java` | `openChronvsHome()`: no sabor `chronvs`, com um Tempus pareado e fora da primeira execução, abre a tela de cards. O extra `chronvs_full` (o card **Gadgetbridge**) e o atalho de conectar mantêm a tela original. |
| `main/res/values/chronvs_theme.xml`, `main/.../activities/ActivityTheme.kt` | Tema do Tempus: `applyTempus()` aplica, só no sabor `chronvs`, o tema escuro com a paleta do relógio (fundo verde-escuro, cards, texto claro e amarelo de destaque) em todas as telas, inclusive as do Gadgetbridge, qualquer que seja o tema escolhido nos ajustes. |
| `main/.../devices/chronvs/ChronvsHomeActivity.java` (Sono) | Um horário que já cobre a hora atual pede confirmação ("O relógio vai dormir agora"), porque o relógio dorme e desconecta assim que recebe. Teste em `test/.../devices/chronvs/ChronvsSleepWindowTest.kt`. |
| `main/.../devices/chronvs/ChronvsHomeActivity.java` (Localizar) | Card **Localizar relógio**: manda `find` pelo `onFindDevice` do Bangle.js e mostra **Parar** por 30 s, o tempo que o relógio fica piscando. |
| `main/.../devices/chronvs/ChronvsReminderCalendar.java` | Sempre ligado (o acesso à agenda é pedido uma vez, ao abrir o app): copia para a agenda principal do celular os lembretes futuros criados no relógio, como eventos de 15 min com "Criado no Tempus" na descrição, e apaga os futuros cujo lembrete saiu do relógio. Eventos passados ou apagados no celular não são mexidos. `ChronvsDeviceSupport.onAddCalendarEvent` não devolve esses eventos ao relógio. |
| `main/.../devices/chronvs/ChronvsWatchAlarms.java` | Lê a lista de alarmes do relógio. Cada um vira um alarme compartilhado, só leitura no celular e no T-Deck, e quem toca no celular é o próprio app (`SharedAlarmRinger`), que consegue mudar e apagar, ao contrário do app Relógio. |
| `main/.../devices/chronvs/ChronvsFaceBackup.java` | Backup de mostradores em arquivo JSON (`format: "tempus-faces"`, `version: 1`), com a foto de fundo embutida em base64. Em **Mostradores**: segurar um mostrador seu → **Exportar para arquivo**; menu do topo → **Importar** e **Exportar todos os meus**. Ao importar, nomes repetidos ganham ` (2)`, a foto é guardada de novo (JPEG 240 × 240 de até 24 KB) e um mostrador com foto inválida fica sem ela. |
| `main/.../devices/chronvs/ChronvsWidget.java` | Widget **Tempus** (4 × 2) na tela inicial do celular: estado da conexão (tocar, desconectado, conecta; conectado, abre os cards) e atalhos **Localizar** (o relógio pisca por 30 s), **Notas** e **Mostradores**. Acompanha a conexão pelo `GBDevice.ACTION_DEVICE_CHANGED`, ouvido a partir da primeira atualização do widget ou da primeira conexão do processo (`ChronvsDeviceSupport.initializeDevice`). Layout em `res/layout/chronvs_widget.xml`, declarado no manifesto do flavor `chronvs`. |
| `main/.../devices/chronvs/ChronvsWeather.java` | Clima sem app provedor: localização do celular (arredondada para cerca de 1 km) e Open-Meteo, a pedido do relógio (no máximo a cada 25 min) ou pelo card **Clima**. Sem a permissão de localização não faz nada, e um provedor como o Breezy continua valendo. Veja [weather.md](weather.md). Teste em `test/.../devices/chronvs/ChronvsWeatherTest.kt`. |
| `main/.../devices/tdeck/`, `main/.../service/devices/tdeck/` | Novos. Dispositivo **T-Deck** e a central de notas, contatos, eventos e alarmes compartilhados entre celular, relógio e T-Deck. Regras e protocolo em `docs/ECOSSISTEMA.md` do repositório do PDA. Os dados ficam em `shared-data.json`. |
| `test/.../devices/tdeck/` | Novos. `TDeckLinkTest` conversa com o código real do PDA: precisa da variável `PDA_HOST` com o caminho de `companion_host.exe`; sem ela, é ignorado. |
| `main/.../model/DeviceType.java`, `chronvs/AndroidManifest.xml`, `DeviceSettingsDsl.kt` | Entrada `TDECK(TDeckCoordinator::new)` (não renomear), telas e receptor de alarmes; `externalSettings` aceita qualquer `Activity`. |
| `../build.gradle.kts` (módulo `app`) | Sabor `chronvs`: `applicationIdSuffix ".chronvs"`, `versionNameSuffix "-chronvs"`. |

### ChronvsCoordinator

- Herda de `BangleJSCoordinator` e reaproveita tudo o que o relógio já
  implementa: hora, notificações e respostas, SMS, chamadas, música, clima,
  agenda, localizar.
- Reconhece `Bangle\.js Chronvs.*|Chronvs.*`. Com `getOrderPriority() = -1`,
  é testado antes do Bangle.js (prioridade 0), cujo padrão também combinaria
  com esse nome.
- Desliga recursos do firmware Espruino que o Chronvs não tem: gerenciador
  de apps, atividade e treinos, frequência cardíaca, HRV, Sleep as Android,
  dados em tempo real, GPS e alarmes. Assim o app não mostra telas que não
  funcionariam.
- Liga navegação (`chronvs-nav`), capturas de tela (`chronvs-shot`) e 10
  contatos (`chronvs-contacts`), e troca as configurações pela tela Tempus.
- Desde 22/12/2026 o relógio anuncia `Tempus` (`src/c3/phone_time.c`), o
  nome do relógio; o projeto e o firmware continuam como Chronvs. O fork
  reconhece `Tempus*`, o antigo `Bangle.js Chronvs` e `Chronvs*`. O
  Gadgetbridge oficial não reconhece mais o relógio num pareamento novo. Um
  relógio já pareado reconecta pelo endereço, e o nome no cartão só muda ao
  renomeá-lo no app ou parear de novo.

### ChronvsDeviceSupport

- Herda de `BangleJSDeviceSupport`. Sobrescreve `onNotification()`: chama o
  original (linha `notify`) e, se `NotificationSpec.getPicturePath()`
  existir, envia a foto.
- A foto é reduzida (`inSampleSize` e escala) para no máximo 240 px no lado
  maior e comprimida em JPEG baseline. As qualidades 90, 80, 70, 55 e 40 são
  tentadas até caber em 24 KiB.
- O envio é uma única `TransactionBuilder` com a linha inicial e os blocos
  de 1.536 bytes em Base64, via `uartTxJSON`. O `uartTx` do Bangle.js parte
  tudo no MTU negociado.
- Sobrescreve `initializeDevice()`: depois da inicialização do Bangle.js,
  apresenta-se com `GB({"t":"chronvs","v":1,"log":1})`. É a negociação de
  recursos do fork: o relógio só usa os extras com quem se apresentou, e o
  Gadgetbridge oficial continua funcionando sem eles.
- Sobrescreve `handleUartRxJSON()`: trata `chronvs-log` (veja
  [Logs do relógio](#logs-do-relógio)), `chronvs-ota` e `chronvs-ver` (a
  versão do firmware aparece no cartão do relógio) e passa o resto ao
  Bangle.js.
- Ao receber `chronvs-ver`, mostra a versão no cartão do relógio e pede ao
  `ChronvsFirmwareUpdater` a última release; se houver uma mais nova, envia
  sozinho. O gesto de sincronizar (`onFetchRecordedData`) força a consulta, assim como `{"t":"chronvs-ota","check":1}` do relógio, que recebe a resposta em `state`.
- Na mesma resposta a `chronvs-ver`, envia o estado do celular e, se houver
  um passo de navegação de menos de 10 minutos, repete-o.
- Veja [Mensagens dos recursos do fork](#mensagens-dos-recursos-do-fork).
- Sobrescreve `onInstallApp()`: envia o firmware por OTA. O
  `ChronvsCoordinator` declara `supportsFlashing` e devolve o
  `ChronvsInstallHandler`. Veja [ota.md](ota.md).

## Mensagens dos recursos do fork

Celular → relógio (`GB({...})`):

| Tipo | Campos | Uso |
|---|---|---|
| `chronvs-phone` | `bat` (-1..100), `chg`, `ring` (0 normal, 1 vibrar, 2 silencioso), `alarm` (minutos locais desde 2000-01-01; 0 nenhum) | Círculo do celular e próximo alarme. A cada conexão e depois de mudar o toque. |
| `chronvs-cam` | `s`: `open`, `shot`, `closed`, `error` | Estado da câmera para o app Câmera. |
| `chronvs-nav` | `instr`, `dist`, `act` (0..18, `NavigationInfoSpec.ACTION_*`), `eta` | Passo da navegação. |
| `chronvs-contacts` | `c`: `[{"n":NOME,"p":NÚMERO}]` | Substitui os contatos do SMS (até 10). Enviado ao salvar a tela de contatos com o relógio conectado e, a cada conexão, se a lista mudou desde o último envio (uma lista vazia nunca enviada não vai: apagaria os contatos do relógio). |
| `chronvs-cfg` | `light` (10, 35, 50, 75, 100; 0, o antigo ECO, vale 35), `power` (0 15 s, 1 30 s, 2 sempre, 3 5 s), `sleep` (0/1), `sleep_from`, `sleep_to` (minutos do dia), `link` (0 sempre, 1 a cada 2 min, 2 ao ligar a tela; desde a v0.5.21) | Ajustes da tela Tempus, horário de sono incluído. Campos ausentes ficam como estão. |
| `chronvs-face` | `name`, `bg` (`RRGGBB`), `els` (elementos) | Mostrador escolhido em **Mostradores**; `els` vazio volta ao clássico. Formato em [watch-faces.md](watch-faces.md). |
| `chronvs-note-get` | `slot` | Pede uma nota. |
| `chronvs-note` | `slot`, `text` (`""` apaga) | Grava uma nota. Uma de cada vez: a próxima vai depois das revisões que confirmam esta, ou em 10 s. |
| `chronvs-shot` | — | Pede uma captura de tela. |

Relógio → celular (JSON + CRLF):

| Tipo | Campos | Uso |
|---|---|---|
| `chronvs-cmd` | `n`: `ring-normal`, `ring-vibrate`, `ring-silent`, `camera-open`, `camera-shoot`, `camera-close` | Comandos do relógio. |
| `chronvs-cfg` | `light`, `power`, `sleep`, `sleep_from`, `sleep_to`, `link` | Valores do relógio, depois do hello e de cada mudança nele. O celular grava; se o usuário mudou um valor no app desde o último relato, o do app vence e é reenviado. |
| `chronvs-notes` | `rev`: 12 revisões (0 vazia) | Depois do hello e de cada mudança. O celular busca as notas com revisão diferente e envia as editadas nele (a do celular vence). |
| `chronvs-reminders` | `r`: lista de `{at:"AAAA-MM-DDTHH:MM", done, s}` em hora local | Depois do hello e de cada mudança nos lembretes do relógio. O fork guarda a última e espelha na agenda. |
| `chronvs-alarms` | `a`: lista de `{h, m, d}` dos alarmes criados no relógio (`d`: bit 0 = domingo) | Depois do hello e de cada mudança. O fork cria no app Relógio os que nunca viu. |
| `chronvs-note` | `slot`, `rev`, `text` | Resposta a `chronvs-note-get`. |
| `chronvs-shot` | `i`, `d` (Base64) … `end` (bytes) ou `err` | Captura: registros por linha `y, x, runs` + `runs ×` (quantidade, RGB565 big-endian). O relógio redesenha a tela uma vez, guarda tudo comprimido em blocos de 2 KB (até 32 KB) e envia seis linhas por volta da sessão. Com a tela apagada, `err`. |

Contatos criados no relógio continuam valendo até o próximo envio da tela
de contatos do app, que substitui a lista inteira.

## Logs do relógio

A caixa do relógio pode impedir o encaixe do USB-C. Por isso o relógio manda
ao fork uma cópia da serial. O firmware (`src/c3/phone_log.c`) intercepta a
saída do `ESP_LOG` com `esp_log_set_vprintf`: tudo continua indo para a
serial, e as linhas de informação, aviso e erro também ficam num anel de
12 KB na RAM, onde as mais antigas são sobrescritas. Ficam de fora as linhas
de depuração, as de informação do NimBLE (cada envio geraria outra linha), a
lista de apps do boot, as do controlador Bluetooth (`BLE_INIT`) e
as de informação do Wi-Fi (`wifi`, `wifi_init`, `phy_init`, `pp`,
`net80211`), que trazem o nome da rede e endereços. Os avisos e erros desses
módulos ficam. A serial do Chronvs nunca registra texto de notificações nem
contatos, então a cópia também não.

Enquanto o celular que se apresentou estiver conectado, o relógio envia as
linhas pendentes, no máximo uma mensagem por volta de 100 ms, depois dos
comandos:

```text
{"t":"chronvs-log","p":POSIÇÃO,"lost":BYTES,"msg":"I (123) tag: ...\n..."}
```

`p` conta os bytes do log desde o boot e `lost` aparece quando linhas foram
sobrescritas antes da entrega. O fork (`ChronvsLogWriter`) acrescenta a hora
do celular a cada linha e grava em
`Android/data/nodomain.freeyourgadget.gadgetbridge.chronvs/files/chronvs-logs/chronvs-AAAA-MM-DD.log`.
Os arquivos ficam 7 dias. Marcas `-- N bytes perdidos --` e
`-- relógio reiniciado --` aparecem quando a posição salta ou volta.

```powershell
& 'C:\Android\sdk\platform-tools\adb.exe' shell ls /sdcard/Android/data/nodomain.freeyourgadget.gadgetbridge.chronvs/files/chronvs-logs/
& 'C:\Android\sdk\platform-tools\adb.exe' pull /sdcard/Android/data/nodomain.freeyourgadget.gadgetbridge.chronvs/files/chronvs-logs/ .
```

Até a v0.5.24 o anel tinha 3 KB (cerca de 40 linhas): o boot sozinho passava
disso, e com o celular longe as linhas se perdiam em cerca de 15 min. Com
12 KB e sem as linhas repetidas, a estimativa é de cerca de 2 h longe do
celular em **Sempre**. O anel não sobrevive ao repouso profundo nem à perda de
energia. Instalado e confirmado no relógio em 01/01/2027, às 15:52 (v0.5.25);
falta ver o anel em uso longe do celular e conferir a RAM livre numa janela Bluetooth (são 9 KB a mais de RAM estática).

A tela **Diagnóstico** do app (`ChronvsDiagnosticsActivity`, leitura em
`ChronvsLogHistory`) mostra as últimas 48 horas, com a data em cada linha.
**Só o essencial** tira os detalhes repetidos a cada boot e mantém a tela
acesa e apagada, as conexões e os repousos. A tela e o **Copiar** param em
150.000 caracteres, porque o Android recusa textos perto de 1 MB, e avisam
quantas linhas antigas ficaram de fora. **Compartilhar** manda sempre o arquivo
`tempus-log-48h.txt`, com todas as linhas salvas do período. Antes, a tela parava em
400 linhas e o arquivo era só o do dia. Falta instalar e testar no celular.
 Em 21/12/2026 o primeiro teste com o celular
gravou as linhas no arquivo, entre elas `Gadgetbridge Chronvs v1 connected
(log on)` e o resumo da janela.

## Testar sem o celular

`scripts/gadgetbridge_bench.py` faz o papel do fork pelo Bluetooth do PC
(precisa de `pip install bleak`): procura o relógio enquanto ele anuncia,
conecta, envia a hora e a apresentação e mostra as linhas recebidas. As
linhas `chronvs-log` vão para um arquivo, como no celular.

```powershell
python scripts/gadgetbridge_bench.py --seconds 30 --log chronvs-bench.log
python scripts/gadgetbridge_bench.py --send 'GB({"t":"notify","id":1,"src":"Teste","title":"Bancada","body":"Ola"})'
```

O relógio aceita uma conexão por vez: com o Gadgetbridge do celular por perto
e conectando, o PC falha (`Could not get GATT services: Unreachable`). Em
21/12 a primeira conexão pelo PC recebeu os logs; as seguintes falharam com
esse erro enquanto o celular estava ao lado. O emulador do Android não serve
para isso, porque não usa o Bluetooth do PC.

## Como funciona, do celular ao relógio

```text
WhatsApp posta a notificação (MessagingStyle com uri content:// e type image/jpeg)
  -> NotificationListener (Gadgetbridge): filtros, depois dissectNotificationTo()
       copia a foto para o cache e preenche NotificationSpec.picturePath
  -> DeviceCommunicationService -> ChronvsDeviceSupport.onNotification()
       super: GB({"t":"notify",...})            texto, igual ao Bangle.js
       nosso: GB({"t":"chronvs-img",...}) xN    foto em blocos
  -> BLE Nordic UART -> src/c3/phone_time.c handle_line()
       chronvs_phone_parse_notification() e chronvs_phone_photo_parse()
  -> src/c3/phone_photo.c: flash -> TJpgDec da ROM -> slot pronto
  -> src/c3/phone_notification_ui.c: detalhe e tela cheia
```

Pontos do Gadgetbridge que afetam o resultado e não são nossos:

- **Foto só com download:** o WhatsApp só anexa a foto à notificação depois
  de baixá-la. Com o download automático desligado, chega só o texto.
- **Tela ligada:** por padrão, o Gadgetbridge não repassa notificações com a
  tela do celular ligada ("Not forwarding notification, screen seems to be
  on"). Ligamos essa opção no app.
- **Notificação repetida:** o `NotificationListener` deixa passar de novo
  uma notificação quando ela ganha a foto ("Allowing repeat notification, it
  has a picture now"). Por isso a foto pode chegar numa segunda linha
  `notify` do mesmo id.
- **Resumos de grupo:** são ignorados (`FLAG_GROUP_SUMMARY`).

## Compilar e instalar

Ambiente montado em 21/12/2026 neste PC:

- JDK 21: `C:\Program Files\Microsoft\jdk-21.0.13.103-hotspot`.
- Android SDK: `C:\Android\sdk`, com as licenças aceitas. O
  `local.properties` do fork (`sdk.dir=C\:\\Android\\sdk`) não é versionado.
- O Gradle baixa sozinho a plataforma e as build-tools. A primeira
  compilação levou 22 min; as seguintes, menos de 1 min.

```powershell
$env:JAVA_HOME = 'C:\Program Files\Microsoft\jdk-21.0.13.103-hotspot'
Set-Location F:\Projetos\chronvs-gadgetbridge
.\gradlew.bat assembleChronvsDebug
```

```powershell
& 'C:\Android\sdk\platform-tools\adb.exe' install -r F:\Projetos\chronvs-gadgetbridge\app\build\outputs\apk\chronvs\debug\app-chronvs-debug.apk
```

- O APK de debug é assinado com a chave de debug deste PC. Se o PC mudar, a
  chave muda e a atualização exige desinstalar o app, o que apaga a
  configuração dele.
- O celular precisa da **Depuração USB** ligada e de autorizar este PC.
- Depois de instalar pela primeira vez: dar acesso às notificações,
  adicionar o relógio (aparece como **Chronvs**, sem vínculo) e refazer as
  opções (hora, clima, notificações com a tela ligada).
- Ligue **Reconectar por varredura BLE** (*Configurações → Descoberta e
  pareamento*). Sem ela, o app raramente acerta as janelas de 15 s do
  relógio; veja
  [reconexão por varredura](esp32-2424s012c.md#reconexão-por-varredura-21122026).

## Depurar

- O Gadgetbridge registra no logcat com o nome da classe:

  ```powershell
  & 'C:\Android\sdk\platform-tools\adb.exe' logcat -d | Select-String 'ChronvsDeviceSupport|NotificationListener'
  ```

  Procure `Chronvs picture for notification <id>: <w>x<h>, <bytes> bytes` e
  os motivos de descarte (`Not forwarding notification...`).
- Para ver o que o app recebeu do WhatsApp:
  `adb shell dumpsys notification --noredact` (procure `android.messages` e
  `uri=`).
- No relógio, a serial mostra `chronvs_photo: Picture <id> ready: <w>x<h> in
  <ms> ms` ou o motivo da perda (`dropped`, `not decoded`).
- O build de debug liga o StrictMode, que avisa sobre trabalho na thread
  principal (hoje, a compressão do JPEG).

## Como evoluir

### Nova mensagem do celular para o relógio

1. Escolha um tipo com prefixo `chronvs-` (por exemplo `chronvs-xyz`), para
   não colidir com mensagens do Bangle.js.
2. No fork, monte o `JSONObject` em `ChronvsDeviceSupport` e envie com
   `uartTxJSON(builder, json)`. Mantenha cada linha bem abaixo de 4 KB, o
   buffer de recepção do relógio (`chronvs_phone_rx_t`). Uma linha maior é
   descartada inteira.
3. No relógio, crie um parser puro em `src/c3/` (como
   `phone_photo_protocol.c`), com teste em `tests/phone_protocol_test.c`, e
   chame-o em `handle_line()` (`src/c3/phone_time.c`). Essa função roda na
   tarefa NimBLE: sem LVGL e sem trabalho longo nela.

### Nova mensagem do relógio para o celular

O `BangleJSDeviceSupport.handleUartRxJSON()` (já `protected` no fork) trata
as linhas `{"t":...}`. Trate o tipo novo `chronvs-…` no
`handleUartRxJSON()` de `ChronvsDeviceSupport`, que chama o original para o
resto, como o `chronvs-log`. Do lado do relógio, a fila de envio fica em
`src/c3/phone_outbox.c`, e o que só deve ir ao fork depende da apresentação
(`log_wanted` em `src/c3/phone_time.c`).

### Atualizar com o Gadgetbridge oficial

```powershell
Set-Location F:\Projetos\chronvs-gadgetbridge
git fetch origin
git rebase origin/master chronvs
git push --force-with-lease github chronvs
```

O rebase reescreve a branch, então o push para o GitHub precisa de
`--force-with-lease`.

Os conflitos prováveis ficam em `DeviceType.java` (lista de dispositivos),
`build.gradle.kts` (sabores) e `strings.xml`. Depois do rebase, recompile e
teste uma notificação com foto.

## Pendências

- Testar no relógio: câmera, navegação, contatos, ajustes, notas e captura.
- Formato de hora no app: o relógio só usa 24 h.
- Comprimir o JPEG fora da thread principal (aviso do StrictMode).
- Aplicar a orientação EXIF de fotos da câmera.
- Avaliar um ícone próprio para o tipo Chronvs (hoje usa o do Bangle.js).

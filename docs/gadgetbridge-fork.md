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
| `main/.../service/devices/banglejs/BangleJSDeviceSupport.java` | `uartTxJSON(TransactionBuilder, JSONObject)` passou de `private` para `protected`. É a única mudança no código do Bangle.js. |
| `main/res/values/strings.xml` | `devicetype_chronvs` = "Chronvs". |
| `chronvs/res/values/strings.xml` | Novo sabor: nome do app e authority própria do provider. |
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
  capturas de tela, dados em tempo real, busca de dados, GPS, navegação e
  alarmes. Assim o app não mostra telas que não funcionariam.
- O relógio continua anunciando `Bangle.js Chronvs` (`src/c3/phone_time.c`).
  Assim o Gadgetbridge oficial também o reconhece. Se o nome mudar para
  `Chronvs`, o fork continua reconhecendo, mas o oficial deixa de reconhecer.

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

O `BangleJSDeviceSupport.handleUartRxLine()` trata as linhas `{"t":...}`
num `switch` e é `private`. Para um tipo `chronvs-…`, torne-o `protected`
(ou extraia um gancho para tipos desconhecidos) e trate o tipo novo em
`ChronvsDeviceSupport`, chamando o original para o resto. Do lado do relógio,
a fila de envio fica em `src/c3/phone_outbox.c`.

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

- Comprimir o JPEG fora da thread principal (aviso do StrictMode).
- Aplicar a orientação EXIF de fotos da câmera.
- Avaliar um ícone próprio para o tipo Chronvs (hoje usa o do Bangle.js).

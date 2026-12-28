# Aplicativos do Chronvs

O runtime mantém uma camada de conteúdo abaixo da interface global e cria cada
aplicativo apenas na primeira abertura. Um app é uma definição estática com ID,
nome, desenho de ícone, visibilidade no launcher, função de criação e
callbacks opcionais de entrada e saída. Gestos e medidas visíveis estão em
[`interface.md`](interface.md); Bluetooth e hardware, em
[`esp32-2424s012c.md`](esp32-2424s012c.md).

## Estrutura

```text
src/
├── apps/       telas e estado visual de cada app
├── c3/         main.c, placa, Bluetooth/Gadgetbridge, Ajustes, energia,
│               notificações, chamadas, compositor de texto e emojis
├── core/       catálogo, ciclo de vida, calendário, calculadora, editor
├── platform/   teste automático das bandejas (esp32_2424s012c_panel_test)
├── services/   alarmes e lembretes, notas, clima, dados do celular
└── ui/         painel rápido, energia, estilos, widgets, fontes, listas em arco
```

A lista de fontes fica em `src/CMakeLists.txt`. Apps consomem hardware e
rádio por `services/` ou pelas APIs de `c3/`; não acessam I²C, SPI ou o
NimBLE diretamente. Objetos LVGL são criados como filhos do `parent`
recebido e usados somente na tarefa que executa o loop LVGL.

## App mínimo

```c
#include "apps/app_catalog.h"
#include "ui/app_input.h"

static void return_to_apps(void) { chronvs_app_back(); }
static chronvs_ui_app_input_t input = {.back = return_to_apps};

static void create_timer_icon(lv_obj_t *parent) {
    lv_obj_t *icon = lv_label_create(parent);
    lv_label_set_text(icon, "T");
    lv_obj_center(icon);
}

static lv_obj_t *create_timer_app(lv_obj_t *parent) {
    lv_obj_t *root = lv_obj_create(parent);
    lv_obj_remove_style_all(root);
    lv_obj_set_size(root, lv_pct(100), lv_pct(100));

    lv_obj_t *title = lv_label_create(root);
    lv_label_set_text(title, "Timer");
    lv_obj_center(title);
    chronvs_ui_app_input_bind(root, &input);
    return root;
}

const chronvs_app_t chronvs_timer_app = {
    .id = "timer",
    .name = "Timer",
    .create_icon = create_timer_icon,
    .launcher_visible = true,
    .create = create_timer_app,
};
CHRONVS_REGISTER_APP(chronvs_timer_app)
```

Inclua o arquivo em `src/CMakeLists.txt`. O catálogo descobre os
descritores registrados, sem vetor central, e comporta `CHRONVS_MAX_APPS`
(16) registros, incluindo os internos; hoje são 14. Se faltar espaço, o boot
registra na serial quantos apps ficaram de fora. IDs repetidos são
rejeitados. Abra um app com `chronvs_app_open("timer")`. `chronvs_app_open_from(id, "watch")`
abre um app cuja primeira página volta ao mostrador (telas rápidas do arraste
lateral); `chronvs_app_back()` volta para onde o app foi aberto, por padrão o
launcher. Qualquer outro `chronvs_app_open` esquece essa origem.

## Ciclo de vida

`create` é chamado na primeira abertura e o objeto retornado é preservado ao
alternar entre apps. `on_show` atualiza dados ou retoma timers; `on_hide`
pausa o que não deve continuar fora da tela.

`release_on_hide = true` muda isso: depois de `on_hide`, o gerenciador apaga
a tela com `lv_obj_del_async()`, e o próximo `chronvs_app_open()` chama
`create` de novo. O app precisa reatribuir os ponteiros de objetos em
`create`, criar timers uma vez só (`if (!timer) timer = lv_timer_create(...)`)
e não tocar em objetos enquanto estiver oculto. Subníveis criados dentro da
tela limpam suas referências em `LV_EVENT_DELETE`. Calendário, Relógio,
Música e Clima usam a opção para poupar o heap do LVGL; a volta ao
Calendário começa pelo mês.

`watch` e `apps` são internos e usam `.launcher_visible = false`, assim como
`find_phone` (aberto por Ajustes). Os demais entram no launcher
automaticamente.

`create_icon` recebe um objeto de 44 × 44 px sem estilo próprio. O ícone
desenha tudo dentro dele com `chronvs_icon_bind()` e os traçadores de
`ui/icon_draw.h`, em coordenadas da caixa de 44, sem bitmap. As regras de
traço e cor estão em `interface.md`; `tests/run_ui_render.ps1` gera a folha
de ícones no PC.

## Contrato para novos apps

Todo novo app volta com arraste da esquerda para a direita, sem botão Voltar
no topo: mais de 80 px horizontais e predominância de 20 px sobre o
deslocamento vertical absoluto. Na tela inicial, abra `apps`; em subetapas,
retorne à anterior; em confirmações, cancele. Salve edições antes de sair e
preserve o rascunho quando houver falha.

`ui/app_input.h` fornece `chronvs_ui_app_input_t` com callback `back` e
`chronvs_ui_app_input_bind(subtree, &state)`. Mantenha o estado durante toda a
vida do app e vincule cada nova subárvore uma única vez, depois de criar seus
controles; diálogos criados depois precisam de vinculação própria. Defina
`LV_OBJ_FLAG_CLICKABLE` antes de vincular. O helper registra atividade no
início, durante e ao soltar o contato, reconhece o retorno durante o arraste
e consome o contato. O callback opcional `vertical` recebe `+1` ao subir e
`-1` ao descer, com os mesmos limites. Notas é a referência de uso.

`chronvs_ui_swipe_delete_bind(obj, &state, id)` é o espelho do retorno:
arrastar da direita para a esquerda exclui o item. Marca como consumidos os
estados de gesto em `state.gestures` (até dois) e chama `state.remove(id)`
por `lv_async_call`, porque a exclusão costuma refazer a página.
Notificações e SMS usam esse auxiliar.

Os estilos de `ui/control_style.c` são inicializados uma vez e
compartilhados por referência; os apps podem sobrescrevê-los com setters
locais, mas não devem modificar os estilos compartilhados.
`chronvs_Relogio_circle` cria opções de 70 px em 2–3–2,
`chronvs_Relogio_action` cria pílulas de 54 px e `chronvs_Relogio_text` cria
rótulos (`ui/Relogio_widgets.h`). `ui/arc_list.c` reproduz a geometria do
launcher para listas finitas, com atualização coalescida em 20 ms. Para escolher uma hora ou um número, use `ui/time_picker.h` (o mesmo
seletor **−**/**+** de alarmes, lembretes e Ajustes); o app guarda o valor
de cada etapa e troca de etapa com o arraste vertical.

## Editor de texto e compositor

`core/Notas_text.c` mantém o buffer UTF-8 e a composição multi-tap, sem
LVGL. Há um único editor, `Notas_shared_editor`, usado por Notas, Lembretes
e pelo compositor. Quem vai usá-lo chama
`Notas_editor_claim(release_fn)`: o dono anterior recebe `release_fn` (Notas
e Lembretes salvam ali), e o retorno indica se o chamador ainda tinha a
posse ou precisa recarregar o próprio texto. `Notas_editor_owned()` só
consulta.

`c3/text_composer.c` monta título, contador, caixa de texto, teclado e
painel de emojis dentro da página de quem chama. A ordem do painel, com os
usados primeiro, fica em `c3/emoji_order.c` (NVS `chronvs_emoji`), na RAM só
enquanto ele está aberto. Há um compositor por vez,
e o rascunho fica nele entre telas. `chronvs_notification_view_compose()`
o expõe como editor independente (título, texto inicial, limite e `done()`).

O teclado do Notas é um único objeto que desenha as 20 teclas e acha a tecla
sob o dedo (`keys[]` em `apps/Notas_app.c`), com a mesma aparência dos
controles compartilhados. Em 23/12/2026 os 20 botões com 33 rótulos levavam
o pico do LVGL a 43,8 KB dos 48 KB ao digitar uma nota. No PC, o editor
caiu de 78,8 KB para 60,2 KB de heap (64 bits). Arrastar mais de 10 px a
partir de uma tecla não a aciona, e o apagar repete ao segurar.
`CHRONVS_MEM_PROBE=1` no renderizador (`tests/ui_render`) mede o heap ao
abrir e digitar uma nota.

O editor aceita Latin-1 e os blocos U+2000–U+2FFF e U+1F000–U+1FFFF,
contando cada emoji como um caractere. `chronvs_Notas_font` (suplemento de
acentos de 12 px em `c3/Notas_glyphs.inc`) recorre a `chronvs_emoji_font`,
com imagens `TRUE_COLOR_ALPHA` (`LV_USE_IMGFONT`), e então à Montserrat 12.
`scripts/generate_Notas_font.py` regenera o suplemento; a licença da fonte
está em `docs/licenses/Notas-font-OFL.txt`.

## Notas

Lista das notas mais recentes e **Nova nota**. O editor tem o texto no alto
e o teclado embaixo:

```text
   [ab]   [cd]   [ef]   [gh 1] [ij 2] [kl 3]
   [mn 4] [op 5] [qr 6] [st 7] [uv 8] [wx 9]
      [yz 0] [Shift] [.,?!] [@#&] [apagar]
          [espaço] [nova linha] [#+=]
```

Os ciclos são `abáàãâ`, `cdç`, `eféê`, `gh1`, `ijí2`, `kl3`, `mn4`,
`opóôõ5`, `qr6`, `st7`, `uvú8`, `wx9` e `yz0`; uma pausa de 800 ms ou outra
tecla confirma. Maiúsculas só com Shift, que vale para a próxima letra.
`#+=` troca as letras por grupos de símbolos e `abc` volta. Segurar apagar
repete.

Até **12 notas** de **512 caracteres**. `services/Notas_service.c` grava cada
nota na NVS (namespace `mnemo`, chaves `note0_v1` a `note11_v1`), com
revisão para ordenar pela última edição. O cache das notas é alocado em RAM
interna só na primeira abertura. Grava 1,5 s depois da última edição e ao
sair; falhas preservam o rascunho, mostram erro e tentam de novo após 10 s.
O gravador periódico e o desenho da composição só agem enquanto o Notas tem
a posse do editor.

## Relogio, lembretes e avisos

`services/Relogio_service.c` mantém o timer, o cronômetro, até 12 alarmes
locais (`aion/alarms_v1`), até 16 alarmes do celular (`phone_alarms_v1`,
separados, com o registro dos alarmes de uma só vez que já tocaram) e até 12
lembretes (`reminders_v1`). Prazos de timer e soneca usam
`esp_timer_get_time()`; a agenda semanal extrapola o último horário válido
pelo mesmo contador. Todas as APIs são da tarefa principal.

`ui/Relogio_alert.c` consulta os avisos pendentes, acorda a tela e mostra uma
sobreposição opaca em `lv_layer_top()`, sem abrir o app. Avisos simultâneos
ficam na agenda até serem dispensados. Os eventos do celular usam a mesma
sobreposição, fora da numeração de alertas do serviço.

`apps/Relogio_pages.c` implementa timer e criação, lista e detalhe dos
alarmes. `apps/Calendario_reminders.c` cria e lista os lembretes do dia.

## Calendario

`apps/Calendario_app.c` desenha a grade inteira num único objeto, com
hit-test por célula. `core/calendar.c` calcula dias do mês, bissextos, dia da
semana e distância entre datas de 2000 a 2099. Datas impossíveis são
rejeitadas mesmo que a hora esteja marcada como válida. Sem data válida na
primeira abertura, mostra `Sem data`.

Os eventos do Gadgetbridge ficam em `services/phone_calendar.c`, separados
dos lembretes: até `CHRONVS_PHONE_EVENT_LIMIT` (10) eventos na chave
`phone_events_v1`. A tarefa Bluetooth aplica inclusões e remoções sob lock;
a tarefa principal grava na NVS 2 s depois da última mudança, fora do lock,
e marca o aviso de início. `apps/Calendario_phone.c` mostra os eventos só
para leitura.

## Celular: notificações, SMS, Música e chamadas

O serviço de notificações (`services/phone_notifications.c`) recebe dados na
tarefa Bluetooth e mantém em RAM as dez entradas mais recentes, com horário,
leitura, `reply`, `dismissed` (limpa no celular) e `replied`.
`chronvs_phone_notifications_reply_target()` escolhe por qual id responder.
`c3/phone_notification_ui.c` tem um único visualizador (lista, detalhe e
resposta), que fica no app **Notificações** ou numa camada sobre
`lv_layer_top()`, usada pelo cartão de chegada e pela lista de não lidas.
O detalhe mostra a foto da notificação, quando o fork do Gadgetbridge a envia
(`c3/phone_photo.c`); veja [fotos nas notificações](notification-pictures.md).

`c3/phone_outbox.c` guarda a fila de comandos (seis vagas, 30 s) e a vaga
única de resposta ou SMS (60 s, 1.536 bytes, o bastante para 120 emojis
escapados). A resposta vira
`{"t":"notify","id":N,"n":"REPLY","msg":"..."}` e o SMS
`{"t":"notify","n":"REPLY","tel":"...","msg":"..."}`, com não-ASCII em
`\uXXXX`. `chronvs_c3_phone_reply_state()` informa o estado às telas.

**SMS** (`apps/sms_app.c`) usa o compositor para o nome e a mensagem e guarda
até 10 contatos em `services/phone_contacts.c`. **Música** e **Localizar
celular** (`apps/phone_controls_app.c`) enviam pela fila de comandos e mantêm
a conexão enquanto estão abertos. Alarmes, clima, música e chamadas chegam à
tarefa principal por dados compartilhados com proteção; só ela persiste ou
atualiza a interface. `c3/phone_call.c` desenha a chamada na camada superior.

## Clima e Ajustes

`apps/weather_app.c` mostra a leitura de `services/weather_service.c`, que
vem só do Gadgetbridge. Veja [`weather.md`](weather.md).

`c3/settings_app.c` reúne **Data e hora**, **Hora pelo celular** e o acesso
a **Localizar celular**.

## Testes no PC

| Script | Cobre |
| --- | --- |
| `tests/run_calculator_tests.ps1` | Avaliação de expressões. |
| `tests/run_Notas_tests.ps1` | Grupos do teclado, Shift, limites, UTF-8, multi-tap e persistência. |
| `tests/run_Relogio_tests.ps1` | Timer, alarmes, recorrência, soneca, lembretes, agenda e NVS. |
| `tests/run_weather_tests.ps1` | Leitura do celular, validação e cache do clima. |
| `tests/run_phone_protocol_tests.ps1` | Leitores e comandos do protocolo Bangle.js. |

Os testes usam `gcc` e stubs em `tests/`. A interface é validada no relógio.

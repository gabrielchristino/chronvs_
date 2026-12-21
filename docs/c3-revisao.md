# Revisão do código do perfil C3

Plano e registro da revisão do firmware da ESP32-2424S012C (perfil
`esp32_2424s012c`), iniciada em 20/12/2026. O objetivo é deixar o código
mais simples e mais leve sem perder o que já foi validado no relógio. Este
documento diz o que se pretende fazer, em que ordem, e registra o que foi
feito, como foi validado e o que ficou pendente.

## Regras da revisão

- Uma mudança por vez. Cada uma é compilada (`pio run -e esp32_2424s012c`,
  e também o perfil da Waveshare quando toca código compartilhado), gravada,
  testada no relógio e salva num commit próprio.
- Não reescrever de uma vez. As regras do AGENTS.md sobre display, toque,
  memória e Bluetooth vieram de testes físicos. O comportamento visível só
  muda com pedido explícito.
- Medir antes e depois quando a mudança for de memória: RAM estática do
  build, `LVGL heap peak` e a RAM interna livre registrada em
  `Bluetooth window closed`.
- Cada item concluído ganha uma entrada em [Registro](#registro), com data,
  commit, validação e limites.

## Diagnóstico (20/12/2026)

O firmware do C3 tem cerca de 11 mil linhas próprias, sem contar a fonte de
emojis gerada (`c3/emoji_font.c`, 6.845 linhas). Os maiores arquivos são
`ui/system_ui.c` (1.153 linhas, 52 blocos `#if`), `apps/watch_app.c` (778),
`c3/phone_notification_ui.c` (739), `apps/app_list_app.c` (587) e
`c3/phone_time.c` (548). O launcher tem 9 apps visíveis, além do
mostrador e da bandeja de apps, que também são apps internos.

Maiores reservas estáticas na RAM interna (build de 20/12):

| Símbolo | Bytes | Uso |
|---|---:|---|
| `work_mem_int` | 65.536 | heap do LVGL (`LV_MEM_SIZE`) |
| `panel_pixels` | 28.800 | faixa de desenho do display, DMA |
| `inbox` | 4.160 | 10 notificações do celular |
| `receiver` | 4.108 | linha recebida do Gadgetbridge (até 4 KB) |
| `g_cnxMgr` | 3.832 | Wi-Fi (NTP) |
| `reply_line` | 1.536 | resposta ou SMS na fila |
| `bank` / `snapshot` | 1.204 cada | eventos do calendário e cópia para salvar |
| `editor` (3×) | 1.048 cada | Notas, Lembretes e teclado de resposta |
| `bank` (contatos) | 844 | 10 contatos de SMS |

Medições de uso:

- O pico do LVGL foi de 32,4 KB dos 64 KB, depois de abrir teclado com
  emojis, SMS, Notas, Clima e Calendário.
- A RAM interna livre após uma janela Bluetooth fica em cerca de 63 KB.

Observações:

1. **Telas de apps nunca são apagadas.** `core/app_manager.c` cria a tela de
   cada app na primeira abertura e depois só a oculta. No C3, cada app
   visitado continua ocupando o heap do LVGL até reiniciar. Hoje cabe, mas o
   consumo cresce com cada app novo.
2. **Teclado e emojis presos ao visualizador de notificações.**
   `c3/phone_notification_ui.c` junta cartão de chegada, lista, detalhe,
   teclado, painel de emojis e o editor genérico usado pelo SMS.
3. **Código repetido.** O gesto de excluir arrastando para a esquerda existe
   no visualizador de notificações e no SMS. Dez arquivos têm sua própria
   função `label()` ou `centered()` com o mesmo padrão (largura fixa, uma
   linha, `LONG_DOT`, centralizado).
4. **Três editores de texto de 1 KB.** Notas, Lembretes e o teclado de
   resposta têm cada um o seu `Notas_editor_t`, embora nunca editem ao
   mesmo tempo.
5. **Buffers de linha.** A recepção reserva 4 KB fixos, e a resposta,
   1,5 KB fixos, mesmo sem conexão.
6. **Calendário salva por cópia.** `phone_calendar.c` copia o banco inteiro
   (1,2 KB estáticos) antes de gravar na NVS.
7. **`phone_time.c` acumula funções.** O mesmo arquivo cuida da sessão BLE,
   da fila de comandos, da resposta e do SMS, do pedido de calendário, do
   pedido de clima e da proteção de memória.
8. **`system_ui.c` mistura perfis.** São 52 blocos `#if` entre S3 e C3 no
   mesmo arquivo, o que dificulta ler o que vale para cada placa.
9. **Logs de diagnóstico em nível INFO.** Tempo de montagem de páginas,
   toques no cartão e outros registros dos testes de 19/12 continuam em
   INFO.
10. **`panel_pixels` em seção inicializada.** `DMA_ATTR` coloca os 28,8 KB
    em `.dram1`, que é copiada da flash no boot. Isso não ocupa RAM extra,
    mas custa flash e tempo de boot.

## Plano

Em ordem de prioridade. O risco vale para o relógio, e o ganho é estimado.

| # | Item | Ganho | Risco | Situação |
|---|---|---|---|---|
| 1 | Medir o heap do LVGL por app: registrar o uso ao abrir cada app e com todos já visitados | Base para o item 2 | Baixo | Feito em 20/12 |
| 2a | Calculadora: trocar os 20 botões (8,8 KB) por um único objeto desenhado, como a grade de emojis, mantendo posições, tamanhos e toques | ~7 KB de heap do LVGL | Médio | Feito em 20/12: 8,2 KB |
| 2b | Liberar ao sair as telas que ficam retidas (Calendário 5 KB, Relógio 3 KB, Música 2,9 KB, Clima 2,5 KB), recriando ao voltar. Exige que cada app recrie timers e ponteiros sem vazamento | ~13 KB de heap do LVGL | Médio | Feito em 20/12: ~13 KB |
| 2c | Com 2a e 2b, reduzir `LV_MEM_SIZE` de 64 KB para cerca de 48 KB, depois de medir o novo pico | ~16 KB de RAM interna | Médio | Feito em 20/12: 16 KB |
| 3 | Separar o teclado, o painel de emojis e o editor em `c3/text_composer.c`, deixando o visualizador só com notificações | Código mais claro, sem mudança visível | Médio | Feito em 20/12 |
| 4 | Criar um auxiliar comum para o gesto de excluir para a esquerda e usá-lo em notificações e SMS | Menos código repetido | Baixo | Feito em 20/12 |
| 5 | Criar um construtor comum de rótulo de uma linha em `ui/` e trocar as cópias locais | Menos código repetido | Baixo | Feito em 20/12 |
| 6 | Usar um único editor de texto para Notas, Lembretes e teclado de resposta | ~2 KB de RAM interna | Médio: o rascunho de um não pode apagar o de outro | Feito em 21/12: 1,9 KB |
| 7 | Gravar o calendário sem a cópia estática | ~1,2 KB | Baixo | Feito em 21/12: 1,2 KB |
| 8 | Separar de `phone_time.c` a fila de comandos, a resposta e o SMS (`c3/phone_outbox.c`) | Código mais claro | Médio | Feito em 21/12 |
| 9 | Rebaixar para DEBUG os logs de diagnóstico dos testes de 19/12 | Serial mais limpa | Baixo | Feito em 21/12 |
| 10 | Avaliar se a linha de recepção pode cair de 4 KB para 2 KB, conferindo o tamanho das maiores linhas reais (notificações longas, calendário) | ~2 KB | Alto: linha maior que o buffer é perdida inteira | Avaliado em 21/12: mantém 4 KB |
| 11 | Separar em arquivos próprios as partes de `system_ui.c` exclusivas de cada perfil | Código mais claro | Alto: bandejas e gestos validados nos dois perfis | Dispensado em 21/12: a Waveshare saiu do projeto e os ramos dela foram removidos |

Fora do plano por enquanto: `panel_pixels` em `.dram1` (item 10 do
diagnóstico), porque o ganho é só de flash e de tempo de boot.

## Registro

### 20/12/2026: base da revisão

- Commits anteriores à revisão: `d05baf0` (SMS e heap do LVGL de 84 para
  64 KB), `9942226` (interface girada 90° e contorno da bandeja de apps) e
  `9e23f81` (berço).
- Diagnóstico e plano escritos neste documento. Nenhuma mudança de código
  ainda.

### 20/12/2026: item 1, memória do LVGL por app

- `src/c3/main.c` registra `App <id>: LVGL used N, biggest free M` cerca de
  600 ms depois de cada troca de app. O registro mostra o uso absoluto.
  A tela de um app é criada antes de ele virar o app ativo, durante a
  prévia, então a diferença em relação à troca anterior não seria confiável.
- Teste no relógio: os 8 apps visíveis, menos Ajustes, abertos duas vezes na
  mesma ordem, voltando ao launcher entre um e outro (serial de 20/12).
- Resultado da primeira volta (uso retido depois de abrir cada app pela
  primeira vez):

| App | Uso total | Acréscimo |
|---|---:|---:|
| Mostrador e bandeja, após o boot | 18,1 KB | — |
| Notas | 19,7 KB | 1,5 KB |
| SMS | 19,9 KB após sair | 0 retido, 2,9 KB aberto |
| Música | 22,8 KB | 2,9 KB |
| Notificações | 23,0 KB após sair | 0,6 KB |
| Calendário | 28,0 KB | 5,0 KB |
| Relógio | 31,0 KB após sair | 3,0 KB, com pico de 32,9 KB nas páginas |
| Clima | 33,6 KB | 2,5 KB |
| Calculadora | 42,3 KB | **8,8 KB** |

- Na segunda volta o uso ficou estável em 42,25 KB, com variações de 80 bytes
  entre mostrador e bandeja. Não há vazamento ao reabrir apps. O maior pico
  foi de 45,0 KB, com o SMS aberto sobre todas as telas retidas, deixando
  19,9 KB contíguos livres.
- Conclusão: as telas retidas somam cerca de 24 KB. A Calculadora sozinha
  responde por 8,8 KB: são 20 botões, cerca de 440 bytes cada, entre objeto,
  rótulo, estilos e evento. O plano trocou o item 2 pelos itens 2a, 2b e 2c.
- Limite: Ajustes não entrou na medição. O registro por app fica no
  firmware para medir os próximos itens.

### 20/12/2026: item 2a, teclado da Calculadora

- `apps/calculator_app.c`: os 20 `lv_btn` com rótulo viraram um único
  objeto que desenha as teclas em `LV_EVENT_DRAW_MAIN` e acha a tecla pelo
  ponto tocado (círculo de 54 px). Geometria, cores e estados seguem os
  estilos compartilhados de `ui/control_style.c`, inclusive a borda de 1 px
  do perfil da Waveshare. Só a tecla pressionada é redesenhada.
- Medição: a Calculadora passou de 8,8 KB para 0,56 KB retidos no heap do
  LVGL (18.144 → 18.704 bytes ao abrir, logo após o boot).
- Validação: os dois perfis compilaram. No relógio, aparência, contas, `C`,
  `DEL`, tecla pressionada, cancelamento ao sair da tecla e gesto de voltar
  foram conferidos pelo usuário. A Waveshare não foi testada na placa.

### 20/12/2026: item 2b, telas liberadas ao sair

- `core/app_manager.h` ganhou `release_on_hide`. Depois de `on_hide`,
  `chronvs_app_open()` apaga a tela com `lv_obj_del_async()` e registra
  `Released app screen: <id>`. A exclusão é assíncrona porque a troca
  costuma partir de um evento da própria tela.
- Apps com a opção, só no C3: Calendário, Relógio, Música e Clima. Os timers
  passaram a ser criados uma vez só e ficam pausados entre telas.
  `Relogio_pages_init()` zera os ponteiros da tela anterior. Celular e
  Lembretes, no Calendário, limpam as referências em `LV_EVENT_DELETE`.
- Medição (serial de 20/12), com o mesmo percurso da medição do item 1:

| Momento | Antes | Depois |
|---|---:|---:|
| Calendário aberto | 28,0 KB | 24,6 KB (pico 26,1 KB) |
| Depois de sair do Calendário | 28,0 KB | 19,7 KB |
| Relógio, Música e Clima visitados | 33,6 KB | 20,0 KB |
| Relógio reaberto três vezes | — | 21,9 KB aberto, 20,0 KB depois, sem crescer |

- Cada app liberado deixa cerca de 40 a 50 bytes, o timer criado uma vez.
  Reabrir não aumenta o uso. O maior bloco livre ficou estável em 40,3 KB.
- Validação: os dois perfis compilaram. No relógio, o usuário conferiu
  Calendário (meses, dia, Lembretes e Celular), Relógio (cronômetro contando
  fora do app, timer avisando fora do app, alarmes), Música e Clima. A
  Waveshare não muda: a opção só é ligada no C3.
- Limite: Notificações e Calculadora não entraram neste percurso. Pelas
  medições anteriores, somam cerca de 1,2 KB retidos.

### 20/12/2026: Ajustes sumiu (limite de apps)

- Sintoma: Ajustes não aparecia no launcher nem abria pelo atalho rápido
  (`Unknown app: settings` na serial).
- Causa: o C3 registra 12 apps (10 visíveis, mais `watch` e `apps`), mas
  `CHRONVS_MAX_APPS` era 11. O catálogo descartava em silêncio o excedente
  desde a entrada do SMS (`d05baf0`). Qual app sobra depende da ordem dos
  construtores na ligação.
- Correção: limite do C3 em 14 (folga para dois apps), e o catálogo passou a
  registrar `N app(s) dropped: raise CHRONVS_MAX_APPS` em vez de descartar
  calado. Cada vaga custa uma entrada pequena de `app_entry_t`.
- Segundo limite: o launcher (`apps/app_list_app.c`) guardava no máximo 8
  apps visíveis num array fixo, e o C3 tem 9. Ajustes abria pelo atalho
  rápido, mas não aparecia na bandeja. O array passou a usar
  `CHRONVS_MAX_APPS`, com verificação em compilação de que cabe nas
  `MAX_APP_ROWS` (16) linhas recicladas.
- Lição: ao criar um app, confira os dois limites; o do catálogo agora
  aparece no boot, e o do launcher, na compilação.

### 20/12/2026: item 2c, heap do LVGL em 48 KB

- `src/c3/lv_conf.h`: `LV_MEM_SIZE` de 64 para 48 KB. RAM estática de
  157.312 para 140.928 bytes.
- Cuidado: mudar o `lv_conf.h` não recompilou `lv_mem.c` (o primeiro
  firmware gravado continuava com 64 KB, conferido pelo símbolo
  `work_mem_int` no ELF). Foi preciso apagar
  `.pio/build/esp32_2424s012c/managed_components/lvgl__lvgl/src/misc/lv_mem.c.o`.
- Primeira passagem pelos apps (sem as telas pesadas): pico 25,1 KB com o
  Calendário aberto; 20,8 KB retidos com todos visitados.
- Passagem pelas telas pesadas, com Ajustes de volta (serial de 20/12):
  - pico 35,8 KB com o painel de emojis do SMS (fragmentação 7%, maior
    bloco livre 12,5 KB nesse momento);
  - Calendário com criação de lembrete: 30,3 KB; Relógio com alarme criado:
    27,3 KB;
  - com todos visitados, 25,4 KB retidos e maior bloco livre de 18,2 KB.
  Ajustes retém 4 KB e Notas 1,5 KB.
- Pior caso estimado: 25,4 KB retidos mais os 12,6 KB do painel de emojis,
  cerca de 38 KB, com 11 KB de folga. Nenhum reinício ou falha de alocação.
- Candidato seguinte, se faltar folga: liberar também Ajustes ao sair.

### 20/12/2026: item 3, compositor de texto separado

- Novo `c3/text_composer.c/.h` com o título, o contador, a caixa de texto,
  o teclado multitoque e o painel de emojis. API:
  `chronvs_text_composer_create()` (página, título, limite, aviso de texto
  vazio, `on_submit`, `on_back`), `_load()` (rascunho), `_poll()` (expira a
  letra pendente) e `_close_emoji()`. O compositor esquece seus objetos em
  `LV_EVENT_DELETE` do teclado, quando a página dona é apagada.
- `c3/phone_notification_ui.c` caiu de 739 para 469 linhas e ficou com
  lista, detalhe, cartão de chegada e envio da resposta. A API
  `chronvs_notification_view_compose()` não mudou; o SMS segue igual.
- RAM estática: +104 bytes (estados de gesto próprios do compositor).
- Regressão encontrada no teste e corrigida: unifiquei a verificação de
  gesto dos três estados (teclado, caixa de texto, emojis). Fechar os
  emojis com o arraste para a direita deixa `emoji_input.consumed` ligado
  até o painel ser tocado de novo, e ele já não existe; com isso, todas as
  teclas pararam de responder. Agora cada manipulador confere só o estado
  dos próprios objetos.
- Validação: os dois perfis compilaram. No relógio, o usuário conferiu o
  SMS (emojis, fechar com gesto, teclas, envio), o rascunho da resposta de
  notificação e o envio de uma resposta a uma notificação de SMS.

### 20/12/2026: item 4, gesto de excluir comum

- `ui/app_input.c/.h` ganhou `chronvs_ui_swipe_delete_t` e
  `chronvs_ui_swipe_delete_bind()`, com os mesmos limites do gesto de voltar
  (mais de 80 px, 20 px de dominância). Marca como consumidos até dois
  estados de gesto e chama `remove(id)` por `lv_async_call`. O id fica no
  `user_data` do objeto, que nenhum outro código do projeto usa.
- Notificações (linhas e detalhe) e SMS (contatos) trocaram suas cópias
  pelo auxiliar. RAM estática: +32 bytes.
- Validação: os dois perfis compilaram. No relógio, o usuário conferiu
  excluir linha e detalhe de notificação, excluir contato, tocar para abrir
  e arrastar para a direita para voltar, sem exclusão.

### 20/12/2026: item 5, construtor comum de rótulo

- `ui/Relogio_widgets.c/.h` ganhou `chronvs_Relogio_text(parent, texto, y,
  largura, fonte, modo)`: rótulo centralizado com largura de referência.
  `LV_LABEL_LONG_DOT` também fixa a altura em uma linha.
- Nove cópias locais de `label()` passaram a chamá-lo: reticências em
  Notificações, compositor e SMS; corte em Calendário, Clima, GPS e Corrida
  (estes dois só na Waveshare); quebra em Celular e Lembretes do Calendário.
  O `label()` do Notas é diferente (posição x e sem centralizar) e ficou.
- Firmware do C3 800 bytes menor; RAM igual. Os dois perfis compilaram.
- Validação: o usuário passou pelas telas no relógio, desconectado do PC, e
  os textos ficaram iguais. A Waveshare só foi compilada.
- Achado à parte: uma notificação do app de tempo mostrou um quadrado depois
  de "Predominantemente nublado". O quadrado é o substituto do LVGL para um
  caractere sem glifo nas fontes do C3. Falta identificar qual é.

### 21/12/2026: item 6, editor de texto compartilhado

- `core/Notas_text.c/.h` ganhou `Notas_shared_editor`, usado por Notas,
  Lembretes e o compositor (resposta e SMS). Cada dono se identifica pela
  sua função de liberação: `Notas_editor_claim()` chama a do dono anterior
  antes de trocar e diz se o editor ainda guarda o texto de quem pediu;
  `Notas_editor_owned()` só consulta, para timers e desenho.
- O cartão de notificação abre a resposta por cima do app aberto, sem
  ocultá-lo. Por isso:
  - Notas salva a nota ao ceder o editor e a recarrega, com o cursor, no
    próximo toque ou ao voltar ao app. O salvamento periódico, o salvamento
    ao sair e o traço da letra pendente só agem quando Notas é o dono, para
    nunca gravar o texto da resposta na nota;
  - Lembretes guarda o título em `draft.title` ao ceder e o recarrega no
    próximo toque ou ao reabrir a etapa do título;
  - o compositor não guarda nada: se Notas ou Lembretes digitaram nesse
    meio tempo, a resposta recomeça em branco.
- Limite: se a gravação da nota falhar no momento de ceder o editor, o
  texto ainda não salvo se perde. A falha de gravação já aparece na tela
  como "Falha ao salvar".
- RAM estática do C3: 140.928 → 138.984 bytes (−1.944). Os dois perfis
  compilaram.
- Validação: no relógio, o usuário conferiu a nota intacta depois de
  responder pelo cartão por cima do Notas, o título de lembrete preservado
  e o uso normal de Notas, Lembretes, SMS e resposta. A serial não mostrou
  reinícios; pico do heap do LVGL de 31,8 KB. A Waveshare só foi compilada.

### 21/12/2026: item 7, calendário gravado sem cópia

- `services/phone_calendar.c` deixou de copiar o banco de eventos para
  `snapshot` (1.204 bytes estáticos) antes de gravar. A NVS não pode rodar
  sob a trava de interrupções, então o banco é gravado como está: `dirty` é
  zerado antes da gravação, e uma mudança vinda do Bluetooth nesse meio
  tempo o liga de novo, o que regrava o banco 2 s depois.
- Limite: se o relógio desligar nesses 2 s, o banco salvo pode ter um
  evento repetido ou faltando, corrigido na próxima sincronização.
- RAM estática do C3: 138.984 → 137.768 bytes (−1.216). Os dois perfis
  compilaram.
- Validação: um evento novo ("ola", 16h) chegou do Gadgetbridge depois de
  uma sincronização forçada, e continuou no relógio, sem repetição, depois de
  um reinício. A serial estava desconectada na chegada do evento (a caixa
  impede o conector USB-C de entrar até o fim), mas o firmware anterior
  nunca recebeu esse evento, então ele foi gravado pelo código novo. A
  Waveshare só foi compilada.

### 21/12/2026: ponto médio nas notificações

- O quadrado depois de "Predominantemente nublado" era o ponto médio "·"
  (U+00B7), que o Android usa para separar campos. O usuário o descreveu
  como um ponto alto no meio da linha. A Montserrat embutida do LVGL cobre
  ASCII, "°" e "•", mas não "·".
- `scripts/generate_Notas_font.py` passou a incluí-lo no suplemento, e
  `c3/Notas_glyphs.inc` e `ui/Notas_font.c` foram regenerados. Os dois
  perfis compilaram; RAM igual.

### 21/12/2026: item 8, fila de envio separada

- Novo `c3/phone_outbox.c/.h`: fila de comandos (música, encontrar celular,
  chamada), vaga única de resposta ou SMS, e as funções públicas que as
  preenchem (`chronvs_c3_phone_send`, `_reply`, `_sms`, `_reply_state`,
  `_commands_sent`), que continuam declaradas em `c3/phone_time.h` para os
  apps não mudarem.
- A sessão chama `chronvs_phone_outbox_send(conexão, send_line)` no início
  de cada rodada de envio. Uma linha recusada interrompe a rodada, como
  antes. `_waiting()`, `_discard_expired()` e `_clear()` substituem o acesso
  direto à fila em `phone_time.c`.
- `phone_time.c` passou de 548 para 475 linhas e ficou com a sessão BLE, o
  pedido de clima, o calendário e a resposta ao "encontrar relógio". Os
  textos de log são os mesmos. RAM estática do C3: −8 bytes. Os dois perfis
  compilaram.
- Validação: no relógio, o usuário testou música, volume, encontrar
  celular, resposta a notificação e SMS. A serial registrou 20 comandos
  enviados (tocar/pausar, tocar e parar o celular, volume) e 2 "Reply or
  SMS sent", sem reinícios. A Waveshare só foi compilada.

### 21/12/2026: item 9, logs de diagnóstico em DEBUG

- Passaram para `ESP_LOGD` 15 registros dos testes de 19/12:
  - visualizador de notificações: tempo de montagem das páginas, toques e
    gestos no cartão (tocado, ignorado, dispensado, expirado), cartão
    mostrado com a tela apagada, teclado de resposta aberto, toque ignorado
    e exclusão no relógio;
  - sessão Bluetooth: anúncio, tempo até conectar, tempo até ativar as
    notificações UART, parâmetros do link, pedido de link lento e início da
    janela periódica.
- Ficaram em INFO os eventos que mostram o que aconteceu: notificação
  recebida, resposta, SMS e comandos enviados, hora e clima aplicados,
  pedido de calendário, desconexão e o resumo de cada janela Bluetooth.
- O nível máximo de log do C3 é INFO, então os registros em DEBUG nem
  entram no firmware: 1.884 bytes a menos de flash. RAM igual. Os dois
  perfis compilaram.
- Validação automática, a pedido do usuário: um firmware de teste
  temporário, nunca commitado, enviou um SMS ao número do próprio usuário,
  esperou a notificação voltar e a respondeu. A serial registrou o envio,
  a chegada pelo app de mensagens e a resposta, além de hora, clima,
  calendário e o resumo da janela Bluetooth. Nenhum dos 15 registros
  rebaixados apareceu, e não houve reinícios. O teste foi retirado e o
  firmware normal regravado.
- Limite: os logs do cartão de notificação dependem de toque na tela e
  não foram exercitados; a mudança ali foi só a troca de nível.

### 21/12/2026: item 10, linha de recepção mantida em 4 KB

- Medição temporária, retirada depois: o relógio registrou o tamanho da
  maior linha recebida desde o boot, só com o tipo da mensagem. Numa
  sincronização normal, a linha de hora teve 155 bytes e a de clima, 168.
- Limites do Gadgetbridge (`BangleJSDeviceSupport.java`, leitura de
  21/12): notificação com título e assunto de 80 caracteres, corpo de 400 e
  remetente de 40; calendário com título de 40, descrição de 200 e local de
  40; informação de música sem limite. Na codificação, letras acentuadas
  ocupam 4 bytes (`\xHH`) e cada emoji, 12 (`\uXXXX\uXXXX`).
- Pior caso: uma notificação de 400 caracteres cheia de emoji passa de
  3,5 KB. Com 2 KB ela seria descartada inteira, então a linha fica em
  4 KB. O aviso "RX line over ... dropped" continua avisando se alguma
  linha não couber.

### 21/12/2026: o C3 vira o único relógio

A Waveshare ESP32-S3-Touch-LCD-1.46 quebrou, e o C3 passou a ser o relógio
oficial. Todo o código dela continua na branch `arquivo/waveshare-s3`, cópia
exata do `af82db3`. Com isso, o item 11 deixou de fazer sentido.

Etapa 1, arquivos que o C3 não compilava: apps GPS, Corrida e Laboratório de
voz; `src/main.c` e `src/lv_conf.h`; quase todo `src/platform/`; serviços de
AGNSS, GPS, bateria, RTC, SD, som, voz, TailTiny e NTP da Waveshare; recortes
de círculo e arco; scripts, docs, PDFs, `tools/voice/` e os testes desses
módulos. O CMake e o `platformio.ini` (de 45 para 5 ambientes) só montam o C3.
O firmware ficou com o mesmo tamanho.

Etapa 2, código que o C3 compila:

- Os ramos `#if` da Waveshare e das flags de diagnóstico dela saíram de 28
  arquivos, ficando só o lado do C3. `CHRONVS_COMPACT_C3` deixou de existir.
- Saíram o cabeçalho de medição do display (as chamadas não faziam nada no
  C3), os caches do mostrador de 412 px, os cabeçalhos de recorte e de som, o
  leitor de JSON da Open-Meteo e o código de bateria do painel rápido, que
  ficava depois de um `return`.
- Saíram as funções públicas sem uso: `chronvs_Relogio_next_wake_ms`,
  `chronvs_app_preview`, `chronvs_ui_style_slider`,
  `chronvs_system_ui_set_battery`, `chronvs_weather_error`,
  `chronvs_weather_request_update` e o gancho de temperatura ambiente do
  mostrador. `esp_http_client` e `mbedtls` saíram das dependências.
- O gerador da fonte de acentos ficou só com a saída do C3 e lê a Montserrat
  de `managed_components`. O arquivo gerado é idêntico ao atual.
- Testes no PC: Notas, Relógio e Clima agora compilam o código do C3. O teste
  do Clima foi reescrito para o caminho do celular. Os três testes de
  interface (Notas, Calendário e Clima) conferiam pixels da tela de 412 px e
  saíram; a interface do C3 é validada no relógio.

Validação: builds do C3 e do teste da bandeja; calculadora, Notas, Relógio,
Clima e protocolo do celular passam no PC; firmware 1.703.028 bytes (-186);
gravado na COM4.
O usuário conferiu mostrador, painel rápido, launcher, apps e celular.

Etapa 3, documentação: `AGENTS.md`, README, `interface.md`, `apps.md` e
`weather.md` reescritos só para o C3; `esp32-2424s012c.md` sem referências
ao perfil antigo. Todos os links e âncoras entre os documentos resolvem.

# Interface, gestos e energia

Comportamento observável do Chronvs no ESP32-2424S012C (GC9A01 redondo de
240 × 240). O hardware e o Bluetooth estão em
[`esp32-2424s012c.md`](esp32-2424s012c.md); o runtime de apps, em
[`apps.md`](apps.md).

## Medidas de referência

Os layouts são escritos para uma tela de referência de 412 px e convertidos
na montagem por `CHRONVS_PX()` (`ui/layout.h`). As medidas deste documento
estão nessa referência, salvo indicação. Exemplos no painel real:

| Referência | No C3 |
| --- | --- |
| Círculo de atalho, 70 px | 41 px |
| Pílula de ação, 54 px de altura | 31 px |
| Abrir bandejas, 120 px de arraste | ~70 px |
| Gesto de voltar, 80 px horizontais e 20 px de folga | 47 px e 12 px |
| Zona de fechamento do launcher, 60 px superiores | 35 px |

As fontes Montserrat são escolhidas para o tamanho nativo (`CHRONVS_FONT_*`).
O suplemento de acentos tem 12 px; os emojis, 14 px no texto e 28 px no painel.

## Camadas da interface

```text
lv_scr_act()
├── content_layer        apps ativos e prévias de navegação (core/app_manager.c)
└── settings_panel       painel global de acessos rápidos (ui/system_ui.c)

lv_layer_top()
├── wake_guard           consome o primeiro toque com a tela apagada
├── power_menu           confirmação de desligamento (c3/power_menu.c)
├── Relogio_alert        aviso de timer, alarme, lembrete ou evento
├── phone_call           chamada recebida
├── phone_notification   cartão e telas de notificação
└── ota_ui               progresso da atualização do firmware (c3/ota_ui.c)
```

Cada app é criado na primeira abertura. Ao sair, apps sem estado visual a
preservar liberam a tela (veja [`apps.md`](apps.md)). O painel rápido é
global e fica acima do conteúdo.

## Navegação por gesto

Gestos navegam e toques selecionam ou executam ações. Em sequências,
arrastar de baixo para cima avança e de cima para baixo retorna; arrastar
para a direita volta um nível. Não há botão Voltar no topo, setas que
dupliquem gestos nem título que só repete o nome do app.

Toda tela de app (fora o mostrador e a lista de apps) mostra a hora no topo,
em texto atenuado na fonte das Notas, a 12 px da referência
(`ui/top_clock.c`). Ela muda só uma vez por minuto e some com a tela
apagada. Título de página é opcional: só onde orienta (Cronômetro, Timer,
Alarmes e etapas como "Escolha a hora"), logo abaixo da hora, a 44 px, em
`chronvs_Notas_font` amarela, que tem acentos (a Montserrat só cobre ASCII).
O conteúdo começa abaixo de 44 px. Detalhes da lista em
arco (como em Ajustes) têm até 17 caracteres, para caber numa linha; acima disso terminam
em `...`.

| Tela | Gesto | Resultado |
| --- | --- | --- |
| Mostrador | Arrastar da borda superior para baixo | Abre os acessos rápidos acompanhando o dedo; menos de 120 px cancela. |
| Mostrador | Arrastar para cima | Revela o launcher desde a borda inferior. |
| Mostrador | Arrastar para o lado | Telas rápidas, ao soltar: dedo para a esquerda abre Notificações, para a direita abre Música. Mais de 80 px, com o horizontal maior que o vertical mais 20 px (a partir de 45 px o gesto deixa de ser candidato a launcher ou acessos rápidos). O arraste para a direita dessas telas volta ao mostrador, não ao launcher (`chronvs_app_open_from`). |
| Mostrador | Pressionar 600 ms | Atualiza a hora a cada segundo até soltar ou mover mais de 12 px. |
| Acessos rápidos | Arrastar para cima, inclusive nos controles | Fecha depois de 5 px e consome o clique. |
| Launcher | Tocar uma linha | Abre o app. |
| Launcher | Arrastar para baixo a partir dos 60 px superiores | Volta ao mostrador após 120 px. |
| Qualquer app | Arrastar para a direita | Volta: da tela inicial ao launcher, da subetapa à anterior; cancela confirmações. |
| Listas de notificações e contatos | Arrastar para a esquerda numa linha | Apaga a linha (espelho do gesto de voltar). |

O gesto de voltar confirma com deslocamento horizontal maior que 80 px e
maior que o vertical absoluto mais 20 px. Ao reconhecer, consome o contato
até soltar, para não acionar o controle sob o dedo. Funciona no conteúdo e
nos controles; as exceções estão nas seções de cada app.

As duas bandejas concluem abertura, fechamento e cancelamento em 220 ms com
`ease_out` (`ui/panel_motion.h`). Durante a conclusão, novos contatos na
bandeja são consumidos até soltar. Os movimentos visuais são coalescidos a
cada 20 ms; a árvore LVGL não é invalidada a cada amostra do touch.

Todo app registra atividade real em toques e contatos prolongados por
`ui/app_input.h`, vinculando cada subárvore uma vez. Timers visuais não
contam como interação. O primeiro toque com a tela apagada só acorda.

## Padrão dos controles

Estilos em `ui/control_style.c` e construtores em `ui/Relogio_widgets.c`.

| Uso | Formato |
| --- | --- |
| Atalhos, tempos e dias | Círculos de 70 px; sete opções em 2–3–2 (`chronvs_ui_hex_offsets`). |
| Ação isolada (Criar, Excluir, Parar) | Pílula de 140 × 54 px. |
| Duas ações (Iniciar/Zerar, +5 min/Parar) | Duas pílulas de 120 × 54 px, 12 px entre elas. |
| Rótulo longo | Pílula de 180 × 54 px. |
| Hora ou número | Seletor único (`ui/time_picker.h`): título amarelo em 44, valor em 176 entre círculos **−**/**+** de 70 px em x ±122 (segurar repete; o valor dá a volta, 23 → 00) e **Deslize para cima** em 370. Uma hora aparece inteira, `23:00`, com a parte em edição em amarelo. Um valor por etapa: subir avança, descer ou arrastar para a direita volta, também a partir dos círculos; a última etapa resume e traz a ação. Usado em Novo alarme, Criar lembrete, Data e hora e Sono. A tela nada desenha sobre o título (no Criar lembrete, a data some nas etapas de hora e minuto). |
| Toda lista | Lista em arco do launcher (`ui/arc_list.c`): disco de 60 px com símbolo em Montserrat 20, título e detalhe na fonte das Notas, esmaecimento nas bordas. A ação de criar (Nova nota, Novo alarme, Criar lembrete, Novo contato) é a última linha, com disco amarelo, `+` e o uso no detalhe (`2 de 12`); cinza quando cheia. Sob um título, as linhas somem antes dele (`chronvs_arc_list_set_top`). |

Conjuntos de sete opções circulares usam sempre a disposição hexagonal
2–3–2; ações complementares ficam abaixo. Paleta: fundo verde escuro
`#26302B`, superfícies `#55634F` (pressionado `#6B7A66`), texto claro e
acento amarelo `#F2B84B`. Sobre a superfície, o amarelo fica em cerca de
3,6:1 e o texto em 5,9:1; com o antigo `#748173` eram 2,3:1 e 3,9:1.
Seleção usa amarelo com texto escuro; desabilitado usa fundo da tela,
contorno e texto atenuado. Os estados são explícitos, sem depender do tema
do LVGL.

## Mostrador

Mostrador analógico com aro de data, disco de minutos e submostradores
fixos de hora (abaixo), dia da semana (acima à esquerda) e temperatura
(acima à direita). Só os ponteiros mudam. O aro gira para alinhar o dia ao
triângulo em 6 horas. Os aros e o disco central vêm de uma imagem RGB565
comprimida na flash (`c3/watch_background.h`), desenhada uma linha por vez;
números, ponteiros e submostradores são vetoriais.

O mostrador fica estático em repouso e atualiza ao acordar ou voltar. A
temperatura usa a última leitura do Clima e mostra `--` sem leitura. Com a
tela apagada, não há renderização.

O Gadgetbridge Chronvs pode trocar esse dial por um mostrador montado no
app (digital, analógico simples, minimal, clima). As mesmas regras de
repouso e atualização valem para eles; veja
[mostradores pelo celular](watch-faces.md).

## Acessos rápidos

```text
            lanterna
 música   perfil  conexão relógio
    (vazio) celular clima
 notific.  brilho  ajustes  câmera
            localizar
```

A colmeia 2–3–2 ganhou em 23/12/2026 um anel de seis círculos em volta
(`chronvs_ui_hex_ring_offsets`): lanterna em cima, Localizar celular
embaixo e, nos lados, os apps mais usados (`ring_apps` em
`ui/system_ui.c`), com os ícones do launcher: Música, Relógio,
Notificações e Câmera. Tocar abre o app e fecha o painel; um app ausente
deixa o círculo vazio, só com o contorno.

Desde 23/12/2026 os símbolos do painel seguem o estilo dos ícones do
launcher (`ui/icon_draw.h`): a forma em amarelo e um detalhe em branco.
A lanterna tem o corpo amarelo e
os raios brancos; Localizar celular, o contorno amarelo com alto-falante e
botão brancos; Ajustes usa o ícone do próprio app. O modo de toque do
celular é um alto-falante amarelo: com som, ondas brancas; silencioso, um
traço branco o corta; vibrar, um celular amarelo com tracinhos brancos dos
lados. O sino fica só com as Notificações. `CHRONVS_RINGER=1` ou `2` no
renderizador do PC mostra o vibrar ou o silencioso.

- **Perfil** (superior esquerdo) alterna `15s`, `30s`, `ON` e `5s`.
- **Conexão** (superior direito) alterna `ON → 2 min → Tela`, os modos de
  Ajustes > Conexão (`ON` é o **Sempre**), e salva na hora ([Energia](#energia)). Entrou em
  24/12/2026 no lugar do **ECO**, que deixou de existir na v0.5.21.
- À esquerda do celular, um círculo vazio, só com o contorno: o **Desligar**
  foi para o fim de Ajustes em 24/12/2026 e a vaga espera um atalho novo.
- **Celular** (centro) mostra o modo de toque do celular (alto-falante com
  ondas, celular vibrando ou alto-falante cortado) sobre a bateria dele (`82%`, `+` carregando; `--` antes da primeira
  leitura). Tocar alterna normal → vibrar → silencioso. Os dados vêm do
  Gadgetbridge Chronvs a cada conexão (`chronvs-phone`); o launcher continua
  no arraste para cima do mostrador. Silenciar exige que o app tenha acesso
  ao "Não perturbe" no Android.
- **Clima** (à direita do celular), cheio como os demais, mostra o ícone e a
  temperatura do cache salvo; sem leitura, sol com nuvem e `--°`. Tocar abre
  o app.
- **Brilho** (inferior esquerdo) alterna `10% → 35% → 50% → 75% → 100%`. Mostra um sol vetorial e o nível sem `%`. O 10% é para
  quarto escuro; ao esmaecer, ele desce a 5%.
- **Ajustes** (inferior direito, engrenagem) abre o app Ajustes.
- **Lanterna** (topo do anel) fecha o painel e acende a tela inteira em
  branco com a luz de fundo em 100%, sem esmaecer nem apagar. Um toque
  apaga a lanterna e volta ao brilho escolhido; sozinha, ela apaga após
  5 min para não gastar a bateria.
- **Localizar celular** (base do anel) abre o app.

Os controles respondem ao soltar. Arrastar para cima a partir de qualquer um
fecha o painel sem acioná-lo; segurar não repete. Modo de iluminação e
perfil ficam na NVS (`light_mode`: 0 = antigo ECO, lido como 35%, 1 = 50%, 2 = 100%, 3 = 75%,
4 = 35%, 5 = 10%).

## Localizar o relógio

Desde 23/12/2026 o pedido de localizar do celular (card **Localizar relógio**
do Gadgetbridge Chronvs, linha `find`) acende a tela, mesmo apagada, no
brilho máximo, numa tela cheia que pisca a cada 500 ms entre amarelo e preto,
com "Tempus" e "Toque para parar". Um toque fecha e encerra o pedido; também
fecha quando o celular manda parar ou depois de 30 s. Enquanto está aberta,
a tela não escurece por inatividade. Com o relógio no sono profundo o pedido
não chega. O relógio responde "Tempus ao alcance" com o sinal em dBm.

## Energia

**Apagar a tela no mostrador:** segurar o vidro por 3 s (com o dedo ou a
palma, movendo no máximo 45 px) ou um toque duplo (dois toques de até
300 ms, a até 400 ms e 40 px um do outro) apagam o display na hora
(`c3/touch_palm.c`). Até os 3 s, segurar mostra os segundos como de
costume. O toque que acende a tela não conta como primeiro toque de um
duplo, e o resto de um contato segurado é ignorado: não clica nem reacende.
Em 22–23/12/2026 tentamos reconhecer a palma, mas o CST816D só informa um
ponto, sem a área do contato: a mesma palma apareceu oscilando em y, em x
ou parada como um dedo. Segurar cobre os dois casos.

| Perfil | Reduz brilho | Apaga |
| --- | ---: | ---: |
| `15s` | 15 s | 45 s |
| `30s` | 30 s | 2 min |
| `ON` | nunca | nunca |
| `5s` | 5 s | 10 s |

Com a tela apagada, o PWM da iluminação vai a 0%, o painel GC9A01 entra em
repouso (`SLPIN`), o refresh do LVGL pausa e o C3 continua consultando a entrada e os avisos. Timer, alarme, lembrete,
evento, chamada ou notificação acendem a tela; o aviso pendente a mantém
acesa.

**Desligar** (no fim de Ajustes) pede confirmação (**Cancelar** ou arrastar para a direita
volta a Ajustes). Confirmar põe a tela e o C3 em repouso profundo; o toque
o acorda enquanto o IP5306 mantiver a alimentação. Alarmes, timers e
janelas Bluetooth ficam inativos durante o repouso.

**Conexão** (Ajustes > Conexão, desde 24/12/2026) escolhe como o relógio
fala com o celular. O app Gadgetbridge Chronvs também troca o modo; com o
relógio dormindo, a troca chega na próxima conexão:

- **Sempre** (padrão): conexão mantida, com sono leve de tela apagada. Avisos
  chegam na hora. Sem o celular, desce de etapa sozinho (pedido de 01/01/2027;
  compilado, falta testar no relógio). O tempo conta da primeira busca que falha:
  - até 10 min: sono leve, com uma busca a cada 3 min;
  - de 10 min a 1 h: como **A cada 2 min** (e a cada 5 min após 3 falhas);
  - depois de 1 h: hiberna, com uma busca por hora e outra sempre que a tela
    acende.

  Ao achar o celular, volta na hora à conexão mantida. Se ele voltar a ficar por
  perto sem ninguém tocar no relógio, os avisos podem demorar até 5 min na
  segunda etapa e até 1 h na terceira. Alarmes e lembretes continuam valendo.
  O modo escolhido em Ajustes não muda.
- **A cada 2 min**: ao apagar a tela, repouso profundo, com uma conexão curta
  a cada 2 min. Avisos e chamadas atrasam até cerca de 2 min. Sem achar o
  celular 3 vezes seguidas, tenta a cada 5 min até achá-lo ou a tela acender.
- **Ao ligar a tela**: conecta só com a tela acesa, em 2 s a cada toque, também
  no horário de sono; apagada, repouso profundo sem despertar periódico. Avisos
  aparecem depois do toque. Só um alarme,
  lembrete ou evento do calendário o acorda, e se o IP5306 cortar a
  alimentação antes, **o alarme não toca** e é preciso ligar pelo botão.

Nos dois últimos, um despertar pelo temporizador mantém a tela apagada e abre
a janela Bluetooth em 2 s; uma notificação acende a tela, e sem novidades ele
volta a dormir. Em **A cada 2 min**, um toque conecta em 2 s se a última
conexão tiver mais de 1 min ou se a última tentativa falhou; senão, mantém a agenda, que fica na memória do
RTC. As notificações também sobrevivem ao repouso. A conexão fica aberta enquanto a tela estiver acesa, e o
toque com a tela apagada leva cerca de 0,7 s (boot). O horário de sono vale em
todos, mas em **Ao ligar a tela** os despertares de hora em hora só começam
se o relógio for tocado dentro do horário. Timer, cronômetro, soneca e
chamada impedem o repouso, e no perfil **SEMPRE LIGADA** a tela não apaga,
então nenhum modo economiza.

**Horário de sono** (Ajustes > Sono ou o app Gadgetbridge Chronvs): dentro
da janela, por exemplo 23:00 às 07:00, a tela reduz o brilho após 8 s e apaga
após 15 s em qualquer perfil, e as janelas Bluetooth periódicas só abrem nos despertares de hora em hora
(abaixo). Com a tela apagada, o relógio entra no mesmo repouso profundo do
Desligar, programado para acordar em até 1 h, no fim da janela ou 90 s
antes do próximo alarme ou lembrete (o relógio lento do C3 deriva). Se
faltarem menos de 3 min, espera acordado com a tela apagada. Não dorme com
timer, cronômetro, soneca ou aviso pendente, chamada, OTA ou conexão em
andamento. Ao acordar pelo temporizador, a tela continua apagada até um
toque; um toque à noite acende normalmente e, ao apagar, ele volta a dormir.

Desde 23/12/2026, o repouso noturno dura no máximo 1 h: o relógio acorda
pelo temporizador com a tela apagada, conversa alguns segundos com o
celular e volta a dormir. Notificações e chamadas que chegam nesses
despertares não acendem a tela; ao acendê-la, a lista de não lidas aparece
como de costume. O motivo está em
[Horário de sono](esp32-2424s012c.md#horário-de-sono): um repouso da noite
inteira deixou o IP5306 cortar a alimentação.

## Launcher

Lista em arco com rolagem circular nos dois sentidos, sem inércia. Ícone de
44 px em disco de 60 px e nome, com fade nas bordas. Ícone e nome abrem o
mesmo app; um arraste não gera clique. Para abrir, o toque começa numa
linha visível e não passa de 8 px. Os 60 px superiores ficam reservados
para fechar. A primeira abertura centraliza a lista; as seguintes preservam
a rolagem.

Ícones vetoriais (`create_icon`), com silhueta e símbolo próprios por app,
legíveis em 44 × 44 px, todos com os traçadores de `ui/icon_draw.h`:

- traço único de 2 px no painel (`CHRONVS_PX(3)`), pontas arredondadas;
- amarelo de acento, com no máximo um detalhe em texto claro, nunca mais
  fino que o traço; nada de 1 px nem de texto (dígitos com menos de 10 px
  borram);
- disco do launcher na cor das superfícies (`CHRONVS_ICON_BADGE`,
  `CHRONVS_UI_SURFACE`).

Desenhos: Ajustes engrenagem, Clima sol atrás de nuvem clara, SMS balão com
reticências, Relógio cronômetro, Notificações sino em contorno, Música duas
notas ligadas, Notas folha pautada, Navegação seta grossa de curva, Câmera
corpo com visor e lente clara, Calendário folha com argolas e um dia
marcado, Calculadora com operadores.

`tests/run_ui_render.ps1` compila no PC o mesmo LVGL e `lv_conf.h` do
firmware e grava em `.pio/host-tests/ui-render/` o mostrador, as páginas do
launcher, a tela inicial de cada app e `icons.png`, a folha com todos os
ícones (`-Badge 0x...` testa outro disco). Confira essa folha a cada ícone
novo ou alterado.

## Relogio: cronômetro, timer e alarmes

Abre no cronômetro. Subir abre o timer; subir de novo abre os alarmes;
descer retorna. Dentro da lista rolada de alarmes, descer só rola.

O timer oferece 1, 5, 10, 15, 30, 60 e 120 minutos em 2–3–2. Ao terminar,
o aviso mostra sete opções de extensão (`+1` a `+120`) e **Parar**.

Até 12 alarmes locais na NVS. A criação usa o seletor de hora (**−**/**+**,
etapas de hora e minuto; subir avança, descer retorna) e sete dias em
2–3–2 com **Criar**. A lista mostra hora e dias (`Dias úteis`, `Todo dia`,
`Uma vez` ou as abreviações) e termina em **Novo alarme**. O alarme toca com **+5 min** e **Parar**. Alarmes do
celular aparecem como **Celular** e são editados no Gadgetbridge. Avisos
simultâneos ficam em fila, com prioridade para o timer.

## Notas

Lista das notas, mais recentes primeiro, com a primeira linha como título e
a segunda como detalhe; termina em **Nova nota** (até 12). O editor tem teclado
multi-tap de 20 círculos em 6–6–5–3, com acentos nos grupos, Shift, `#+=`
para símbolos e 😀 para a grade de emojis. Tocar no texto posiciona o
cursor, arraste vertical rola e arrastar para a direita salva e volta. A
lixeira pede confirmação. Grupos e limites em [`apps.md`](apps.md#notas).

## Calendário

Mês do relógio, com mês e ano como título ("Dezembro 2026") abaixo da hora,
semana começando no domingo, sem setas: subir avança e
descer retorna um mês, inclusive sobre a grade. **Hoje** volta ao mês
atual. Tocar um dia abre o detalhe, com distância até hoje e as pílulas
**Lembretes** e **Celular**. **Celular** lista os eventos do Gadgetbridge
daquele dia, só para leitura. Na grade, ponto amarelo marca lembretes
locais e ponto claro marca eventos do celular. Eventos com horário mostram
**Evento do celular** na hora de início; eventos de dia inteiro não avisam.

## Clima

Tela única, sem título, com cidade, ícone, temperatura, condição, sensação,
umidade, mínima e máxima, idade da leitura e a fonte (**Gadgetbridge**). Os
dados vêm só do celular; sem leitura, só `--°C`, **Sem dados** e
**Aguardando o celular**, sem cidade nem fonte. Com o app
na tela, a conexão Bluetooth fica mantida. Arrastar para a direita volta.
Detalhes em [`weather.md`](weather.md).

## Calculadora

Visor e 20 teclas circulares de 54 px desenhadas por um único objeto:
números e operadores em 4 × 4, `C`/`(` à esquerda e `DEL`/`)` à direita.
O toque vale para a tecla em que começou e ainda está ao soltar. Até 64
caracteres, precedência, parênteses e sinal unário; resultados com até 12
algarismos significativos.

## Ajustes

Lista em arco, como no SMS e nas notificações (`ui/arc_list.h`). Cada linha
mostra o valor atual na segunda linha, e novas opções entram como novas
linhas:

- **Data e hora** (`22/12  10:55` ou **Hora por acertar**): hora, minuto,
  dia, mês e ano no seletor compartilhado, uma etapa por vez, e um resumo com
  **Salvar**; fuso São Paulo.
- **Sono** (`23:00 às 07:00` ou **Desligado**): hora e minuto de dormir e de
  acordar, depois um resumo com **Ativar** ou, se já ativo, **Desligar** e
  **Salvar**. Comportamento em [Energia](#energia).
- **Conexão** (**Sempre**, **A cada 2 min** ou **Ao ligar a tela**): uma
  pílula por modo, a em uso preenchida, e abaixo o que muda nos avisos. Tocar
  salva e aplica na hora. Comportamento em [Energia](#energia).
- **Hora pelo celular** (**Toque para sincronizar** ou o estado da
  conexão): conexão de até 1 min com o Gadgetbridge.
- **Localizar celular**: **Tocar no celular** e **Parar toque**.
- **Firmware** (a versão em uso): versão, data do build e partição, a pílula
  **Atualizar** e uma linha de estado (**Atualiza pelo Gadgetbridge**,
  **Conectando ao celular...**, **Procurando...**, **Já está atualizado**,
  **Celular sem internet**, **Baixando a versão nova...** etc.; veja
  `docs/ota.md`). Enquanto procura, o Bluetooth fica aberto; arrastar para a
  direita cancela.
- **Desligar** (última linha): confirmação e repouso profundo até um toque.

Arrastar para a direita volta um nível.

## Notificações

Uma notificação acende a tela com um cartão: app e horário, título, até três
linhas, **+N não lidas** e **Toque para abrir**. Sem toque, some após 15 s
(cada toque renova o prazo). Arrastar para a direita descarta e marca como
lida. O cartão não aparece durante chamada, aviso ou resposta em digitação.

Ao acender com não lidas, aparece a lista delas (ou o detalhe, se houver
uma só). O detalhe tem texto completo com rolagem e, quando o Gadgetbridge
informa `reply`, **Responder**: teclado de até 120 caracteres com emojis e
✓ para enviar. O estado aparece como **Resposta na fila...**, **Resposta
enviada** ou **Resposta não enviada** (após 60 s). Cada notificação aceita
uma resposta; depois o relógio usa a mais recente da mesma conversa, ou
mostra **Respondida**.

Com o fork Gadgetbridge Chronvs, a foto da notificação aparece no detalhe,
acima do texto, com até 160 px no lado maior, rolando junto com ele. Se a
foto chegar com o detalhe aberto, ela entra sozinha. Tocar na foto a abre em
tela cheia, em 1:1 (até 240 × 240, com os cantos cortados pela tela
redonda). Tocar de novo ou arrastar para a direita volta ao detalhe.
[Fotos nas notificações](notification-pictures.md).

**Notificações**, no launcher, guarda as dez mais recentes em RAM, com o
mesmo detalhe e resposta. Arrastar para a esquerda apaga do relógio.

A grade de emojis tem 4 × 3 células: **abc** com a página (`1/28`) e 11
emojis por página. Os usados vêm primeiro, o último no topo, e os demais seguem
na ordem do conjunto. A grade não muda enquanto está aberta: o emoji tocado
sobe na próxima vez que ela abrir, e a ordem fica salva no relógio. Nela, a troca de página exige só 40 px verticais com
10 px de folga, porque a grade é baixa.

## SMS, Música e chamadas

**SMS** lista até 10 contatos e termina com **Novo contato** (nome com o
teclado de texto, número com teclado numérico 4 × 3 e **Salvar**). Tocar
num contato abre o teclado da mensagem; arrastar para a esquerda exclui.
A última linha mostra o estado do envio.

**Música** mostra faixa e artista, com anterior, reproduzir/pausar,
próxima e volume **−**/**+** do celular.

Uma chamada acende a tela com nome, número, **Recusar** e **Atender**; em
chamada, **Encerrar**. Depois do toque, aparece **Enviando...**. A tela
some quando a chamada termina ou após 5 s sem conexão e não responde ao
gesto de voltar, como os avisos.

## Atualização do firmware

Quando o celular envia uma atualização ([ota.md](ota.md)), o relógio acende a
tela e a mantém acesa até o fim, como numa chamada. A tela cobre tudo:

- anel de 380 px em volta, com trilho `CHRONVS_UI_SURFACE` e progresso
  amarelo (`chronvs_ui_style_arc`, sem o botão de arraste), começando no
  topo;
- **Atualizando** em amarelo (fonte do Notas, por causa dos acentos), a
  porcentagem em Montserrat 28 e **Mantenha o celular por perto** em texto
  apagado;
- depois da verificação, **Atualizado** e **Reiniciando...** com 100%;
- numa falha, **Falha na atualização** e **O firmware atual continua**, com
  o anel parado em cinza por 4 s.

A tela consome os toques e não responde ao gesto de voltar: o relógio
reinicia logo depois. Ela só redesenha quando a porcentagem muda.


## Câmera

Disparador remoto da câmera do celular. Ao abrir, pede ao Gadgetbridge que
abra a câmera e mantém o Bluetooth ligado enquanto o app está na tela. O
anel central de 150 px (borda amarela) tira a foto; abaixo, o estado:
`Conectando...`, `Abrindo a câmera...`, `Câmera aberta`, `N fotos tiradas`,
`A câmera não abriu`. Sair (arraste para a direita) fecha a câmera.

## Navegação

Rota do Google Maps, OsmAnd ou outro app que o Gadgetbridge leia (ative o
app de navegação nas configurações do Gadgetbridge). Mostra uma seta
amarela desenhada pela manobra (seguir, curvas leves, normais e fechadas,
manter à esquerda/direita, retorno, rotatória), a distância até a manobra
em fonte de 48 px, a instrução em até duas linhas e `Chegada HH:MM`. Sem
passo nos últimos 10 minutos, pede para iniciar a navegação no celular. O
Bluetooth fica ligado com o app na tela.

## Relógio: próximo alarme do celular

Na lista de Alarmes, abaixo do título, `Celular 07:30` (com o dia da semana
se não for hoje) mostra o próximo alarme do app de relógio do Android, até 6
dias à frente. É só informativo: quem toca é o celular.

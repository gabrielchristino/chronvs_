# Interface, gestos e renderização

O perfil isolado `panel_autotest` de 19/11/2026 abre, fecha e cancela as
bandejas reais por 42 gestos programados, passando pelo driver de entrada e
handlers normais do LVGL. Reserva temporariamente a entrada física e a
restaura ao terminar; não muda a interface padrão nem suas preferências.
Trajetórias, medidas e limites em [`panel-autotest.md`](panel-autotest.md).
As variantes de recorte, cache e otimização conservam esses mesmos gestos.
Somente `panel_autotest_icache32_weather` estende a reserva de entrada após
os 42 casos para uma consulta real do Clima, retornando ao mostrador ao terminar.
É uma exceção de diagnóstico para verificar o orçamento de memória durante TLS.

Ensaio isolado de gelatina/TE de 19/11/2026: os ambientes `display_scan` e
`display_scan_te` acrescentam uma bancada temporária sobre o mostrador.
A cena alterna fundo liso/mostrador a cada oito segundos e direita sai para o
launcher; enquanto a bancada está aberta, intercepta os gestos de abertura dos painéis. AUTO/ECO,
atividade real e primeiro toque de despertar são preservados. O candidato
aguarda TE somente antes da primeira faixa, com timeout e fallback. Não altera
o firmware padrão nem os parâmetros validados. Procedimento e limites em
[`display-scan.md`](display-scan.md).
O perfil de continuação `display_scan_detail` reserva os primeiros 40 segundos
de tela ativa para a bancada automática, sem navegação por toque nesse intervalo;
depois remove a bancada e abre o launcher. O menu Energia continua disponível.
Essa exceção é exclusiva do teste, após uma saída antecipada sem confirmação
visual no primeiro ensaio. O candidato TE isolado não melhorou perceptivelmente
a gelatina, conforme retorno do usuário.

O padrão adotado após confirmação de melhora em 19/11/2026 conserva o desenho e os gestos normais, com
cache comprimido do mostrador congelado e 16 máscaras de círculo. Não abre
bancada nem habilita espera TE. Hora exibida e temperatura invalidam o cache;
redesenhos incidentais reutilizam os pixels já compostos. A construção inicial
continua vetorial, sem redraw extra. Os buffers LVGL permanecem duplos de
`1/20`, com pool de 128 KiB, refresh de 20 ms e QSPI síncrono de 2 KiB. O cache
reserva 96 KiB de dados RLE em PSRAM, separadamente do pool e dos buffers.
O usuário confirmou melhora clara da gelatina na versão silenciosa
`display_scene_quiet`; isso não afirma ausência total do efeito. Medidas e
testes de equivalência de pixels estão registrados em `display-scan.md`.
Após medir as bandejas reais e repetir o fluxo HTTPS do Clima, o padrão usa
também cache de instruções de 32 KiB, conservando dados de 32 KiB/linha de
32 bytes. Isso reduz os tempos sem mudar desenho, gestos ou cadência; os picos
medidos ainda ficam acima dos 20 ms. Troca de RAM e resultados em
[`panel-autotest.md`](panel-autotest.md).

Este documento descreve o comportamento observável da interface e os limites
que devem ser preservados no display SPD2010 de 412 × 412 pixels.

## Camadas da interface

```text
lv_scr_act()
├── content_layer                 apps ativos e prévias de navegação
│   ├── watch                     mostrador
│   ├── apps                      lista de aplicativos
│   ├── Relogio                   cronômetro, timer e alarmes
│   ├── Notas                     notas, editor e teclado multi-tap
│   ├── calculator                calculadora
│   ├── weather                   clima de São Paulo
│   ├── gps                       posição e diagnóstico GNSS
│   ├── run                       corrida e registros no SD
│   └── Calendario                calendário mensal e detalhe da data
└── settings_panel                painel global de acessos rápidos

lv_layer_top()
├── wake_guard                    consome o primeiro toque com tela apagada
├── power_menu                    confirmação de desligamento/reinício
└── Relogio_alert                 aviso opaco em tela cheia
```

`content_layer` é administrada por `core/app_manager.c`. Cada app é criado
preguiçosamente na primeira abertura e depois apenas ocultado ou exibido. O
`settings_panel` é global e fica acima dessa camada; por isso ele continua
disponível sobre o mostrador sem pertencer a um app.

## Navegação por gesto

### Botão físico de energia

Segurar o botão PWR por cerca de 2 segundos abre uma confirmação global
opaca sobre a tela atual e acende o backlight, inclusive após light sleep.
O menu Energia oferece três círculos de 90 × 90 px em triângulo invertido:
Reiniciar no alto à esquerda, centro (153, 180); Desligar no alto à direita,
centro (259, 180); Cancelar centralizado embaixo, centro (206, 272).
Os dois botões superiores têm 16 px de separação.
O tamanho ampliado, solicitado pelo usuário para facilitar o toque, é uma
exceção local ao padrão de círculos de 70 px. Os ícones são
seta circular (**Reiniciar**), energia (**Desligar**) e X
(**Cancelar**), usando símbolos LVGL em Montserrat 48. Cancelar usa o estilo
de contorno; os demais usam a superfície comum. Somente tocar no ícone de
Desligar ou Reiniciar executa a ação.
Continuar segurando o botão não desliga nem reabre a janela; é necessário
soltar antes de uma nova pressão prolongada. O botão mantido no boot é ignorado
até ser solto. Contatos de touch já iniciados são consumidos ao abrir o menu.

Cancelar ou arrastar para a direita (>80 px e predominância horizontal de
20 px), inclusive sobre os botões, fecha a janela e preserva a tela anterior.
Toques e contatos prolongados reiniciam a inatividade; o menu segue AUTO/ECO
e o primeiro toque com a tela apagada apenas a acorda. Avisos de timer/alarme
podem aparecer sobre o menu e mantêm sua prioridade normal.
Ao confirmar uma ação, o app atual recebe `on_hide` para salvar edições.
Desligar corta a alimentação da bateria; com USB conectado, apaga o backlight
e entra em deep sleep até reset. Reiniciar usa o reset por software do ESP32.
Build e simulação não substituem a validação física deste fluxo no relógio.

Validação: build padrão e teste integrado LVGL (`run_Relogio_ui.ps1 -System`)
passaram, incluindo confirmação explícita, cancelamento por toque/gesto e
primeiro toque reservado ao despertar. Em 06/11/2026, o firmware foi gravado
pela COM3 após entrada manual em BOOT, com hashes de todas as imagens
verificados e reset automático. A operação física do botão, do menu e das
ações de energia foi confirmada pelo usuário. A troca posterior para círculos
com ícones ainda requer avaliação visual e de interação no dispositivo.
Essa versão com ícones também foi gravada em 06/11/2026 pela COM3, com todos
os hashes verificados e reset automático, sem BOOT manual, após selecionar
ON, desativar ECO e reconectar o USB. Isso é compatível com a limitação do
USB durante light sleep descrita em `performance.md`; a causa das falhas
anteriores de conexão não foi isolada por teste controlado.
A ampliação posterior para 90 px e ícones Montserrat 48 passou no build e
no teste integrado LVGL e foi gravada também sem BOOT manual, com hashes
verificados. A disposição final em triângulo invertido também passou no build
e no teste integrado LVGL e foi gravada sem BOOT manual, com hashes verificados.
A avaliação visual dessa disposição na tela física permanece pendente.
Na revisão para commit em 07/11/2026, o build padrão e a suíte integrada
`run_Relogio_ui.ps1 -System` passaram novamente, incluindo ações explícitas,
cancelamento, arraste e proteção do primeiro toque ao despertar. Não houve
novo upload nem nova validação física nessa revisão.

No Vox, o texto exibido e registrado na serial é a saída textual do MultiNet,
sem conversão para a palavra portuguesa cadastrada. Tocar em **Limpar** apaga
o texto exibido. O botão do microfone inicia ou interrompe a escuta contínua;
arrastar para a direita volta à lista de apps. Ao apagar a tela em AUTO/ECO,
a escuta é encerrada; acordar não a reinicia automaticamente. Toque no
microfone para iniciar outra sessão. O procedimento de teste está em
[`vox-test.md`](vox-test.md).

No firmware opcional `vox_capture`, o mesmo botão grava uma amostra de dois
segundos. O status passa por preparação, gravação e envio do áudio ao PC;
o microfone é liberado antes do envio. Não há reconhecimento nesse modo.
O retorno por gesto e apagar a tela cancelam a operação. A coleta exige ON
e ECO desativado para evitar interrupção por inatividade durante o envio;
não conta timers nem transmissão como atividade de toque. O procedimento e
os limites de validação estão em [`voice-training.md`](voice-training.md).

| Tela atual | Gesto | Resultado |
| --- | --- | --- |
| Mostrador | Arrastar da borda superior para baixo | Abre os acessos rápidos sobre o mostrador, acompanhando o dedo com ganho visual 2×; menos de 120 px cancela a abertura. |
| Mostrador | Arrastar para cima | Revela a lista de apps sobre o mostrador, acompanhando o dedo desde a borda inferior. |
| Mostrador | Pressionar e segurar por 600 ms | Atualiza a hora imediatamente e a cada segundo enquanto mantém o contato. Soltar ou deslocar mais de 12 px em qualquer eixo encerra a atualização. |
| Acessos rápidos | Arrastar para cima, inclusive nos controles | Fecha o painel depois de 5 px e consome o clique. O gesto sobre o círculo de brilho não troca o modo. |
| Lista de apps | Tocar uma linha | Abre o app selecionado. |
| Lista de apps | Arrastar para baixo a partir do topo | Fecha a lista acompanhando o dedo; o gesto precisa avançar 120 px. |
| Relogio | Arrastar 80 px para a direita | Volta à lista de apps. |
| Relogio: cronômetro / timer | Arrastar 80 px para cima | Avança para timer / alarmes. |
| Relogio: timer / alarmes | Arrastar 80 px para baixo | Retorna para cronômetro / timer. Pode começar no meio da tela ou sobre uma linha de alarme quando a lista está no topo. Se estiver rolada, o gesto dentro da lista apenas rola o conteúdo; um novo arraste no topo retorna ao timer. Fora da lista, o retorno é direto. |
| Relogio: criação de alarme | Arrastar 80 px para cima / para baixo fora do arco | Avança da hora para os minutos e para os dias / retorna à etapa anterior. O arco recebe o arraste exclusivamente para selecionar o valor. |
| Relogio: criação / detalhe de alarme | Arrastar 80 px para a direita | Volta à etapa anterior / lista de alarmes. |
| Notas: lista | Arrastar para a direita | Volta ao launcher, inclusive iniciando sobre uma linha. |
| Notas: editor / leitura | Arrastar para a direita | Salva e volta à lista de notas, inclusive sobre texto e teclado. Falha de gravação mantém o editor aberto. |
| Notas: confirmação de exclusão | Arrastar para a direita | Cancela a confirmação. |
| Clima | Arrastar para a direita | Volta ao launcher, inclusive começando no ícone ou nos textos. |
| GPS | Arrastar para a direita | Volta ao launcher e encerra a recepção, inclusive sobre os valores. |
| Corrida: dados | Arrastar para a direita / para cima | Volta ao launcher mantendo atividade iniciada / mostra os cinco registros mais recentes. |
| Corrida: registros / confirmação | Arrastar para a direita | Retorna aos dados / cancela a finalização. Nos registros, descer também retorna. |
| Calendario: mês / detalhe | Arrastar para a direita | Volta ao launcher / ao mês consultado, inclusive sobre grade e controles. |
| Calendario: mês | Arrastar para cima / para baixo | Avança / retorna um mês, inclusive sobre a grade e Hoje. |

Na lista de apps, tocar novamente durante a inércia interrompe a rolagem;
esse contato não abre app. Um contato iniciado a menos de 150 ms da última
rolagem por touch também é reservado para controle da lista. Para abrir,
o toque precisa começar na própria linha visível e não ultrapassar 8 px em
nenhum eixo, mesmo que volte ao ponto inicial. Deslizes horizontais e gestos
no limite da rolagem não contam como clique. O alvo fica preso até soltar,
inclusive ao começar num espaço entre linhas, sem trocar de botão no trajeto.
Um novo toque parado deve interromper o movimento da lista. O foco de uma linha
parcialmente visível não inicia animação para enquadrá-la. O arraste seguinte
controla somente a rolagem do conteúdo, salvo o gesto de fechar iniciado nos
60 px superiores, que mantém os mesmos limites. A disposição em arco permanece.
Na configuração adotada, a inércia fica desligada só na lista: soltar para o conteúdo.

O primeiro teste, com posições visuais separadas, foi retirado após falha física:
os itens desapareciam ao soltar e voltavam ao reabrir a bandeja. A segunda
versão de teste filtra somente o deslocamento vertical usado pela rolagem,
com constante nominal de 50 ms e atraso máximo de 48 px. Posições dos itens,
limites, renderização e inércia continuam sob LVGL, sem acomodação visual
separada após soltar. O filtro é reiniciado por contato e não atua no gesto
iniciado nos 60 px superiores, nas bandejas ou em outros apps. Pontos reais
continuam sendo usados para detectar deslizes e rejeitar cliques acidentais.
Após relato de oscilação residual, a configuração adotada desativa SCROLL_MOMENTUM
apenas na lista, preservando a suavização do arraste. Não deve haver deslocamento
extra após soltar. A proteção contra seleção logo após um deslize continua.
O limite anterior de velocidade permanece no código para comparação, mas não
produz inércia enquanto essa opção está desligada.
O usuário confirmou no relógio a melhora com essa versão em 19/11/2026.
A lista agora é circular nos dois sentidos: depois do último app aparece o
primeiro, e antes do primeiro aparece o último. Não há extremos nem zona
de inversão de 12 px. Permanecem o filtro de arraste, a parada ao soltar,
a proteção de clique e os limites do gesto de fechar.
Histórico e limites da validação em `panel-motion-icons.md`.

Todo novo app deve adotar o retorno da esquerda para a direita do Relogio, sem
botão Voltar no topo. O gesto confirma com deslocamento horizontal maior que
80 px e maior que o deslocamento vertical absoluto mais 20 px. Ao confirmar,
consome o contato até soltar, evitando acionar o controle sob o dedo. A tela
inicial volta ao launcher; subetapas retornam à anterior e confirmações são
canceladas. Exceções para controles com arraste próprio devem ser explícitas.

Os movimentos visuais são limitados a uma atualização a cada 20 ms. Isso evita
invalidar a árvore LVGL em cada amostra do touch e mantém o painel próximo ao
dedo sem formar uma fila de quadros antigos.

## Mostrador com submostradores fixos

Os três submostradores mantêm a composição anterior dos minutos em zero,
agora sem orbitar: horas abaixo do centro, dia da semana acima à esquerda,
temperatura acima à direita. O submostrador de segundos foi removido por inteiro.
Tamanhos, escalas,
cores e orientação dos textos são preservados; somente os ponteiros dos
instrumentos mudam de ângulo nas atualizações da imagem. Horas, dia da semana
e temperatura não têm mais o círculo de contorno interno: cada instrumento
mantém sua borda externa, escala e ponteiro.

A escala de minutos mantém somente os números de 5 em 5, sem os 48 traços
intermediários. O zero permanece no topo e a posição de 30 minutos continua
reservada ao triângulo de data. Os segundos ainda participam do cálculo dos
ângulos de minutos e horas, preservando a precisão dos ponteiros.

O ponteiro de minutos mantém comprimento de 149 px e espessura de 8 px.
É desenhado antes dos submostradores, passando atrás deles; sua ponta permanece
visível junto à borda do disco principal. O aro externo de data continua
alinhando o dia atual ao triângulo fixo em 6 horas, independentemente dos
ponteiros. Gestos, atualização por pressão prolongada e política de energia
mantêm o comportamento descrito neste documento. A composição fixa foi
confirmada funcionando no dispositivo pelo usuário. A retirada dos contornos
internos ainda requer avaliação visual no relógio; o ganho de fluidez não foi
medido.

## Padrão dos controles

Nas novas implementações, priorize gestos para navegação: subir avança na
sequência, descer retorna e direita volta um nível. Toques ficam para seleção
e ações. Evite setas que dupliquem essa navegação e títulos que apenas repetem
o nome do app no launcher, preservando espaço de respiro. Documente exceções
quando houver conflito com rolagem ou controles que exigem arraste próprio.

Os estilos de controle ficam em `ui/control_style.c`, incluindo a distribuição
2–3–2, cores, bordas e estados. A revisão cobre mostrador, acessos rápidos,
launcher, cronômetro, timer, lista/criação/detalhe de alarmes e os dois avisos.

| Uso | Formato e medidas |
| --- | --- |
| Atalhos, tempos e dias | Círculos de 70 × 70 px; sete opções em 2–3–2, com os mesmos deslocamentos relativos em todas as telas. |
| Ação isolada: Criar, Excluir, Cancelar, Parar | Pílula de 140 × 54 px. |
| Duas ações: Iniciar/Zerar, +5 min/Parar | Duas pílulas de 120 × 54 px, com 12 px entre elas. |
| Novo alarme | Pílula de 180 × 54 px para comportar o rótulo. |
| Linhas de lista | Pílulas de 56 px nos alarmes. No launcher, linhas transparentes de 64 px com ícone de 44 px em disco de 60 px. |

Botões usam Montserrat 18 e caixa normal. Títulos de apps e avisos usam
Montserrat 24, amarelo, a 34 px do topo. Valores de tempo usam Montserrat 48;
legendas e estados compactos, Montserrat 12. Os valores dos atalhos podem
usar 18/24 conforme seu conteúdo. O mostrador mantém sua composição vetorial:
submostradores redondos são instrumentos de leitura, não botões de ação.

O teclado do Notas tem **20 círculos de 44 px em 6–6–5–3**, abaixo do texto,
em um contêiner de 304 × 188 px em (54, 204). As linhas começam em y=204,
252, 300 e 348, com 52 px entre centros na horizontal e linhas centradas
em x=206. Essa é uma exceção específica ao tamanho dos atalhos. As 13 teclas
de letras contêm duas letras-base cada, com acentos nos grupos correspondentes;
os grupos de gh a yz contêm, também, os números de 1 a 9 e 0.
Os grupos estão em `docs/apps.md`; o multi-tap confirma após 800 ms.
Maiúsculas só aparecem com Shift, acionado por toque em tecla própria. O estado
amarelo e os rótulos maiúsculos persistem durante a composição da próxima letra.

O editor usa uma área de texto de 280 × 112 px em (66, 82), Montserrat 18 com
suplemento de acentos e linhas de 25 px, mostrando cerca de quatro linhas. O
contador mostra até 512 caracteres e o estado de salvamento. O botão com ícone
de teclado em (90, 42), de 36 × 36 px, alterna leitura, ampliando o texto para
218 px de altura. Apagar, nova linha e espaço ficam nas duas últimas linhas
do teclado. `#+=` troca as 13 teclas de letras por grupos de símbolos; `abc`
restaura as letras. As ações compactas fazem parte do editor; ações textuais
continuam com as pílulas padrão de 54 px.

Tocar o texto reposiciona o cursor com as métricas da fonte e a rolagem atual.
Arrastar verticalmente rola sem mudar o cursor; arrastes horizontais não movem
o cursor, e o arraste para a direita confirma o retorno. Inserir/apagar acompanha o cursor sem animação de
rolagem. O caractere ainda em composição fica sublinhado e o cursor amarelo
pisca a cada 500 ms, somente com app e tela ativos. Segurar apagar repete a
exclusão antes do cursor.

Não há botão Voltar no topo. O botão de lixeira em (286, 42), de 36 × 36 px,
abre confirmação com
Cancelar/Excluir em pílulas de 120 × 54 px. Na lista, linhas de 280 × 56 px
mostram a primeira linha das notas mais recentes; Nova nota usa 180 × 54 px
em y=314 e fica desabilitado ao atingir 12 notas. O primeiro toque com a tela
apagada continua reservado ao despertar pela camada global.

Toques, arrastes e contatos prolongados no Notas reiniciam o prazo global de
inatividade, incluindo lista, editor, teclado e diálogos. Sem contato, os
perfis normais e ECO continuam reduzindo e apagando a iluminação. Animação do
cursor e salvamento automático não prolongam o prazo. Novos apps devem manter
esse contrato usando o tratamento compartilhado de `ui/app_input.h`.

Arcos de hora e minuto usam a mesma espessura de 14 px, trilha
cinza-esverdeada, indicador amarelo e alça clara. Seus raios e limites variam
conforme a função. No launcher, tocar no ícone ou no nome aciona a mesma linha.

O preenchimento normal é cinza-esverdeado, com texto claro e borda fina.
Ações secundárias usam fundo da tela e contorno. Seleção usa amarelo e texto
escuro; toque escurece o preenchimento; controles desabilitados usam fundo
da tela, contorno e texto atenuado. Esses estados são explícitos, sem depender
das transições e cores padrão do tema LVGL. Os espaços reservados do painel
rápido mantêm o contorno e não recebem toque. Os dias no detalhe do alarme
mantêm a indicação de seleção, mas não recebem cliques de edição.

O rodapé de criação/detalhe e do aviso de timer posiciona a ação a 314 px do
topo. Legendas ficam abaixo, dentro do recorte circular. O cronômetro usa
o mesmo par de pílulas do aviso de alarme. Não há labels de próxima página.

### Acessos rápidos

Por escolha do usuário, acessos rápidos e launcher compartilham a conclusão
de movimento: **220 ms nominais, com desaceleração `ease_out`**, inclusive
quando um arraste é cancelado. O launcher acompanha o dedo e termina o restante
do percurso animado, em vez de saltar à posição final ao soltar. Os limiares
e o acompanhamento do dedo foram preservados: a abertura dos acessos usa a
posição y absoluta; o launcher usa deslocamento relativo. A confirmação de
retorno do launcher continua exigindo 120 px a partir dos 60 px superiores;
o fechamento dos acessos continua reconhecido depois de 5 px para cima.
Novo contato na bandeja durante a conclusão é consumido até soltar, sem disparar atalho.
A cadência efetiva depende do custo de cada quadro, portanto o mesmo tempo
nominal não implica a mesma quantidade de quadros nas duas bandejas.
Comparações e validação estão em [`panel-motion-icons.md`](panel-motion-icons.md).

Brilho usa o círculo inferior esquerdo de **70 × 70 px**, centralizado em
x=163, y=278. Cada toque alterna **35% → 50% → 75% → 100% → 35%** e desativa ECO.
O círculo superior direito mostra a porcentagem da bateria e alterna ECO.
Ativar ECO coloca o brilho em 35%, reduz após 5 s e apaga após 15 s.
Desativar ECO mantém 35% e retoma o perfil normal de inatividade, sem restaurar
o brilho anterior. A partir de 35%, o próximo toque no brilho seleciona 50%.
O brilho mostra um sol vetorial de 24 × 24 px acima do nível selecionado,
**sem `%`**: `35`, `50`, `75` ou `100`. A bateria mostra seu símbolo vetorial
de 24 × 24 px acima da porcentagem. Normalmente, os símbolos ficam 11 px acima
do centro e os valores 13 px abaixo, como no volume. Em ECO, a bateria fica
amarela: símbolo 18 px acima, porcentagem 2 px abaixo e `ECO` 21 px abaixo.
Assim, a porcentagem permanece visível e exclusiva da bateria. Os símbolos
são estáticos, sem bitmap, timer ou animação; tocar neles aciona o controle.
O estilo vem de `ui/control_style.h`, com
texto Montserrat 18. Os sete círculos e sua disposição 2–3–2 mantêm posições;
não há controle adicional no topo.

O círculo responde ao clique ao soltar. Arrastar para cima a partir dele fecha
o painel, com o mesmo limiar de 5 px dos outros atalhos, sem trocar o modo.
Contatos prolongados contam como atividade e não repetem a troca. Com a tela
apagada, o primeiro contato somente desperta. Essas proteções também valem
para o controle ECO na bateria: arrastar fecha sem alternar e segurar não repete.

O teste integrado cobre o ciclo completo, persistência, ECO na bateria,
contato prolongado, arraste sem clique acidental e despertar. As referências
históricas com arco e barra permanecem somente nos diagnósticos. Não há mais
seleção contínua de brilho no padrão.

O painel usa fundo circular opaco de 412 × 412 px em `#26302B`, botões `#748173`, texto claro e
acento amarelo `#F2B84B`, a mesma linguagem visual da lista de apps.
O conteúdo é recortado pela borda circular durante abertura e fechamento;
fora do círculo, o mostrador permanece visível. A lista de apps usa o mesmo
formato circular, mantendo sua disposição em arco e os gestos existentes.
O build experimental `display_profile_flat` substitui o mostrador ao fundo
por uma cor lisa para isolar custo de renderização durante arrastes; não é
o visual padrão. Procedimento em [`performance.md`](performance.md#isolamento-do-fundo-durante-arrastes-circulares).

- O círculo inferior esquerdo alterna brilho 35%, 50%, 75% e 100%, desativando ECO.
- O botão superior esquerdo alterna os perfis `15s`, `30s` e `ON`.
- O círculo superior direito mostra a porcentagem da bateria e alterna ECO.
- O botão central abre a lista de apps.
- O círculo à esquerda do centro controla o volume: cada toque avança por
  `0 → 1 → 2 → 3 → 4 → 5 → 0`. São cinco níveis audíveis mais o modo mudo.
  O símbolo de alto-falante e o número mostram o nível; zero usa o símbolo mudo.
  A preferência é salva na NVS e restaurada no boot. Sem preferência, o nível 1
  preserva a amplitude anterior. O ganho PCM cresce até 32760 no nível 5;
  mudanças durante um aviso são aplicadas pela tarefa de áudio. No zero,
  avisos visuais continuam e I2S permanece desabilitado. Cada clique nos níveis
  1 a 5 toca um bip de 1 kHz por 120 ms no novo volume, sem bloquear a interface.
  No zero não há bip. Cliques rápidos reiniciam a prévia, sem acumular sons;
  avisos ativos têm prioridade. I2S é inicializado no primeiro som solicitado.
  Restaurar a preferência no boot não toca o bip.
- O círculo à direita de `APPS` mostra somente o cache salvo do Clima: ícone
  vetorial de 30 × 30 px centralizado 12 px acima do centro e temperatura
  arredondada em Celsius (`23°`), Montserrat 18, 17 px abaixo. Sem cache válido,
  mostra apenas `CLIMA`, Montserrat 12 centralizada, sem temperatura nem ícone
  de condição. Tocar no círculo, ícone ou temperatura abre o app Clima e fecha
  o painel, inclusive sem cache. A abertura do app solicita sua atualização normal;
  apenas exibir o atalho não solicita Wi-Fi. O primeiro toque com tela apagada
  somente acorda, e um arraste para cima fecha o painel sem abrir Clima.
  O cache persiste entre reinícios; abrir o painel não exige abrir Clima outra vez.
  A leitura ocorre ao revelar o painel e a cada 500 ms enquanto ele estiver
  visível com tela acesa, usando o timer global existente. Só mudanças de
  temperatura ou condição alteram objetos; não há leitura de RTC nem consumo
  da caixa de resultados do app.
- O círculo inferior direito permanece reservado para um futuro atalho e não
  recebe toque.

O estado de iluminação e o perfil de tempo são gravados na NVS. A preferência
`light_mode` codifica brilho e ECO juntos, embora os controles sejam separados,
evitando gravações parciais de duas chaves. Na primeira carga sem essa chave, ECO antigo vira ECO 35%;
fora do ECO, o brilho antigo vai para o preset mais próximo entre 50% e 100%
(valores abaixo de 75% viram 50%). Valores inválidos usam essa mesma migração.
A migração em memória não grava no boot; a primeira troca salva o modo novo.
Os IDs existentes foram preservados: 0=ECO 35%, 1=50%, 2=100%, 3=75%.
O ID 4 representa 35% sem ECO, permitindo reiniciar após desativar a economia
sem mudar o brilho. Não há cópia do brilho anterior. A migração das chaves
anteriores continua a mesma por compatibilidade.

## Política de energia

| Perfil | Reduz brilho | Apaga backlight |
| --- | ---: | ---: |
| `15s` | 15 s | 45 s |
| `30s` | 30 s | 2 min |
| `ON` | nunca | nunca |
| `ECO` | 5 s | 15 s |

Ao apagar, o PWM do backlight é configurado para 0%, o timer de atualização do
mostrador e o tick periódico de 2 ms do LVGL são pausados, e o loop principal
deixa de consultar RTC e bateria. O ESP32-S3 entra em light sleep com a RAM e a
tela atual preservadas. O GPIO 7, que sustenta a alimentação pela bateria, fica
travado em nível alto durante cada intervalo de sono e é liberado ao acordar.
O sinal `INT` ativo em nível baixo do touch SPD2010,
ligado internamente ao GPIO 4, e o botão power no GPIO 6 acordam o processador.
Os testes em hardware confirmaram o despertar por toque após 2 s, 30 s e
5 min, sempre com a hora atualizada. Um timer de 1 min disparou com a tela
apagada. O loop LVGL continua normal após cada despertar. O timeout máximo é
5 min; se timer, soneca, alarme ou lembrete vencer antes, o sono termina no
prazo desse evento. Os binários das etapas testadas estão preservados em
`.pio/diagnostics/`. Sessões Wi-Fi impedem o sono até que o rádio seja
desligado. O primeiro toque apenas acorda o relógio; não aciona controles.
O mostrador mantém uma imagem estática da hora, incluindo os ponteiros.
Atualiza ao receber a primeira hora válida no boot, ao acordar e ao voltar
dos apps. Sem interação, não avança a cada segundo, inclusive em ON.
Pressionar por 600 ms atualiza imediatamente e depois uma vez por segundo
até soltar; mover mais de 12 px em qualquer eixo cancela essa atualização
durante o restante do contato. Os gestos de navegação têm prioridade.

Manter o contato registra atividade e impede o apagamento por inatividade.
O primeiro contato com a tela apagada somente acorda, mesmo se prolongado.
A imagem usa a hora monotônica mantida pelo serviço de alarmes, que inclui
o tempo em light sleep; alarmes, timers e cronômetro continuam avançando.
As consultas ao RTC mantêm sua política própria e não causam animação.
Esses testes confirmam o funcionamento do despertar e do timer, mas não medem
a corrente nem a autonomia da bateria de 150 mAh.

No boot, o log informa os níveis dos dois pinos de despertar, e a primeira
entrada após cada apagamento informa que o light sleep foi habilitado.
Despertares por toque ou pelo botão registram também o tempo dormido; os
despertares periódicos por timer não geram log. Isso permite validar o `INT` sem
exigir instrumentação de corrente.

A implementação foi validada no relógio: o touch acordou a tela repetidamente
após 15 s de inatividade, o modo ECO manteve seu limite de brilho e também
acordou por toque, e um timer de 1 minuto acordou a tela, tocou o aviso e pôde
ser dispensado normalmente. A redução de corrente e a autonomia total ainda não
foram quantificadas com instrumento; a comparação prática deve usar ciclos de
carga completos da bateria de 150 mAh.

### Indicador de carga e percentual

O percentual é uma estimativa da tensão medida no GPIO 8, não uma contagem de
carga acumulada. A curva atual associa 4,00 V a 80%, 4,10 V a 90% e 4,20 V a
100%; portanto, 86% corresponde a aproximadamente 4,06 V. No teste após a
mudança de energia, o LED indicador de carga estava apagado enquanto a interface
mostrava 86%. Segundo a [documentação da placa](https://docs.waveshare.com/ESP32-S3-Touch-LCD-1.46),
o LED permanece aceso durante a carga e apaga ao terminar quando a bateria está
conectada.

Essa diferença ainda não foi classificada como falha: pode refletir calibração
do ADC, queda sob carga ou a curva usada pelo firmware. A bateria será mantida
conectada por mais tempo; antes de alterar a curva, é preciso registrar se o LED
acendeu durante a recarga, o percentual final e a queda logo após desconectar.

Uma superfície transparente global intercepta o primeiro toque com backlight
apagado também dentro dos apps. Timer ou alarme vencido acorda a tela sem
exigir toque e mantém a iluminação ativa enquanto o aviso estiver pendente,
respeitando o limite de brilho do modo ECO. Ao dispensar o último aviso, o
tempo de inatividade começa novamente.

## Relogio: cronômetro, timer e alarmes

O app abre sempre no cronômetro. A contagem existente continua ao sair e
durante a suspensão com tela apagada; ao acordar, exibe o tempo total decorrido.
Deslizar de baixo para cima abre o timer; repetir abre os alarmes. Deslizar
de cima para baixo volta de alarmes para timer e de timer para cronômetro.
Não há labels com setas indicando a próxima página. Um gesto confirmado consome o contato para evitar
acionar um botão ao soltar o dedo.

O timer oferece **1, 5, 10, 15, 30, 60 e 120 minutos**, no padrão hexagonal
**2–3–2**: `1 / 5`, `10 / 15 / 30` e `60 / 120`. A opção de 1 minuto facilita os
testes de aviso e áudio. Tocar uma opção inicia uma única
contagem, exibida como `mm:ss`, com botão `Cancelar`. A contagem continua com
outro app aberto ou com a tela apagada. Ao terminar, um aviso global opaco
exibe `Timer acabou`, sete círculos em 2–3–2 e uma quarta linha para parar:

```text
    +1   +5
 +10  +15  +30
   +60  +120
     Parar
```

As opções são minutos: silenciam o aviso e iniciam a nova contagem. `Parar`
cancela o aviso e silencia. O aviso pode aparecer sobre o painel rápido ou
qualquer app, preservando a tela anterior quando fechado.

O padrão hexagonal **2–3–2** é a identidade para conjuntos de sete opções
circulares que caibam na tela, como acessos rápidos, tempos e dias da semana.
Novas telas devem seguir essa distribuição; ações complementares ficam abaixo.
O painel rápido e as telas do Relogio compartilham os deslocamentos dos sete
círculos em `ui/control_style.c`.

A lista de alarmes possui rolagem e um botão fixo `Novo alarme`. Até 12 alarmes
ficam salvos na NVS; ao atingir esse limite, o botão fica desabilitado. A
criação usa arco de **00–23 horas**, depois arco de **00–59 minutos**. Um
arraste para cima na área ao redor do arco avança; um arraste para baixo
retorna. O próprio arco preserva o arraste para selecionar o valor. A última
etapa oferece sete círculos selecionáveis e
o botão de criação em pílula na quarta linha:

```text
   dom  seg
 ter qua qui
   sex  sab
     Criar
```

Dias selecionados ficam amarelos; é necessário selecionar ao menos um.
O alarme se repete semanalmente nos dias escolhidos. Tocar uma linha mostra
`hh:mm`, os dias selecionados e `Excluir`, sem edição. Excluir também cancela
um adiamento pendente. Falhas de gravação mantêm a tela e mostram uma mensagem.
Os rótulos usam os caracteres disponíveis nas fontes Montserrat embarcadas.

**Validação no relógio confirmada pelo usuário:** a criação de alarme funciona
com os gestos verticais nas etapas de hora, minuto e dias, sem os botões
`Voltar` e `Proximo`; o ajuste pelo arco e o retorno entre etapas permanecem
corretos no painel físico.

Ao tocar, o alarme mostra a hora em tela cheia, com `+5 min` para adiar essa
ocorrência e `Parar` para silenciá-la, mantendo sua recorrência. Timer e
alarmes simultâneos permanecem pendentes: dispensar um revela o próximo,
com prioridade para o timer. Cada alarme dispara no máximo uma vez por data
na execução normal; criar um alarme para o minuto atual agenda a próxima
ocorrência. Correções de horário usam o novo minuto, sem recuperar alarmes
de minutos anteriores que tenham sido saltados.

O speaker PCM5101 usa I2S nos GPIOs 48/38/47. O aviso repete quatro bips de
1 kHz, 120 ms cada, com intervalo de 80 ms, em um ciclo de 1,6 s. O áudio é
gerado numa tarefa própria para não bloquear LVGL; permanece desligado entre
avisos. A configuração usa a
[API I2S do ESP-IDF](https://docs.espressif.com/projects/esp-idf/en/v5.3.1/esp32s3/api-reference/peripherals/i2s.html)
e a pinagem da referência Waveshare. Volume, audibilidade, estalos na parada
e desempenho com som ainda exigem validação no speaker físico.

Após a inclusão do áudio, foi relatado relógio com listras pretas desde o
boot, embora o toque continuasse funcionando. Os buffers `1/20`, QSPI de
2 KiB e refresh de 20 ms foram conferidos e permanecem iguais. Como medida
de isolamento, I2S, seus buffers DMA e a tarefa de som agora só são criados
no primeiro aviso sonoro. No teste seguinte, o usuário confirmou despertar,
bip audível e botão `Parar` funcional, mas as listras voltaram no aviso.
As listras continuaram na navegação após parar o som. Uma leitura de 8 s da
COM3, sem solicitar reset, não recebeu mensagens de diagnóstico.
Para separar o desenho da ativação do I2S, naquela revisão o aviso aparecia
imediatamente e o som começava **dois segundos depois**. Parar ou adicionar
tempo nesse intervalo cancelava o som pendente. Essa espera era uma medida
de diagnóstico para observar a imagem antes e após o início do áudio.
Naquela etapa, a causa ainda não estava confirmada; build e simulação LVGL
não reproduziam o problema físico.

No teste com atraso de áudio, o despertar ocorreu sem as faixas pretas
anteriores, mas com riscos amarelos à direita. Tocar `+1` foi seguido de
faixas pretas persistentes, inclusive após apagar/acordar e no próximo aviso.
O firmware de teste agora drena a fila de pixels do QSPI dentro de
`panel_spd2010_draw_bitmap`, antes de retornar ao callback LVGL. Na
[API LCD do ESP-IDF](https://docs.espressif.com/projects/esp-idf/en/v5.3.1/esp32s3/api-reference/peripherals/lcd.html),
`esp_lcd_panel_io_tx_param(io, -1, NULL, 0)` permite aguardar a fila sem
enviar um comando; isso foi conferido também no backend SPI local da versão
5.3.1. `lv_disp_flush_ready()` continua no callback síncrono original,
com dois buffers PSRAM de `1/20`, QSPI de 2 KiB e refresh de 20 ms.

A espera é aplicada por `scripts/add_waveshare_drivers.py` e pode reduzir
o paralelismo entre desenho e transmissão. O firmware anterior
está em `.pio/recovery/before-qspi-drain-*` (bootloader, partições e aplicação).
Para reconstruir com o comportamento anterior, defina temporariamente
`$env:CHRONVS_QSPI_DRAIN = '0'` antes de executar `pio run`; remova a variável
com `Remove-Item Env:CHRONVS_QSPI_DRAIN` para voltar ao teste com espera.
Validar a imagem no boot, o aviso, `+1`, `Parar` e apagar/acordar, além de
arrastes com áudio ativo. A demora de 2 s antes do som foi mantida para
permitir comparar o comportamento visual antes e durante os bips.

**Validação no relógio confirmada pelo usuário:** boot sem linhas, opções do
timer corretas, primeiro aviso sem artefatos, extensão `+1` e segundo aviso
também sem artefatos. A espera síncrona QSPI passa a integrar a configuração
validada e deve ser preservada. A confirmação abrange esse fluxo; não é uma
medição de desempenho nem um teste exaustivo de todas as telas.

Na revisão atual, o pedido de som ocorre assim que o aviso é criado, sem
os 2 s artificiais de diagnóstico. A inicialização do I2S continua sob demanda,
portanto isso não garante início físico instantâneo. Parar, adicionar tempo ou
concluir interrompe o pedido; uma falha ao salvar o lembrete mantém o alerta.
Após testar esta retirada no relógio, o usuário confirmou: "deu tudo certo
aqui". O roteiro proposto incluía primeiro timer após boot com tela apagada,
`+1`, segundo aviso e `Parar`, observando listras; o relato não discrimina
cada cenário. O QSPI permanece com a espera síncrona validada.

Alarmes salvos sobrevivem ao reinício; timer, adiamentos e avisos pendentes
são voláteis. O relógio precisa estar ligado: não há despertar de deep sleep
nem alarme com o aparelho desligado. Enquanto a tela está apagada, a agenda
avança pelo contador monotônico e pelo último horário válido, sem ler RTC ou
bateria e sem atualizar os objetos visuais do app. Uma correção NTP chega por
uma caixa de mensagem protegida, inclusive com a tela apagada.

Validação no dispositivo: criar alarme para o minuto seguinte, sair do Relogio,
aguardar a tela apagar e confirmar despertar, som, adiamento e parada; repetir
com timer. Confirmar que o primeiro toque apagado não inicia nem exclui algo,
que todos os círculos são tocáveis no painel redondo e que a lista persiste
após reinício. Conferir recorrência, avisos simultâneos e gestos sobre botões,
lista e arcos. A simulação LVGL no host não mede fluidez nem áudio físicos.

## Renderização e desempenho

`launcher_icon_cache` é um candidato de P6 com menus completos. Reutiliza
ícones em RGB565 somente nas linhas totalmente opacas, preservando o vetor
nas linhas com fade. Mantém aparência, layout, gestos e parâmetros do display;
ganho e equivalência física ainda precisam ser confirmados. Não altera o
desenho dos acessos rápidos. Detalhes em `performance.md`.

O diagnóstico `panels_no_icons` restaura os textos omitidos por
`panels_no_content`, mantendo ausentes apenas os ícones do launcher e os
símbolos Clima/volume. Números e nomes ficam visíveis; círculos, arco e
controles permanecem ativos. A omissão vale também em repouso, exclusivamente
no experimento, para separar o custo dos textos daquele dos ícones.

O diagnóstico `panels_no_content` omite nomes/ícones do launcher e textos/
símbolo Clima dos acessos rápidos durante toda a sessão. Círculos e arco
continuam visíveis; áreas de toque e ações permanecem ativas, sem identificação
textual. Isso isola o custo do conteúdo durante arrastes, não é mudança no
firmware padrão. Restaurar `panels_quiet` após a comparação. O teste físico
de `panels_code_o2` não apresentou melhora perceptível segundo o usuário.

No teste silencioso P6 de 07/10/2026, os menus foram percebidos como rápidos
e responsivos. O usuário descreveu as linhas como faixas do próprio menu
em posições diferentes somente durante abrir/fechar; a imagem parada fica
correta. A causa ainda não foi isolada. O experimento `panels_code_o2`
otimiza localmente o código do launcher e do painel rápido, preservando
desenho, gestos e parâmetros do display; não há ganho físico confirmado.
Procedimento e referência em [`performance.md`](performance.md).

O build padrão não habilita logs de software nem consoles UART/USB. A saída
serial do Vox e os diagnósticos de memória/tempo ficam nos builds opcionais
descritos em [`performance.md`](performance.md); o conteúdo exibido na tela
permanece igual. Mensagens iniciais da ROM são independentes dessa política.

O firmware padrão compila o LVGL com `-O2`, sem logs de diagnóstico, após o
usuário confirmar maior fluidez e funcionamento de Clima, timer com som,
apagar/acordar e navegação no relógio. Os parâmetros do display e os gestos
permanecem iguais. A comparação com o LVGL em debug e os limites dessa
validação estão em [`performance.md`](performance.md).
Após o upload do padrão com `-O2` e sem logs/consoles, o usuário confirmou
o relógio extremamente fluido; essa é a base atual validada no dispositivo.

O projeto usa **LVGL 8.3.11**, distribuído na referência oficial da Waveshare.
Embora muitos guias recentes tratem de LVGL 9, os princípios de reduzir áreas
invalidadas e evitar trabalho por quadro continuam válidos, mas os detalhes do
driver não podem ser copiados diretamente.

- `LV_DISP_DEF_REFR_PERIOD` é 20 ms, com alvo de até 50 FPS durante um gesto.
  O mostrador normal fica estático; atualiza por segundo durante pressão prolongada.
  Um único timer controla sua invalidação periódica; quando oculto, não
  invalida. Ao abrir e durante as prévias dos gestos, volta a mostrar a hora.
  A referência RTC é consultada no boot, ao acordar e a cada minuto com tela
  acesa; sem referência válida, há nova tentativa após 1 s. Entre leituras,
  a hora avança pelo contador monotônico. Tela apagada continua sem ler RTC.
- A curva do launcher só reaplica deslocamento e opacidade quando seus
  valores mudam. Geometria e coalescência de 20 ms permanecem iguais.
- O mostrador guarda as coordenadas das escalas fixas de minutos e datas
  em um cache de 616 bytes. Recalcula ao mudar de posição ou de dia; os
  números ficam em texto constante. Isso evita trigonometria e formatação
  repetidas em cada faixa, sem armazenar pixels nem mudar buffers ou visual.
  Na captura seguinte de diagnóstico O2, o trecho inicial de tela inteira
  caiu de cerca de 274 para 237 ms por atualização; gestos não foram controlados.
- O mostrador descarta textos e linhas inteiramente fora da faixa de
  desenho antes de preparar os descritores LVGL. Linhas mantêm margem para
  espessura, pontas arredondadas e antialiasing. A comparação de 16 capturas
  do host preservou os pixels. A captura seguinte ficou em 234,1 ms médios
  sem interação, contra 236,7 ms antes; a diferença pequena não isola um ganho.
- Há dois buffers LVGL em PSRAM. O driver SPD2010 deve permanecer no tamanho
  original de `1/20` da tela e em transferências QSPI de 2 KiB.
- O script `scripts/add_waveshare_drivers.py` reaplica essas escolhas ao
  exemplo da Waveshare antes de cada build. Não edite apenas a cópia em
  `.vendor-reference/`, pois o script é a fonte persistente da configuração.
- Wi-Fi é usado pelo NTP e por uma consulta ao abrir Clima, em sessões
  exclusivas; o rádio é desligado ao encerrar cada sessão. Apps
  devem pausar timers em `on_hide` quando não forem necessários; `Relogio` já faz
  isso para seu timer de interface.
- O desenho vetorial do mostrador recorta as regiões cobertas por superfícies
  retangulares opacas acima dele. Painel rápido e lista de apps agora são
  circulares e usam descarte conservador de primitivas: só deixa de desenhar
  uma primitiva quando toda sua região na faixa atual fica no interior opaco
  do círculo, com margem de 2 px na borda. Os cantos expostos continuam visíveis.
  Para superfícies retangulares, o recorte
  acompanha as coordenadas atuais dessas superfícies durante o arraste e a
  animação; ao recuarem, a região exposta volta a ser desenhada normalmente.
- Submostradores inteiramente fora da faixa de desenho são descartados antes
  de calcular seus textos, escalas e ponteiros. O horário usado na renderização
  só avança na atualização do relógio, não entre as faixas de um mesmo quadro.
  Essas otimizações preservam o visual, os gestos e os buffers parciais; o
  ganho de fluidez e a ausência de rastros ainda precisam ser medidos no painel.

Para validar no dispositivo, abra e feche os acessos rápidos lentamente e
rapidamente; confira o ciclo 35/50/75/100, ECO pela bateria e saída de ECO mantendo 35%.
Arraste para cima a partir dela e confirme que fecha sem trocar o modo. Revele a lista, cancele o
gesto e retorne ao relógio. Observe especialmente a borda móvel e os submostradores que
reaparecem. Repita após apagar e acordar a tela, verificando que o primeiro
toque apenas acorda e que a hora é atualizada.

### CPU e biblioteca gráfica

A configuração em teste usa apenas a CPU a 240 MHz. Os caches permanecem nos
valores validados de 16 KiB para instruções e 32 KiB para dados; flash e PSRAM
continuam a 80 MHz, com linhas de cache de 32 bytes. LVGL permanece no fluxo
original de compilação, com `-O0` e `LV_MEMCPY_MEMSET_STD=0` (padrão da
biblioteca). Antes de testar outro ajuste, é necessário confirmar no relógio
que display, toque, gestos, serial e sincronização NTP continuam funcionando.

O teste anterior conjunto de CPU a 240 MHz, caches 32/64 KiB, LVGL com `-O2` e
rotinas de memória da plataforma compilou, mas foi seguido de tela apagada e
ausência de saída serial no dispositivo. Esses ajustes foram revertidos em
conjunto para recuperação; a causa individual ainda não foi isolada. Não
reaplique o conjunto. Futuras experiências devem alterar uma opção por vez,
verificando boot, display e serial antes de prosseguir. A otimização de recorte
vetorial anterior, confirmada pelo usuário, foi preservada.

As escolhas de CPU e cache estão em `sdkconfig.defaults`. Em um checkout já
configurado, atualize também as mesmas opções no `sdkconfig.waveshare_esp32_s3_touch_lcd_146`
local: defaults não substituem opções já salvas. Confira os valores efetivos
em `.pio/build/waveshare_esp32_s3_touch_lcd_146/config/sdkconfig.h` após compilar.
Para recuperar o dispositivo, use `pio run -t upload`: ele grava bootloader,
partições e aplicação com o mesmo build, nos endereços corretos. Não grave
apenas a aplicação ao trocar configurações de cache. Se o reset automático
não funcionar, entre no bootloader com BOOT pressionado ao acionar RESET,
solte BOOT e confira a porta USB antes de repetir o upload.

O alvo de 50 FPS não é uma medição: compare os mesmos arrastes no hardware.
O monitor opcional `LV_USE_PERF_MONITOR` do LVGL mede atividade do renderizador,
não a utilização total dos dois núcleos, e sua sobreposição também gera desenho.
Deixe-o desativado no firmware normal para preservar a política de tela apagada.

Referência: [otimização de velocidade do ESP-IDF 5.3.1](https://docs.espressif.com/projects/esp-idf/en/v5.3.1/esp32s3/api-guides/performance/speed.html).

### Configurações que não devem ser reintroduzidas

O heap de objetos LVGL deve permanecer com **128 KiB em PSRAM**, via
`LV_MEM_POOL_ALLOC` e `platform/lvgl_memory.c`, mantendo TLSF e uma única
reserva reutilizável. Não confundir esse pool com os dois buffers de pixels
`1/20`. Ao abrir Clima com o pool estático na RAM interna, o SPI falhava antes
da rede e o TLS falhava por falta de memória. A mudança liberou 128 KiB internos;
o usuário confirmou dados e ausência de listras, inclusive sem atraso de rede.

Antes de acrescentar HTTPS, tarefas ou grandes caches, confira memória interna
livre e maior bloco DMA durante a operação. O percentual de RAM no build não
mostra essa pressão. Preserve as correções QSPI e use fases/logs para diagnosticar;
um sintoma visual semelhante não comprova a mesma causa. A investigação e as
regras de prevenção estão em [`weather.md`](weather.md#dificuldades-soluções-e-prevenção).

Após a inclusão do Notas, foram relatadas listras novamente já no boot, antes
de abrir o app. Como teste isolado, a opção global `LV_LABEL_TEXT_SELECTION`
foi restaurada ao padrão anterior; o destaque da composição passou a ser um
sublinhado local do editor. Buffers, QSPI, caches e espera síncrona foram
preservados. O teste no relógio não eliminou as listras, portanto essa opção
não foi confirmada como causa. A revisão seguinte moveu o cache das notas
(12.384 bytes) da RAM interna estática para alocação tardia na PSRAM, liberando
memória interna antes de inicializar display e Wi-Fi. Essa hipótese de pressão
de memória ainda precisa de validação física; o protocolo QSPI permanece igual.

Foram testadas no hardware e apresentaram falhas:

| Alteração | Resultado no SPD2010 |
| --- | --- |
| Buffer de `1/10` ou maior | Linhas pretas grossas e tela listrada. |
| Dois buffers de tela inteira | O relógio inicia o desenho e trava. |
| Transferência DMA de 8 KiB | Instável quando combinada aos buffers grandes. |
| Chamar `lv_disp_flush_ready()` somente no callback assíncrono do QSPI | A tela deixa de atualizar após o primeiro quadro. |

Para melhorar a fluidez daqui em diante, prefira simplificar o conteúdo
redesenhado durante transições: menos objetos vetoriais ativos, menos texto ou
ticks e nenhuma tarefa de rede concorrendo com o gesto. Qualquer mudança no
driver deve ser testada isoladamente, com um firmware de recuperação pronto.

## Touch espúrio

O touch SPD2010 pode reportar um ponto isolado quando a tela não está sendo
tocada. O script de build aplica debounce no limite LVGL: um contato precisa
aparecer em duas amostras consecutivas, permanecer próximo e ter intensidade
válida. A liberação é imediata. Isso evita acordar a tela, alternar brilho ou
abrir painéis sem interação real.

## Verificação do volume

`tests/run_sound_tests.ps1` executa o gerador real com I2S simulado: confirma
silêncio em zero, inicialização tardia, cinco ganhos crescentes sem overflow,
canais estéreo iguais, silenciamento durante um aviso e prévia finita de
120 ms, sem fila e cancelada pelo nível zero.
`tests/run_Relogio_ui.ps1 -System` cobre restauração da preferência, ciclo completo,
salvamento, primeiro toque para despertar e arraste sobre o controle sem alterar
volume ou tocar prévia. O usuário confirmou o controle de volume no relógio.
O novo bip de confirmação e a ausência de distorção no nível máximo precisam
ser avaliados no speaker do relógio.

## Lista de apps em arco

Os ícones compartilham a paleta e o desenho vetorial, mas cada app deve ter
silhueta e elemento central próprios, legíveis no contêiner de 44 × 44 px.
Evite repetir uma caixa com pequenos quadrados para representar funções
diferentes. Compare sempre o conjunto no tamanho real do launcher.
Calculadora usa operadores abertos; Calendario, uma folha com argolas e data
grande; Notas, uma folha com linhas; Relogio, um cronômetro; Clima, sol e nuvem.

O launcher mostra ícone e nome diretamente sobre o fundo, sem título fixo.
As linhas têm 64 px de altura e centros separados por 82 px. O centro dos
ícones acompanha o lado esquerdo de um arco de raio 166 px, centrado em
(206, 206): mais à esquerda no meio da tela e mais à direita nas extremidades.
A opacidade diminui nos últimos 48 px antes do limite vertical de 178 px.
Ícone, disco e nome recebem o mesmo fade ao sair pelo topo ou pela base,
inclusive os ícones vetoriais desenhados diretamente. A linha inteira fica
invisível ao atingir esse limite, antes de ser reciclada na rolagem circular.
O teste de interface compara o contraste dos pixels de cada ícone no centro
e a meia opacidade nas duas extremidades, além dos testes físicos descritos abaixo.

Arrastar verticalmente no conteúdo rola a lista infinitamente nos dois sentidos,
sem inércia. As linhas são recicladas fora da área visível; posição em arco e
opacidade são recalculadas no máximo a cada 20 ms, apenas quando há mudança
e a tela está acesa. A passagem entre último e primeiro mantém o espaçamento.
A primeira abertura centraliza o conjunto; reaberturas preservam a rolagem.
Ícone e nome abrem o mesmo app, e um arraste não gera clique na liberação.
Os 60 px superiores continuam reservados para puxar o launcher para baixo:
120 px confirmam o retorno ao relógio; movimentos menores cancelam.
Contatos reiniciam a inatividade; a animação de rolagem não conta como atividade.

O diagnóstico `launcher_scroll_autotest` exercita scroll lento/rápido, inversões,
pausas e passagens circulares no display físico, com entrada programada e
medição de desenho, QSPI e memória. Não integra o firmware padrão. Procedimento
e limites em [`launcher-scroll.md`](launcher-scroll.md).
O mesmo diagnóstico inclui variantes visuais temporárias para isolar ícones,
nomes, discos, fade e recorte, comparando as mesmas posições e área enviada.
Ao concluir, restaura o visual completo; essas variantes não são opções de uso.

O padrão reutiliza o fundo do launcher em um cache RLE limitado a 16 KiB na
PSRAM, gravado das faixas normais antes dos filhos. A aparência, o fade e os
gestos são preservados. O cache atua somente com a lista totalmente aberta
e sem outro app visível por baixo; durante as transições o desenho vetorial
original permanece. Mudança de fundo/cor, captura incompleta e falha de reserva
também conservam o vetor. Não há novo timer, framebuffer ou mudança de driver.
Comparação física, orçamento de memória e regressões no mesmo relatório.

Verificação: `tests/run_Relogio_ui.ps1 -System` cobre deslocamento pelo arco,
rolagem por toque sem abertura acidental, abertura por ícone/nome e fechamento
confirmado/cancelado. Build e gravação passaram. O usuário confirmou no relógio
que a lista em arco ficou correta, aprovando o comportamento visual e a interação.
As capturas ficam em `.pio/host-tests/19-launcher-arc.bmp`
e `.pio/host-tests/20-launcher-scrolled.bmp`.
A suíte também percorre várias voltas nos dois sentidos e verifica continuidade,
parada ao soltar, seleção após a passagem entre último e primeiro e preservação
da posição ao reabrir. Em 19/11/2026, build padrão e suíte `-System` passaram;
o firmware foi gravado com hashes verificados. Após testar no relógio, o usuário
aprovou a rolagem infinita e a correção do fade dos ícones: "perfeito!".

## Clima

Clima abre numa tela única: título `CLIMA` em Montserrat 24 amarelo a y=34,
localização `São Paulo` a y=68 e ícone vetorial em área de 56 × 48 px a y=99.
A temperatura usa Montserrat 48 a y=151. Condição, sensação, umidade e
mínima/máxima ocupam y=210/241/266/291. Os textos de 18 px usam o complemento
de acentos já presente no Notas. Não há botões nem animação de carregamento.

A idade fica a y=324 e o estado a y=349: `Atualizando...`, `Falha ao atualizar`
com cache ou a causa resumida sem cache. Sem leitura válida, mostra `--°C` e
`Sem dados`. A fonte dos dados, `Open-Meteo`, aparece em Montserrat 12 a y=380.
As larguras variam de 140 a 300 px para caber no painel circular.

Após relato de listras imediatamente ao abrir, um teste com atraso de 2 s
mostrou falhas SPI antes da rede, pouca RAM interna livre e falha de alocação
no TLS. A correção move o pool de objetos LVGL de 128 KiB para PSRAM, mantendo
tamanho, TLSF, buffers de pixels e configuração QSPI. O usuário confirmou
Clima sem listras e com dados. O atraso de diagnóstico foi retirado após essa
confirmação; a consulta inicia normalmente ao abrir. O usuário também confirmou
o funcionamento da versão final sem atraso, com dados e sem listras. O procedimento e os logs estão em
[`weather.md`](weather.md#listras-ao-abrir--teste-de-isolamento).

O cache permanece visível durante a consulta e após falhas. A idade parte do
horário local da medição; inclui minutos, horas ou dias. Sem hora compartilhada
válida ou se ela for anterior à medição, mostra `Horário indisponível`. Depois
de uma referência válida, a contagem continua mesmo se o RTC falhar. Um timer de 250 ms
aplica resultados e só altera textos quando mudam. A idade é revista na abertura,
no resultado, ao despertar e a cada minuto com tela ativa. Com backlight apagado,
não lê RTC nem altera objetos; `on_hide` pausa o timer. A consulta em andamento
pode terminar e persistir sem acordar a tela.

Arrastar mais de 80 px para a direita, com predominância horizontal de 20 px,
volta ao launcher. A árvore inteira é vinculada uma vez a `ui/app_input.h`;
o gesto consome o contato e toques prolongados registram atividade. A proteção
global consome o primeiro contato com a tela apagada.

`tests/run_weather_tests.ps1 -UI` cobre layout, cache, retorno sobre conteúdo
e ícone, contatos prolongados, pausa ao sair/apagar e resultados tardios.
`tests/run_Relogio_ui.ps1 -System` inclui Clima no launcher, no orçamento LVGL e
no teste do primeiro arraste após despertar. A renderização simulada foi
inspecionada; a consulta real e a memória durante TLS foram observadas no relógio.
Consumo, fluidez e picos de memória em outros cenários ainda exigem medição no
dispositivo. Os parâmetros do SPD2010 foram preservados.

## Calendario — Calendário

O ícone vetorial tem uma folha de 34 × 36 px, incluindo duas argolas claras,
contorno amarelo de 2 px e canto inferior direito dobrado. Um `31` fixo em
Montserrat 18 identifica o calendário; é um símbolo, não a data atual.
Não há grade de pequenos quadrados, para diferenciá-lo da calculadora.

Calendario funciona offline e abre no mês do relógio compartilhado, alimentado
pelo RTC/NTP e avançado por tempo monotônico. A semana começa no domingo;
meses de 2000 a 2099 incluem anos bissextos e até seis linhas. As telas de mês
e detalhe não exibem o nome do app no topo, deixando essa área livre para
respiro visual; mês e ano ficam a y=68/95. Não há setas. Arrastar de baixo para
cima avança um mês; de cima para baixo retorna um mês. A troca exige mais de
80 px verticais e predominância de 20 px sobre o deslocamento horizontal,
funciona também sobre a grade e Hoje e ocorre uma vez por contato, consumindo
a liberação para evitar seleção ou ação acidental. Nos limites do intervalo,
o gesto é consumido sem alterar o mês. No detalhe, gestos verticais não navegam.

Os cabeçalhos `D S T Q Q S S`, em Montserrat 12, começam a y=132. A grade tem
294 × 174 px, em (59, 154), com sete colunas e seis linhas de células de
42 × 29 px. As células são uma exceção específica ao padrão de círculos de
atalho, necessária para leitura de um mês inteiro; não são sete opções em
2–3–2. Números usam Montserrat 18; hoje recebe disco amarelo de 28 px e texto
escuro. Células fora do mês ficam vazias e não recebem seleção. A pílula Hoje,
de 140 × 54 px a y=342, consulta essa hora e retorna ao mês atual sem leitura I2C.

Toque curto em um dia abre número ampliado, mês/ano, dia da semana e distância
até hoje (`Hoje`, `Amanhã`, `Ontem`, `Daqui a N dias` ou `Há N dias`). Arrastar
para a direita retorna ao mesmo mês; outro arraste volta ao launcher. O gesto
usa mais de 80 px e predominância horizontal de 20 px, em toda a árvore,
consumindo a liberação. Deslocamento de mais de 12 px na grade cancela a seleção.
Não há botão Voltar no topo.

Sem referência de hora válida, Hoje fica desabilitado e aparece `RTC indisponivel`. Se ainda
não houve data válida, o cabeçalho mostra `Sem data`; caso contrário, preserva
o mês consultado sem destacar hoje. Após obter uma referência válida, falhas
posteriores do RTC não apagam a data: a contagem compartilhada continua,
inclusive durante suspensão. A data é verificada a cada minuto, ao
abrir, ao despertar e em Hoje; o mês consultado permanece estável na virada
do dia. Não há rede, animação em repouso ou leitura/renderização com tela
apagada. Contatos reais, inclusive prolongados, reiniciam a inatividade via
`ui/app_input.h`; o primeiro contato com tela apagada somente acorda.

Verificação no host: `tests/run_Calendario_tests.ps1` e
`tests/run_Relogio_ui.ps1 -System`; capturas em `.pio/host-tests/Calendario-*.bmp`.
No relógio, validar toque nos dias das extremidades e sexta linha, retorno
sobre grade e Hoje, troca de mês por gestos, legibilidade e apagar/acordar.
Esses testes físicos permanecem pendentes; buffers, QSPI e pool LVGL mantêm
os parâmetros validados.

## Corrida

Tela inicial sem título duplicado: estado amarelo a y=58 (290 px), tempo
ativo Montserrat 48 a y=105 (330 px), distância Montserrat 24 a y=172,
velocidade a y=211 e ritmo a y=242. Tempo total/pontos ou nome do arquivo
ficam a y=278 em Montserrat 12. Durante a atividade, Pausar/Retomar e Finalizar
usam pílulas de 120 × 54 px, centros x=140/272, topo y=308; Iniciar/Nova/Tentar
isolados usam 140 × 54 px centralizados. Estilos e construtores compartilhados.
O ícone vetorial representa uma pessoa correndo dentro de 44 × 44 px.

Finalizar abre confirmação com Salvar de 140 × 54 px a y=280. Direita cancela;
Salvar fecha os arquivos e mostra distância, tempo ativo e médias. Subir nos
dados abre uma página com os nomes dos cinco CSV mais recentes no SD; descer
ou direita retorna. Não há setas, botão Voltar no topo ou exclusão automática.
Direita na tela inicial volta ao launcher e mantém corrida/pausa em andamento;
se estava somente preparando, libera o pedido de GPS. Gestos usam os limiares
globais (>80 px, horizontal > |vertical|+20), inclusive sobre os controles,
consumindo o contato. A árvore é vinculada uma única vez a `app_input`.

O timer de 1 s atualiza somente textos diferentes, pausa ao sair e não
renderiza com tela apagada. Toques prolongados contam como interação; timers,
UART e gravação não mantêm o backlight aceso. AUTO/ECO e primeiro toque de
despertar são preservados. Durante preparação/corrida/pausa a UART continua
com tela apagada e light sleep fica impedido. NTP indisponível também pode
abrir uma janela limitada de GPS para acertar a hora. Não há leitura de RTC ou
bateria com backlight apagado. Fluxo e limites em [`running.md`](running.md).

Verificação inicial: testes de gravação/parser/NTP e integração LVGL com UART
e SD simulados, capturas de preparação, gravação, pausa, confirmação, resumo
e registros. Ainda exige montagem do SD de 16 GB, latência de escrita, memória
interna/DMA, autonomia, precisão e importação do GPX do relógio no Strava.

## GPS

Corrida e fallback de hora podem manter a UART recebendo ao sair do app GPS
ou apagar a tela. O diagnóstico sozinho mantém a política abaixo. A nova
sincronização UTC/UTC−3 e seus limites estão em [`running.md`](running.md).

Uma tela sem título repetido mostra estado a y=58 em amarelo, latitude a
y=121 e longitude a y=184 em Montserrat 24, com seis casas decimais e sinais.
As legendas em Montserrat 12 ficam a y=102/165. Satélites em uso (y=234),
velocidade em km/h e altitude em metros (y=260) usam a fonte compartilhada com
acentos. A linha GSV a y=290 (310 px, Montserrat 12) mostra satélites listados
por talker, sem somar sistemas. HDOP e maior C/N0 recebido ficam a y=309
(300 px, Montserrat 12). O rodapé a y=335 tem RX44, baud e contadores NMEA/erros.
Larguras de 230–330 px mantêm o conteúdo dentro do recorte circular.
O ícone é uma seta de localização vetorial amarela, dentro dos 44 × 44 px.

O estado distingue `Procurando módulo`, `Buscando satélites`, `Posição encontrada`,
`Serial sem sinal` e `Falha na UART`. Sem fix atual, coordenadas, velocidade
e altitude mostram traços; a serial válida sozinha não indica localização.
As casas decimais não representam garantia de precisão; HDOP não é erro em metros.
GSV e C/N0 são diagnósticos de aquisição, independentes de fix e UTC. Valores
ausentes/expirados mostram `--`, sem inventar zero. O relatório de satélites
em uso zerados, a interpretação e os limites estão em [`gps.md`](gps.md#diagnóstico-de-aquisição--11112026).

Arrastar mais de 80 px para a direita, com predominância horizontal de 20 px,
retorna ao launcher em qualquer parte do conteúdo e consome o contato. A árvore
é vinculada uma vez a `ui/app_input.h`. Toque prolongado registra atividade;
recepção e timer não mantêm a tela acordada. AUTO/ECO e o primeiro toque
reservado ao despertar continuam valendo. Apagar a tela encerra a recepção
antes do light sleep; acordar retoma se o app ainda estiver aberto.
Para aguardar a aquisição inicial, pode-se usar ON com ECO desativado.
Não há mapa. A hora compartilhada pode ser ajustada pelo fallback GPS descrito
em `running.md`; receber NMEA não garante UTC válido.
Em 07/11/2026, fotos do usuário confirmaram a tela antes e depois da aquisição,
com RX44/9600 baud, 11 satélites em uso, HDOP 1,1 e zero erros registrados após
o fix. O usuário confirmou resposta da velocidade ao caminhar em ritmos
diferentes. Perda/retorno de fix, apagar/acordar e consumo continuam pendentes;
consulte [`gps.md`](gps.md).

Subir nos dados abre **Assistência GPS**. O topo em y=58 mostra a fonte quando
conhecida: previsão/IGS, SD/Wi-Fi e eventual falha ao persistir. Mostra fase a y=102,
referência `CEP 04686-001 / raio 5 km` a y=164, contagens de GPS confirmados,
recusados, sem ACK e repetições a y=208. Em y=267 mostra o PRN/tentativa durante
o envio ou a quantidade de órbitas válidas informada pelo GPS a y=267 e RAM interna/maior
bloco DMA amostrados na operação a y=293. A pílula Atualizar tem 140 × 54 px,
centralizada em x=206, topo y=310. Descer ou direita retorna aos dados; direita
nos dados volta ao launcher. Gestos sobre Atualizar também consomem o contato.
Para preservar a reserva do heap LVGL, os seis campos de leitura são desenhados
no próprio objeto da página; a pílula usa o controle compartilhado. Só invalida
quando o conteúdo muda e a página está visível, no timer de 1 s.

GPS e Corrida solicitam assistência automaticamente. A página permite repetir
quando não houver operação nem corrida iniciada. Ausência de Wi-Fi, hora
confiável ou dados válidos é mostrada sem impedir aquisição independente.
Enviada não significa aceitação nem posição. A consulta NAV-STATUS pode não
ser respondida pelo firmware: nesse caso mostra o total de PRNs distintos
confirmados entre fontes em `ACK GPS no pedido`, ou `Status GPS: sem resposta`.
Um NACK orbital não encerra o lote: há no máximo duas repetições por registro,
seguidas dos demais satélites e da consulta de estado. Os contadores de GPS
são por registros únicos da fonte atual; ACK/NACK brutos podem incluir
repetições e AID-INI. `Envio parcial` não indica posição nem órbitas utilizáveis
confirmadas pelo receptor.
AUTO/ECO e primeiro toque reservado ao despertar são preservados; uma operação
de assistência ativa mantém o receptor e impede light sleep temporariamente,
sem manter backlight ou renderizar com tela apagada.

Somente no perfil temporário `gps_assist_diagnostic`, o boot abre GPS uma vez
para captura pelo USB, sem precisar de toque. O padrão continua abrindo o
mostrador. O perfil não acrescenta controles nem atividade artificial ao timer
de inatividade; conserva os gestos e AUTO/ECO, e não inclui comandos de standby.

Somente no ambiente `gps_standby_test`, subir na página de assistência abre um teste
de standby com resposta TXT a y=104 (280 × 100 px), estado a y=222 e contagem
regressiva a y=262. Versão e Testar 60 s usam pílulas de 120 × 54 px, centros
x=140/272, topo y=314, pelos construtores compartilhados. Durante o teste,
ambas ficam desabilitadas durante teste/assistência; o serviço recusa ações
concorrentes. Descer ou arrastar para a direita nessa página retorna à
assistência; direita nos dados volta ao launcher. O gesto consome o
contato inclusive sobre as ações. Sair/apagar interrompe a observação;
o comando temporário já enviado ao módulo segue seu próprio prazo. AUTO/ECO
e o primeiro toque reservado ao despertar são preservados. Estados de silêncio
e retorno são observações da serial, sem afirmar consumo reduzido. O teste
físico desse experimento está pendente; procedimento em `gps.md`.

## Calculadora

A calculadora nativa reúne tudo em uma tela, sem título. O visor ocupa
240 px de largura, centralizado em x=206, y=44, com texto alinhado à direita.
O teclado é uma exceção explícita ao padrão de atalhos: 20 teclas circulares
de 54 px. Números e operadores ficam em 4 colunas × 4 linhas, com centros
x=113/175/237/299 e y=175/233/291/349. As laterais têm dois controles cada:
`C` e `(` em x=51, `DEL` e `)` em x=361, ambos em y=175/233.
O intervalo é de 8 px na horizontal e 4 px na vertical; todas as teclas cabem
inteiramente no recorte circular, sem sobrepor áreas de toque. A antiga linha
de comandos acima do teclado fica livre, dando mais espaço ao visor.

```text
 C    7   8   9   /    DEL
 (    4   5   6   x     )
      1   2   3   -
      0   .   =   +
```

`C` limpa a expressão, `DEL` apaga o último caractere e `=` usa destaque
amarelo. As teclas são desenhadas por um único objeto, com as mesmas cores e
estados dos botões comuns (claro, pressionado, `=` em destaque). O toque vale
para a tecla em que o dedo começou e ainda está ao soltar: sair dela cancela,
e um gesto de voltar reconhecido também cancela. O ícone é formado pelos operadores `+`, `−`, `×` e `=`, sem moldura:
mais e igual em amarelo, menos e multiplicação em texto claro. Traços de 3 px
com pontas arredondadas ocupam uma área de 36 × 36 px dentro do contêiner de
44 px. O desenho vetorial direto substitui o antigo corpo retangular com
visor e teclas, evitando semelhança com Calendario e Notas.

Os novos ícones da calculadora e do Calendario foram inspecionados junto ao
conjunto em renderização LVGL no host, com build e testes de integração
aprovados. A legibilidade no painel físico ainda precisa ser confirmada.

Arrastar mais de 80 px para a direita, com predominância horizontal de 20 px,
volta diretamente ao launcher. O gesto vale no conteúdo e em todas as
teclas, consome a liberação e não exige botão Voltar. A tela vincula sua árvore
a `ui/app_input.h` uma única vez. Toques e contatos prolongados reiniciam a
inatividade; cálculos não contam como atividade. O primeiro toque com o
backlight apagado continua reservado ao despertar. Não há animações em repouso.

A entrada aceita até 64 caracteres. A avaliação respeita precedência de
multiplicação e divisão, parênteses e sinal unário. Resultados usam até 12
algarismos significativos; erros preservam a expressão para correção com `DEL`.

## Perfil compacto de 240 × 240

A variante [ESP32-2424S012C-I](esp32-2424s012c.md) executa o mostrador
analógico, o launcher em arco, o painel 2–3–2 e as telas compartilhadas
em pixels nativos de 240 × 240. Os 120 px de referência para abrir as
bandejas equivalem a cerca de 70 px no C3. A conclusão das bandejas dura
220 ms e a pressão longa no mostrador começa aos 600 ms.

O círculo superior direito alterna ECO e a engrenagem no inferior direito
abre **Ajustes**. O ajuste manual fica em **Data e hora**, dentro de Ajustes.
Arrastar para a direita sai do editor para Ajustes, ou de Ajustes para o
launcher.
Em **Ajustes**, **Hora pelo celular** deixa o relógio disponível por
Bluetooth por até um minuto. O Gadgetbridge no Android encontra
**Bangle.js Chronvs** e envia a hora ao conectar, se a sincronização de
horário estiver habilitada. A confirmação **Hora sincronizada** aparece
abaixo da lista de opções e o resumo de data e hora é atualizado. Sair de Ajustes
ou entrar no editor manual encerra a sessão manual.

O C3 recebe notificações nas janelas de Bluetooth de 15 s a cada 3 min.
Uma chegada acende a
tela e mostra um cartão com app e horário (amarelo), título, até três
linhas do texto, **+N não lidas** quando houver outras e **Toque para
abrir**. Sem toque, o cartão some após 15 s. Cada toque nele renova esse prazo. Se a notificação acendeu a
tela, a tela volta a apagar nesse momento. Tocar abre o detalhe.
Arrastar para a direita descarta o cartão e marca a notificação como
lida. O cartão não aparece durante chamada, alarme, timer, lembrete ou
aviso de evento, nem enquanto uma resposta é digitada. A notificação
continua não lida nesses casos.

Ao acender a tela com notificações não lidas, aparece a lista delas. Com
uma só, aparece direto o detalhe. O primeiro toque com a tela apagada
continua só acendendo. A lista segue a gaveta de apps: linhas com selo
circular de 60 px e duas linhas de texto (título e prévia) ao longo do
arco, esmaecendo nas bordas, com a linha central encaixada ao soltar. O
selo amarelo marca as não lidas e mostra a inicial do app. Tocar abre o
detalhe. No detalhe, arrastar para a direita volta à lista, e na lista
fecha e marca o conjunto como lido.

O detalhe mostra app e horário, título e o texto completo com rolagem
vertical. Se o Gadgetbridge informar `reply`, a pílula **Responder** abre
o teclado do Notas/Lembretes com até 120 caracteres. O teclado mostra o
destinatário e a contagem, e ✓ envia. O detalhe informa **Resposta na
fila...**, **Resposta enviada** ou **Resposta não enviada**, esta após
60 s sem conexão. Arrastar para a direita no teclado volta ao detalhe e
guarda o rascunho dessa notificação.

Os textos do C3 mostram emojis coloridos de 14 px. A fonte do Notas recorre
a um conjunto de 52 emojis, em `c3/emoji_font.c`. Um emoji fora do conjunto
aparece como contorno arredondado esmaecido. Seletor de variação, ZWJ e
tons de pele não ocupam espaço. Na última fileira do teclado de resposta
ficam `_`, 😀, ✓ e `#+=`. A tecla 😀 troca o teclado por uma grade de
4 × 3 células de 48 px. A primeira célula é **abc**, com a página atual
(`1/5`), e as outras mostram 11 emojis de 28 px por página. Arrastar para
cima avança a página, e arrastar para baixo volta. Como a grade é baixa, a
troca de página exige só 40 px de arraste vertical, com 10 px de folga
sobre o horizontal, e não os 80 px do gesto geral. Tocar num emoji o insere,
e cada emoji conta como um dos 120 caracteres. **abc** ou arrastar para a
direita volta às letras. A grade é um único objeto, que desenha as células,
em vez de 53 botões. Isso reduz o pico do heap do LVGL.

**Notificações**, no launcher, é o histórico das dez mais recentes, na
mesma lista em arco, com o mesmo detalhe e a mesma resposta. Quando o
celular apaga uma notificação (`notify-`), ela continua no relógio, marcada
como lida e ainda com **Responder**. O WhatsApp, por exemplo, apaga a
conversa inteira após uma resposta, inclusive mensagens que chegaram em
seguida. Arrastar da direita para a esquerda numa linha, ou no detalhe,
apaga a notificação do relógio. É o espelho do gesto de voltar, com os
mesmos limites: mais de 80 px e deslocamento horizontal maior que o
vertical mais 20 px. O contato é consumido. No detalhe aberto pelo cartão,
apagar fecha a tela. Na lista, ela é refeita sem a linha.

O Gadgetbridge aceita uma resposta por notificação, mesmo depois de o
celular limpá-la. No teste, a segunda e a terceira respostas à mesma
notificação foram enviadas, mas não chegaram. O relógio responde pela
própria notificação enquanto ela não foi usada. Depois, usa a mais recente
ainda não usada da mesma conversa (mesmo app e título), como a próxima
mensagem do contato. Sem nenhuma, o detalhe troca **Responder** por
**Respondida**, em cor esmaecida, e o texto ganha a altura da pílula. Arrastar
para a direita na lista volta ao launcher. As notificações não alteram
os gestos do mostrador nem as bandejas.
Os nomes no launcher do C3 usam a fonte com acentos, incluindo **Notificações**.

**SMS**, no C3, tem o ícone de balão com "SMS". A lista em arco mostra os
contatos (até 10) e termina com **Novo contato**, cujo badge `+` é
destacado. Tocar num contato abre o teclado da resposta com o título
"SMS para <nome>". **Novo contato** abre o mesmo teclado para o nome
(limite de 20) e depois um teclado numérico de 4 × 3 círculos, desenhado
por um único `lv_btnmatrix`, com **Salvar** em pílula. Arrastar da direita
para a esquerda num contato o exclui, com os limites do gesto de voltar.
Arrastar para a direita volta: do número ao nome (como foi digitado), do
teclado ou da lista ao passo anterior. A linha inferior da lista mostra o
estado do último envio.

**Música**, no launcher, mostra faixa e artista. A primeira fileira oferece
anterior, reproduzir/pausar e próxima. A segunda tem os botões **−** e **+**
para baixar ou aumentar o volume de mídia no celular. Arrastar para a
direita volta ao launcher.
Em **Ajustes → Localizar celular**, a tela oferece **Tocar no celular** e
**Parar toque**. Nela, arrastar para a direita volta a Ajustes.
As duas telas pedem a conexão ao abrir e mantêm o Bluetooth conectado
enquanto estão abertas e o visor está aceso. Um comando aguardando
conexão é enviado assim que o Gadgetbridge estiver pronto.
O pedido para localizar o relógio mostra um aviso se a tela estiver
acesa e o Gadgetbridge recebe uma confirmação.

No **Calendario** do C3, o detalhe do dia tem duas pílulas lado a lado:
**Lembretes** (preenchida) e **Celular** (contorno), em y = 314 de
referência, com a largura de par de 120 px. **Celular** abre a lista dos
eventos do Gadgetbridge que cobrem o dia: horário de início, `até HH:MM` no
último dia de um evento de vários dias, ou **Dia todo**. A lista rola na
vertical. Tocar abre o detalhe com título, horário, local e a nota
**Edite no celular**. Arrastar para a direita volta do detalhe à lista e
da lista ao dia. Não há criação, edição nem exclusão no relógio. Na grade
do mês, o ponto amarelo marca lembretes locais e o ponto claro marca eventos
do celular. Com os dois, os pontos ficam lado a lado.

Na hora de início de um evento com horário, o relógio acende a tela e mostra
**Evento do celular**, o título, o intervalo e o local, com **OK**. Eventos
de dia inteiro não geram aviso. Um evento recebido mais de 10 min depois do
início é marcado sem aviso.

Uma chamada recebida acende a tela e a mantém acesa enquanto toca. A tela
mostra **Chamada recebida**, o nome e o número, com **Recusar** (contorno)
e **Atender** (preenchida). Em chamada ou ao ligar, aparece **Encerrar**.
Depois de um toque, o rodapé mostra **Enviando...** até o Gadgetbridge
informar o novo estado. A tela some quando a chamada termina ou quando a
conexão fica 5 s perdida. Ela não responde ao gesto de retorno, como os
avisos de alarme.

Em **Relogio → Alarmes**, as linhas **Celular** são editadas no Gadgetbridge.
Em **Clima**, a cidade e a fonte informam de onde veio a última leitura.

O círculo à esquerda de **APPS** abre a confirmação **Desligar o relógio?**.
**Cancelar** ou arrastar para a direita retorna aos acessos rápidos.
**Desligar** coloca a tela e o C3 em repouso profundo. Um toque na tela pode
reiniciar o C3 enquanto a placa estiver alimentada. Alarmes, timers e
lembretes ficam inativos durante o repouso.

O ponteiro de temperatura usa o último valor do Clima e mostra `--` até
haver uma leitura. Timer, alarmes e lembretes exibem os avisos originais na
tela. O primeiro toque com brilho reduzido ou apagado só reativa o display.

No C3, o desenho e o toque usam os 240 × 240 pixels do painel. As medidas
de referência de 412 px são convertidas proporcionalmente. Os círculos
de 70 px passam a 41 px e as pílulas de 54 px passam a 31 px. As fontes
Montserrat são escolhidas para o tamanho nativo, com uma fonte de acentos
de 12 px para Notas e os rótulos em português. Os círculos preenchidos
mantêm a cor de fundo e as opções vazadas usam contorno cinza-esverdeado.

O gesto de voltar usa mais de 47 px na horizontal com margem de 12 px
sobre o deslocamento vertical. No launcher, o fechamento começa nos
35 px superiores e exige 70 px de movimento. A conclusão das bandejas
continua em 220 ms.

Quando os acessos rápidos chegam ao fim da abertura, o fundo cobre toda
a área do display e o vidro faz o recorte circular. Durante o movimento,
o LVGL desenha o contorno circular da bandeja.

Os tempos de desenho, envio e resposta aos gestos no C3 estão na
[comparação das bandejas](esp32-2424s012c.md#fluidez-das-bandejas).

Os aros externos e o disco central do mostrador usam uma imagem gerada
com as próprias cores e formas do Chronvs. Os ponteiros, números e
indicadores mantêm a composição e o comportamento originais.

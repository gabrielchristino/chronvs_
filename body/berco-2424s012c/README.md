# Berço de pulso para a ESP32‑2424S012C (placa sem a carcaça)

O berço é a caixa do relógio. Como na caixa preta original, o vidro cobre a
placa e o USB‑C, e nada atravessa a parede por cima. O vidro encaixa
num degrau no topo, e a placa entra num furo reto. Embaixo dela, na mesma
camada, ficam a bateria colada no verso, alinhada ao USB‑C, os conectores e o
interruptor. A pulseira usa conector estilo Apple Watch.

As pontas da pulseira ficam por baixo da placa, às 12h e às 6h, em duas
fendas ao lado da bateria. Cada fenda atravessa o berço de lado a lado, e a
ponta entra deslizando pela lateral, de 3h ou de 9h, como no Apple Watch:

```text
        ┌────────────────────┐      vidro, tela e placa
   ┌────┴────────────────────┴────┐ berço
   │        componentes           │
═══╪═══     │   bateria    │   ═══╪═══  pulseira
   └──────────────────────────────┘
```

O aro redondo desce inteiro até a base, sem degraus. Às 12h e às 6h, a
ponta da pulseira fica presa numa fenda reta, e a pulseira sai por baixo do
aro numa passagem cujo piso desce 25° (`STRAP_TILT`), para já abraçar o
pulso na saída, como as alças viradas para baixo dos relógios. O teto da
passagem é reto, na altura do teto da fenda (`EXIT_FLAT_ROOF`). Onde a cunha
sob a pulseira ficaria com menos de 0,8 mm, ela é cortada até a mesa.
A base é reta (sem arredondamento, para não deixar cicatriz onde as aletas encostam), a borda superior é arredondada com raio de 1,0 mm (`TOP_ROUND`; 0 volta ao bisel de 45°), deixando ~0,35 mm de borda plana antes do degrau do vidro, e a janela do USB‑C tem
um rebaixo externo para o plugue. Esses detalhes ficam no bloco **Acabamento** de `berco.py`.
A caixa também tem lateral inclinada e aro serrilhado; veja [Estilo](#estilo).
O fundo sai liso: a gravação do nome não ficou boa na impressão e está
desligada.

![Montado](preview-montado.png)
![Vista de cima](preview-cima.png)
![Lateral](preview-lateral.png)
![Explodido](preview-explodido.png)
![Fundo](preview-fundo.png)

## Peças

| Arquivo | Para que serve |
| --- | --- |
| `berco.stl` | Caixa do relógio, com o estilo. É a versão impressa e aprovada. |
| `tampa-saida.stl` | Tampa solta que fecha a saída em volta da pulseira (imprima duas, uma por lado): 41,5 × 13,4 × 4,85 mm, com a face do teto na mesa e sem balanço. Em cima, é a antiga rampa do teto, deixando 3,55 mm perpendiculares sobre o piso inclinado (`CAP_H`). Dos lados, abas descem até o piso e fecham o vão onde a pulseira afina de 31 mm, no conector, para 22 mm, na face externa (`BAND_W`, `BAND_TAPER_END`). Braços entram na fenda além das pontas do conector: fecham a entrada lateral e travam o conector de lado. A face externa fica 0,25 mm para dentro da caixa (`CAP_INSET`). Folgas: 0,7 mm para a borda da pulseira (`CAP_SIDE_CLEAR`), 0,35 mm no piso da fenda e da rampa, no fundo da fenda e no corte da cunha (`CAP_SLOT_CLEAR`) e 0,05 mm no teto (`CAP_TOP_CLEAR`). Histórico: com folgas de 0,2 mm, vão de 3,5 mm e nenhuma no teto, a primeira quase não encaixou; com 0,35 mm, lateral 0,7 mm, vão de 3,7 mm e 0,15 mm no teto, a segunda encaixou bem dos lados mas ficou frouxa na altura, então só a altura baixou 0,25 mm. Coloque a pulseira e depois empurre a tampa pela saída, com a face plana contra o teto. |
| `suporte-mesa.stl` | Suporte de mesa em C, como os de loja, para dois relógios lado a lado: 110 mm de comprimento, 66 de base e 64 de altura (`STAND_*`). O C (raio 25 mm, o "pulso") fica em balanço, preso só por uma parede numa ponta e aberto embaixo, 10 mm acima da base. A pulseira fechada entra deslizando pela ponta livre, abraça o C e a caixa fica em cima. O STL sai com a parede na mesa e o C para cima, como imprime: sem balanço e sem suporte. Lâmina de 3 mm. |
| `berco-fino.stl` e `tampa-saida-fino.stl` | Variante fina, em teste, gerada com `-- --fino` (sem a opção, os arquivos aprovados não mudam). O vidro de cima (42 mm) apoia sobre o topo da caixa, sem degrau. 1ª impressão (Ø 41,9, parede de 1,05 mm sem anel de dentro): bem mais agradável no pulso, mas o USB‑C empurrou a placa e o vidro ficou desalinhado com a caixa. Agora a caixa cresce 2 linhas de 0,42 mm para fora em toda a volta (`FINO_EXTRA`): Ø 43,6 mm, 12,64 mm (13,64 com o vidro), 5,24 cm³. Essa sobra forma o anel de dentro, com o corte no lado do USB‑C até o topo, como na caixa aprovada; ali a parede fica com ~1,05 mm. Fendas na posição da caixa aprovada; lateral de baixo a 2°, topo com raio 0,4 mm, estrias de 0,2 mm, fundo de 0,64 mm sob a bateria, piso da fenda de 1,2 mm e gravação de 0,24 mm. A tampa é só a rampa: ao lado da pulseira não sobra lugar para os braços. Pensada para camadas de 0,08 mm e linhas de 0,42 mm. |

| Medida gerada | Valor |
| --- | --- |
| Diâmetro | 46,0 mm, também de ponta a ponta: nada sai do contorno redondo. Com 44 mm, a caixa ficou 2 mm menor que o vidro |
| Altura | 14,0 mm, de baixo para cima: 1,0 de fundo + 8,0 sob a placa + 4,0 de placa + 1,0 de vidro, rente ao aro. Sob a placa ficam a bateria, os fios, o USB‑C e o interruptor (`LAYER_H` = 8,0, sanduíche de 12 mm − placa). Sobre as fendas sobram 3,0 mm: cabem os botões e os fios soldados (`OVER_SLOT_H` = 2,5 + `OVER_SLOT_CLEAR` = 0,4). Os dois plugues (bateria, 6 mm, e o de 3 mm) saem, e os fios vão soldados direto na placa |
| Encaixe da placa | O vidro de cima (Ø 42 mm, `GLASS_TOP_D`, medido) encaixa num degrau de 1 mm no topo (`USB_TOP_STEP`), com 0,25 mm de folga por lado (`GLASS_TOP_CLEAR`) e uma borda de 1,75 mm em volta, como na caixa original. No berço anterior o degrau tinha Ø 41,2 mm, menor que o vidro, e ele ficou por cima da borda. Embaixo dele, o furo reto de Ø 39,8 mm desce até o teto das fendas, a 6,0 mm da mesa: sobram 3,0 mm sob o verso da placa para os conectores e botões que ficam sobre as fendas. A parede tem uma parte de fora inteira e um anel de dentro, com um vão de 60° no lado do USB‑C (`USB_GAP_DEG`), do degrau até o teto das fendas; no vão, a parede tem 1,4 mm (`USB_OUTER_WALL`). Sem nervuras: o vidro é colado, como no original |
| Giro da placa | USB‑C às 3h (`BODY_TURN` = 0): a bateria, alinhada ao USB‑C, fica entre as fendas, e o interruptor perto das 6h |
| Janelas | Saem da placa, porque o USB‑C (4 mm) e o interruptor (3 mm) ficam rentes ao verso dela e têm o topo alinhado. USB‑C: 9,1 × 3,4 mm, sem chanfro, com o topo 0,2 mm abaixo do verso da placa (`USB_TOP_GAP`). A de 9,2 × 3,6 com chanfro de 0,4 mm sobrou cerca de 1 mm nas laterais e embaixo. Por fora, um rebaixo de 12,5 × 7,0 mm e 0,8 mm de fundo (`USB_PLUG_W`, `USB_PLUG_H`, `USB_PLUG_DEPTH`) acompanha a curva da parede e recebe a capa do plugue, para o cabo encaixar até o fim; em volta da janela sobram 0,6 mm de parede. Interruptor: 4,5 × 2,6 mm, 1 mm acima do centro do corpo dele (`SWITCH_RAISE`), 82,5° no sentido horário a partir do USB‑C (`SWITCH_FROM_USB`) |
| Compartimento da bateria | Faixa de ±7,0 mm entre as duas fendas, do piso ao verso da placa, de parede a parede (`R_BATT`). A bateria (~30 × 12 mm) vai do fim do USB‑C até o fim do ESP32, apoiada sobre ele; o corpo do USB‑C também fica nessa faixa |
| Trilhos da pulseira | Fendas de 3,5 × 5,2 mm, abertas nas duas laterais para a ponta de 31 mm entrar deslizando, com piso de 1,5 mm e teto de 1,0 mm, a ponta indo de 9,0 a 14,2 mm do centro e saindo por baixo do aro em 25°; piso liso, sem ressaltos |

## Estilo

O `berco.stl` sai com o acabamento abaixo, aprovado na impressão. Nada dele
precisa de suporte extra ou aumenta a peça. Cada recurso tem uma chave no
bloco **Estilo** de `berco.py`, e `ESTILO = False` desliga todos de uma vez:

| Recurso | Chave | O que faz |
| --- | --- | --- |
| Lateral inclinada | `STYLE_TAPER_DEG` = 6 | Abaixo do apoio da placa, a parede estreita 6° para baixo. Mais que isso deixa os cantos da ponta da pulseira para fora. As aletas de suporte acompanham a inclinação. |
| Topo inclinado | `STYLE_TOP_TAPER_DEG` = 6 | Acima do apoio da placa, a parede também estreita 6°, agora para cima, e o topo fecha 0,5 mm. As estrias acompanham a inclinação. Mais que isso come a borda plana em volta do degrau do vidro. |
| Aro serrilhado | `STYLE_KNURL`, `KNURL_*` | 60 estrias arredondadas, de 0,25 mm de profundidade, nos 3 mm de cima. |
| Saídas da pulseira | `STYLE_EXIT_ROUND` = 0,8 | Só para a saída reta (`STRAP_TILT = 0`): arredonda a borda do piso e chanfra a do teto. Com a saída angulada, fica desligado. |
| Gravação no fundo | `STYLE_ENGRAVE`, `ENGRAVE_*` | Desligada (`''`): o texto ficou ruim na impressão. Com um texto, como `'TEMPUS'`, sai em baixo relevo de 0,4 mm sob a bateria, espelhado para ler com o relógio virado. |

O teto das letras gravadas é uma ponte de 0,4 mm sobre cada traço, como em
qualquer texto no fundo. Se as letras fecharem na primeira camada, aumente
`ENGRAVE_SIZE` ou reduza a compensação de pé de elefante no Cura.

No topo arredondado, as camadas formam uma leve escadinha. Use altura de
camada variável no fatiador, com camadas finas só no último 1,5 mm.

Acabamentos que dependem só do fatiador, sem mudar o modelo:

- **Pele difusa** (*Fuzzy skin*), só nas paredes externas: deixa a superfície
  fosca e esconde as linhas de camada. Use espessura de 0,2–0,3 mm e
  distância entre pontos de 0,5–0,8 mm. Ela também afeta as paredes das
  fendas e pode apertar a pulseira.
- **Troca de cor no aro:** em *Extensões → Pós‑processamento → Modificar
  G‑code*, adicione *Pausar na altura* em 11,6 mm, onde começa a serrilha, e
  troque o filamento na pausa.

## Medidas

Os valores ficam no topo de `berco.py`.

Contorno da placa, da [ficha da Guition](https://www.guition.com/icms/upload/fb081940d6fc11f09850077a33e1404f/FTPData/UEditor/file/2026121/1768961091229/ESP32-2424S012%20Specifications-EN.pdf):

- Placa e tela redondas de Ø 37,0 mm (`BODY_D`), com uma aba de 14,23 mm
  (`TAB_W`) para o USB‑C que leva a altura total a 38,5 mm. Área visível de
  Ø 32,4 mm.
- Pela foto do verso na ficha: o interruptor fica na borda, 90° no sentido
  horário a partir da aba, vista de frente; o conector da bateria (JST
  1,25 mm) fica perto da borda, entre os dois.

Medidas com paquímetro:

- Diâmetro interno da carcaça preta: cerca de 39,5 mm, o que confirma o
  contorno da ficha com folga.
- Sanduíche inteiro (vidro, tela, placa, componentes e bateria colada
  atrás): cerca de 15 mm. Como a caixa original, de 11 mm, guardava tudo,
  do vidro ao verso da placa ficou estimado em 6,0 mm (`BODY_H`), com 2,6 mm
  para os componentes do verso (`BACK_CLEAR`).
- Caixa original, pelo desenho e pelas fotos: parede de quase 2 mm e degrau
  de cerca de 2 mm onde o vidro era colado. No berço impresso esse degrau
  não serviu (veja Encaixe da placa). Tinha também um recorte interno do lado
  do USB‑C.
- Ponta da pulseira (`CONN_LEN`): 31 mm de largura, cerca de 5 mm de
  profundidade e espessura uniforme entre 3 e 3,5 mm. Ela não tem uma parte
  mais grossa para os lábios do trilho segurarem. Por isso, na primeira
  versão, com boca de 3,7 mm, ela entrou mas ficou frouxa.
- O trilho agora é uma fenda justa (`CH_INNER_H` = 3,0 mm, a mais apertada da
  primeira rodada de `teste-trilhos`, que foi a aprovada) que cobre toda a
  ponta (`CH_INNER_D` = 5,2 mm). No piso há três ressaltos arredondados
  (`BUMP_*`), alinhados às fendas pretas da ponta (centros a −7,5, 0 e
  +7,5 mm do meio, 1,8 mm do fim da ponta). Ao deslizar a pulseira, eles
  entram nessas fendas e travam. Os ressaltos têm o topo arredondado no
  sentido do deslize, para a ponta passar por cima ao entrar de lado.
- Depois, os ressaltos foram desligados (`BUMP_OFFSETS = ()`) para
  simplificar a impressão: a fenda justa segura a ponta sozinha.
- Na primeira impressão completa, o trilho ficou firme, mas as alças de 58 mm
  deixaram o relógio grande para o pulso. Por isso as fendas passaram para
  baixo da carcaça (`MOUTH_Y`, `CH_FLOOR`, `CH_ROOF`, `BAY_WALL`).
- Na primeira impressão do berço compacto, o encaixe ficou frágil e a ponta,
  frouxa: o piso de 1,2 mm sob a fenda, preso só pelo fundo, flexionava. O
  piso passou para 1,8 mm (`CH_FLOOR`) e a parede entre o compartimento e a
  fenda para 2,0 mm (`BAY_WALL`). A altura total não mudou: a fenda subiu
  dentro do bloco. Com o piso firme, a fenda de 2,9 mm ficou justa demais
  (foi preciso aquecer); ela voltou para 3,0 mm (`CH_INNER_H`).
- No berço da placa sem carcaça, a fenda de 3,0 mm não deixou a pulseira
  entrar e o teto cedeu entre as aletas. A fenda passou para 3,5 mm, as
  aletas ficaram a cada 2,5 mm, e o compartimento cresceu 0,5 mm
  (`BAY_H`) para manter 1 mm de laje: a caixa tem 16,5 mm.
- A bateria passou a ficar no verso, alinhada ao USB‑C e na mesma camada
  dele (sanduíche de 12 mm sem o vidro). A placa voltou ao giro 0, com o
  USB‑C às 3h, a bateria ficou entre as fendas e a caixa caiu para 14,0 mm. Os dois plugues que ficavam sobre as fendas saem.
  Para caber, o piso da fenda foi para 1,5 mm e o teto para 1,0 mm.
- O conector da bateria ficava sobre a fenda das 6h. Com a bateria solta,
  a placa foi girada 45° (`BODY_TURN`); com ela colada no verso, o giro
  voltou a 0.
- A carcaça preta foi retirada: a parede fina em volta dela trincou ao
  encaixar. Sem ela, o berço segura a placa direto, com parede de 3,25 mm, e
  ficou com 44 mm em vez de 48,6 mm.

Ainda estimado:

- Alturas medidas com paquímetro: vidro de Ø 42 mm, placa de Ø 38 mm e
  4 mm de espessura sob o vidro (`BOARD_T`), USB‑C de 4 mm (`USB_T`) e
  interruptor de 3 mm (`SWITCH_T`) rentes ao verso da placa. A espessura
  do vidro (`GLASS_T` = 1,0) foi tomada igual ao fundo do degrau, não
  de medida direta.
- O ângulo do interruptor veio da foto do verso da placa (88°), mas no
  berço impresso ele ficou meia largura à direita da janela e 1 mm acima.
  Passou para 82,5° e subiu 1 mm. A janela do USB‑C de 10 × 4,4 mm
  alinhou no topo, mas sobrou embaixo e dos lados: agora 9,2 × 3,6 mm,
  com o mesmo topo.

- Se a pulseira ficar frouxa sem os ressaltos, volte `BUMP_OFFSETS` para
  `(-7.5, 0.0, 7.5)` ou aperte `CH_INNER_H`.
- Não há botão de liberação: a pulseira sai empurrando de lado, com força.

Sem giro, o USB‑C fica às 3h e a pulseira às 12h e 6h. Se a imagem não
ficar alinhada, o GC9A01 gira de 90° em 90° pelo registrador de
orientação, sem custo.

## Gerar os STLs

```powershell
& 'C:\Program Files\Blender Foundation\Blender 5.2\blender.exe' --background --factory-startup --python-exit-code 1 --python body/berco-2424s012c/berco.py -- --preview
```

O script confere se cada malha é fechada, manifold e de um único sólido.
Ele gera o `berco.stl`, o `tampa-saida.stl` e o `suporte-mesa.stl`. Com `-- --fino`, gera só a variante fina (`berco-fino.stl` e `tampa-saida-fino.stl`). Com `--preview`, também renderiza as cinco imagens do berço.

## Impressão

- PETG é preferível: as nervuras cedem um pouco sem trincar. Em PLA, se o
  encaixe ficar duro demais, reduza `RIB_INTERFERENCE` até 0. Evite
  amolecer a peça com ar quente: ela empena ou ovaliza.
- Use bico de 0,4 mm, camada de 0,16–0,20 mm, 3–4 perímetros e 25 % de
  preenchimento.
- Imprima o berço com o fundo na mesa.
- O teto de cada fenda é plano, para apertar a ponta da pulseira, e fica a
  5,0 mm da mesa. Por isso o suporte já vem desenhado no modelo: aletas
  finas dentro da fenda (bloco **Suporte desenhado no modelo** de `berco.py`).
  - Cada aleta tem 0,6 mm de espessura, e elas ficam a cada 2,5 mm, a 1,0 mm
    da parede do fundo (`SUP_CLEAR`; com 0,4 deixavam cicatriz). Elas vão até
    0,3 mm da superfície externa, para as paredes da borda sobre a saída da
    pulseira também terem apoio.
  - No Cura, a primeira camada do teto sai em linhas diagonais
    apoiadas nas aletas, com vãos de cerca de 4,5 mm. Isso é esperado.
  - As aletas diagonais das laterais da saída (`SIDE_FIN_ANGLES`) foram
    desligadas. Com a base reta, a borda perto das 3h e 9h fica só com
    filetes de menos de 2 mm² no ar; confira essa região no Cura. Para
    religar, use `(27.5, 35.0, 42.5, 50.0, 57.5, 65.0)`.
  - Na saída angulada, as aletas descem junto com o piso da passagem e,
    além da cunha, apoiam direto na mesa. Elas passam 4 mm para fora do
    berço (`SUP_OUT`), sempre 0,2 mm abaixo do teto, sem tocar a peça. Esse
    pé firma as aletas na mesa; por isso o STL mede 53 mm no sentido da
    pulseira.
  - Na rampa, as aletas não tocam a peça: ficam 0,4 mm acima do piso
    inclinado (`SUP_SLOPE_GAP`) e 0,8 mm à frente do corte da cunha
    (`SUP_SIDE_GAP`). Fundidas ali, faziam uma ondinha na parede por aleta.
  - O teto da saída é reto até a face externa (`EXIT_FLAT_ROOF`), a 5,0 mm da
    mesa, como o da fenda. Inclinado, ele fazia o aro sobre a saída crescer
    em balanço para dentro, e na impressão os fios caíram sobre a pulseira.
    Reto, ele vira uma única ponte sobre as aletas. Só o piso desce 25°;
    acima da pulseira sobra uma fresta, que não atrapalha o encaixe.
  - Sob a borda desse teto, uma parede fina em arco (`EDGE_WALL`, 0,6 mm)
    fica rente à face externa e 0,2 mm abaixo do teto, ligada às aletas.
    Ela segura o perímetro externo da ponte, que é o que mais cede. A 0,3 mm
    para dentro, só tocava 0,1 mm desse perímetro e a borda ficava no ar. Uma aleta em arco parecida, nas laterais, já grudou na borda;
    se esta também grudar, aumente `EDGE_WALL_INSET` ou desligue com
    `EDGE_WALL = False`.
  - O teto inclinado anterior, com o trecho plano no fim (`EXIT_LIP_FLAT`,
    `EXIT_LIP_HALF`), volta com `EXIT_FLAT_ROOF = False`.
  - Entre o topo da aleta e o teto fica 0,2 mm de ar, uma camada. O teto é
    impresso como ponte de 1,9 mm entre elas e não gruda.
  - Para tirar, quebre cada aleta junto ao piso com uma chave fina ou um
    alicate de bico, pela saída sob o aro ou pelas laterais, e puxe. Depois,
    passe a pulseira algumas vezes para alisar.
  - Para voltar ao suporte do fatiador, use `BUILTIN_SUPPORT = False`.
- O resto do modelo tem saliências de no máximo 45°: as pontas das
  nervuras. Isso foi conferido nas normais dos STLs.
- No Cura:
  - **Gerar suporte:** desligado. As aletas já fazem esse papel.
  - **Ativar configurações de ponte:** ligado. Ajuda o teto a sair liso.
  - **Altura da camada:** 0,2 mm, igual ao `SUP_GAP`. Com camada menor, aumente
    `SUP_GAP` para um múltiplo dela, senão a aleta pode colar no teto.

## Montagem

1. Tire as aletas e a parede da borda das duas saídas (veja Impressão).
2. Deixe a bateria colada no verso, alinhada ao USB‑C e centrada nele, com
   os fios por cima dela, sem passar sobre o USB‑C. Tire os dois plugues
   (bateria e o de 3 mm) e solde os fios direto na placa, deitados e
   isolados com Kapton: sobre as fendas sobram só 3 mm. Ela tem de caber em
   ±7,0 mm de largura.
3. Desça a placa com o USB‑C alinhado à janela até a bateria apoiar no piso. Para
   fixar, use cola de contato ou fita dupla face fina na borda do vidro,
   como na caixa original.
4. Encaixe a ponta da pulseira na fenda pela lateral (3h ou 9h) e deslize
   até ela ficar centrada.
5. Empurre uma `tampa-saida` em cada saída, com a face plana contra o teto.
   Os braços laterais entram na fenda e travam a ponta.

Os botões BOOT e RESET ficam no verso, sem acesso com a placa montada. O
ESP32‑C3 grava pelo USB‑C sem eles; se precisar, tire a placa do berço.

A caixa com estilo foi impressa e aprovada, com o teto reto na saída, a
janela de 9,1 × 3,4 mm e o rebaixo do USB‑C. A `tampa-saida` ainda não foi
testada na impressão.

# Berço de pulso para a ESP32‑2424S012C (carcaça preta de fábrica)

O berço envolve os 8 mm de baixo da carcaça preta original da placa, guarda
a bateria embaixo dela e recebe uma pulseira com conector estilo Apple Watch.
A carcaça entra por cima e fica presa por pressão em nervuras verticais. A
parede cobre o furo lateral da carcaça. Os 3 mm de cima ficam à mostra, e é
por eles que se puxa a carcaça para soltar.

O relógio fica do tamanho do corpo, sem alças salientes. As pontas da
pulseira ficam por baixo da carcaça, às 12h e às 6h, em duas fendas ao lado
da bateria. Cada fenda atravessa o berço de lado a lado, e a ponta entra
deslizando pela lateral, de 3h ou de 9h, como no Apple Watch:

```text
        ┌────────────────────┐      carcaça
   ┌────┴────────────────────┴────┐ berço (parede de 1,2 mm)
═══╪═══     │   bateria    │   ═══╪═══  pulseira
   └──────────────────────────────┘
```

O aro redondo desce inteiro até a base, sem degraus. Às 12h e às 6h, a
pulseira sai por baixo dele por uma fenda reta, com piso de 1,2 mm embaixo.
A base é arredondada, a borda superior tem bisel de 45° e a janela do USB‑C tem
chanfro externo. Esses detalhes ficam no bloco **Acabamento** de `berco.py`.

![Montado](preview-montado.png)
![Vista de cima](preview-cima.png)
![Lateral](preview-lateral.png)
![Explodido](preview-explodido.png)

## Peças

| Arquivo | Para que serve |
| --- | --- |
| `teste-anel.stl` | Só a faixa da parede, com o USB‑C e as nervuras. Leva cerca de 20 min. Imprima primeiro para validar diâmetro, pressão e posição do USB‑C. |
| `teste-trilhos.stl` | Três fendas com 2,7 / 3,0 / 3,3 mm de altura, marcadas com 1, 2 e 3 pontos, centradas na medida aprovada. Só é preciso reimprimir se quiser ajustar mais. |
| `berco.stl` | Peça final. |
| `berco-estilo.stl` | Mesma peça e mesmo encaixe, com acabamento de teste. Veja [Variante de estilo](#variante-de-estilo). |

| Medida gerada | Valor |
| --- | --- |
| Diâmetro | 47,8 mm, também de ponta a ponta: nada sai do contorno redondo |
| Altura do berço | 14,6 mm (1,0 de fundo + 5,6 de bateria + 8,0 de parede) |
| Altura montado | 17,6 mm: a carcaça sobressai 3,0 mm |
| Parede | 1,2 mm |
| Compartimento da bateria | Círculo de Ø 41,4 mm cortado a ±10,6 mm, entre as duas fendas; 5,6 mm de altura |
| Encaixe da carcaça | 0,20 mm de folga radial e 10 nervuras de Ø 1,0 mm que apertam 0,10 mm nos 5,5 mm de baixo |
| Janela do USB‑C | 12,5 mm de largura, aberta até o topo da parede, a partir de 1 mm acima do fundo da carcaça |
| Trilhos da pulseira | Fendas de 3,0 × 5,2 mm, abertas nas duas laterais para a ponta de 31 mm entrar deslizando, com o piso a 1,2 mm da mesa, a ponta indo de 11,8 a 17 mm do centro e saindo por baixo do aro, e três ressaltos de 0,45 mm no piso |

## Variante de estilo

`berco-estilo.stl` tem o mesmo encaixe da carcaça, das fendas e da bateria
que o `berco.stl`, com quatro mudanças de forma. Todas imprimem sem suporte
extra e não aumentam a peça. Cada uma tem uma chave no bloco **Variante de
estilo** de `berco.py`:

| Recurso | Chave | O que faz |
| --- | --- | --- |
| Lateral inclinada | `STYLE_TAPER_DEG` = 10 | Abaixo do apoio da carcaça, a parede estreita 10° para baixo: no fundo, a peça tem cerca de 1,4 mm a menos de raio. As aletas de suporte acompanham a inclinação. |
| Aro serrilhado | `STYLE_KNURL`, `KNURL_*` | 60 estrias arredondadas, de 0,35 mm de profundidade, nos 3 mm de cima. |
| Saídas da pulseira | `STYLE_EXIT_ROUND` = 0,8 | Arredonda a borda do piso e chanfra a do teto na saída de cada fenda. O teto é chanfrado, não arredondado, para não passar de 45°. |
| Gravação no fundo | `STYLE_ENGRAVE`, `ENGRAVE_*` | "CHRONVS" em baixo relevo de 0,4 mm sob a bateria, espelhado para ler com o relógio virado. |

![Estilo montado](preview-estilo-montado.png)
![Estilo lateral](preview-estilo-lateral.png)
![Estilo fundo](preview-estilo-fundo.png)

O teto das letras gravadas é uma ponte de 0,4 mm sobre cada traço, como em
qualquer texto no fundo. Se as letras fecharem na primeira camada, aumente
`ENGRAVE_SIZE` ou reduza a compensação de pé de elefante no Cura.

Acabamentos que dependem só do Cura, sem mudar o modelo:

- **Pele difusa** (*Fuzzy skin*), só nas paredes externas: deixa a superfície
  fosca e esconde as linhas de camada. Use espessura de 0,2–0,3 mm e
  distância entre pontos de 0,5–0,8 mm. Ela também afeta as paredes das
  fendas, então teste no `teste-trilhos` antes.
- **Troca de cor no aro:** em *Extensões → Pós‑processamento → Modificar
  G‑code*, adicione *Pausar na altura* em 11,6 mm, onde começa a serrilha, e
  troque o filamento na pausa.

## Medidas

Os valores ficam no topo de `berco.py`.

Medidas da peça real, com paquímetro:

- Carcaça preta (`BODY_D`, `BODY_H`): Ø 45 mm e 11 mm de altura.
- Abertura do USB‑C na carcaça: 11 × 4,5 mm, começando 2 mm acima do fundo.
  A janela do berço é maior para a capa do plugue passar pela parede de 1,2 mm.
  Se o seu cabo tiver capa maior que 12,5 × 6,5 mm, aumente `USB_W`/`USB_H`.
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
- Na primeira impressão completa, o trilho ficou firme, mas as alças de 58 mm
  deixaram o relógio grande para o pulso. Por isso as fendas passaram para
  baixo da carcaça (`MOUTH_Y`, `CH_FLOOR`, `CH_ROOF`, `BAY_WALL`).

Ainda estimado:

- A posição das fendas pretas e se elas existem também na face de baixo da
  ponta. Os ressaltos estão no piso. Se as fendas estiverem só na face de
  cima, encaixe a pulseira virada ou passe os ressaltos para o teto.
- Não há botão de liberação: a pulseira sai empurrando de lado, com força.

O USB‑C fica às 3h e a pulseira às 12h e 6h. Se a imagem do Chronvs ficar
girada nessa posição, gire‑a no firmware. O GC9A01 faz isso pelo registrador
de orientação, sem custo de renderização. Ajuste o mapeamento do toque junto.

## Gerar os STLs

```powershell
& 'C:\Program Files\Blender Foundation\Blender 5.2\blender.exe' --background --factory-startup --python-exit-code 1 --python body/berco-2424s012c/berco.py -- --preview
```

O script confere se cada malha é fechada, manifold e de um único sólido.
Com `--preview` ele também renderiza as quatro imagens do berço e três da variante de estilo.

## Impressão

- PETG é preferível: as nervuras cedem um pouco sem trincar. Em PLA, se o
  encaixe ficar duro demais, reduza `RIB_INTERFERENCE` para 0,05.
- Use bico de 0,4 mm, camada de 0,16–0,20 mm, 3–4 perímetros e 25 % de
  preenchimento.
- Imprima o berço com o fundo na mesa.
- O teto de cada fenda é plano, para apertar a ponta da pulseira, e fica a
  4,2 mm da mesa. Por isso o suporte já vem desenhado no modelo: aletas
  finas dentro da fenda (bloco **Suporte desenhado no modelo** de `berco.py`).
  - Cada aleta tem 0,6 mm de espessura, e elas ficam a cada 3,75 mm, a meio
    caminho dos ressaltos, sem encostar na parede do fundo. Elas vão até
    0,3 mm da superfície externa, para as paredes da borda sobre a saída da
    pulseira também terem apoio.
  - No Cura, a primeira camada do teto (4,2 mm) sai em linhas diagonais
    apoiadas nas aletas, com vãos de cerca de 4,5 mm. Isso é esperado.
  - Entre o topo da aleta e o teto fica 0,2 mm de ar, uma camada. O teto é
    impresso como ponte de 3 mm sobre elas e não gruda.
  - Para tirar, quebre cada aleta junto ao piso com uma chave fina ou um
    alicate de bico, pela saída sob o aro ou pelas laterais, e puxe. Depois,
    passe a pulseira algumas vezes para alisar.
  - Para voltar ao suporte do fatiador, use `BUILTIN_SUPPORT = False`.
- O resto do modelo tem saliências de no máximo 45°: a borda inferior e as
  pontas das nervuras. Isso foi conferido nas normais dos três STLs.
- No Cura:
  - **Gerar suporte:** desligado. As aletas já fazem esse papel.
  - **Ativar configurações de ponte:** ligado. Ajuda o teto a sair liso.
  - **Altura da camada:** 0,2 mm, igual ao `SUP_GAP`. Com camada menor, aumente
    `SUP_GAP` para um múltiplo dela, senão a aleta pode colar no teto.
- O `teste-trilhos` tem as mesmas aletas. Imprima‑o primeiro para testar se
  o teto sai liso e se as aletas soltam fácil.

## Montagem

1. Imprima o `teste-anel` e encaixe a carcaça. Ela deve entrar com pressão
   firme, não pode girar solta e tem de sair puxando com os dedos. Com a
   parede mais fina (1,2 mm), confira de novo o aperto. Confira se
   o cabo USB‑C entra até o fim. Ajuste `RIB_INTERFERENCE` em passos de
   0,05 mm.
2. Teste a pulseira nas três fendas de `teste-trilhos`. Ela deve entrar com
   esforço e dar um clique quando os ressaltos caírem nas fendas pretas. Passe
   a altura que funcionou para `CH_INNER_H`.
3. Tire a fita de papel grossa da bateria: o compartimento tem 5,6 mm para a
   célula de 5,0 mm. Deite‑a atravessada, de 3h a 9h, entre as duas fendas.
   Fixe‑a no fundo do berço com fita dupla face fina e isole
   os contatos com Kapton. Passe os fios até o conector traseiro da carcaça. O
   plugue JST fica dentro do compartimento.
4. Desça a carcaça com o USB‑C alinhado à abertura e pressione até ela
   assentar no degrau.
5. Encaixe a ponta da pulseira na fenda pela lateral (3h ou 9h) e deslize
   até ela ficar centrada e os ressaltos travarem nas fendas pretas.

A parede cobre o botão lateral da carcaça, que não é usado nesta placa. Com a bateria embaixo, os botões traseiros BOOT e RESET também
ficam cobertos. Para
gravar o firmware, tire a carcaça do berço ou preencha `BACK_BUTTON_HOLES` com
as posições medidas para abrir furos de acesso no fundo.

Já foram impressos o `teste-anel`, o `teste-trilhos` e uma versão completa
com alças salientes. A versão compacta, com as fendas embaixo, ainda não foi
impressa: a validação dela é só geométrica (malhas fechadas e medidas).

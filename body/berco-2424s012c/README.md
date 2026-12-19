# Berço de pulso para a ESP32‑2424S012C (carcaça preta de fábrica)

O berço envolve a metade de baixo da carcaça preta original da placa, guarda
a bateria embaixo dela e recebe uma pulseira com conector estilo Apple Watch.
A carcaça entra por cima e fica presa por pressão em nervuras verticais. A
metade de cima fica à mostra, e é por ela que se puxa a carcaça para soltar.

Vistas de cima, as laterais saem tangentes ao corpo às 3h e às 9h e descem
em curva até as pontas das alças. Na vista lateral, as alças descem em curva
do topo da parede até a pulseira. A base é arredondada, a borda superior tem
bisel de 45° e a janela do USB‑C tem chanfro externo. Esses detalhes ficam no
bloco **Acabamento** de `berco.py`. O `teste-trilhos` mantém blocos retos,
porque serve só para medir a folga.

![Montado](preview-montado.png)
![Vista de cima](preview-cima.png)
![Lateral](preview-lateral.png)
![Explodido](preview-explodido.png)

## Peças

| Arquivo | Para que serve |
| --- | --- |
| `teste-anel.stl` | Só a faixa da parede, com o USB‑C e as nervuras. Leva cerca de 15 min. Imprima primeiro para validar diâmetro, pressão e posição do USB‑C. |
| `teste-trilhos.stl` | Três trilhos com folga −0,15 / 0 / +0,15 mm, marcados com 1, 2 e 3 pontos. Teste com a sua pulseira. |
| `berco.stl` | Peça final. |

| Medida gerada | Valor |
| --- | --- |
| Largura às 3h e às 9h | 49,0 mm |
| Altura do berço | 12,1 mm (1,0 de fundo + 5,6 de bateria + 5,5 de parede) |
| Altura montado | 17,6 mm: a carcaça sobressai 5,5 mm |
| De ponta a ponta das alças | 56,8 mm |
| Compartimento da bateria | Ø 41,4 × 5,6 mm, aberto sob a carcaça |
| Encaixe da carcaça | 0,20 mm de folga radial e 10 nervuras de Ø 1,2 mm que apertam 0,10 mm |
| Janela do USB‑C | 12,5 mm de largura, aberta até o topo da parede, a partir de 1 mm acima do fundo da carcaça |
| Trilho da pulseira | Boca de 3,7 mm, interior de 5,0 × 3,6 mm, 31 mm de comprimento |

## Medidas

Os valores ficam no topo de `berco.py`.

Medidas da peça real, com paquímetro:

- Carcaça preta (`BODY_D`, `BODY_H`): Ø 45 mm e 11 mm de altura.
- Abertura do USB‑C na carcaça: 11 × 4,5 mm, começando 2 mm acima do fundo.
  A janela do berço é maior para a capa do plugue passar pela parede de 1,8 mm.
  Se o seu cabo tiver capa maior que 12,5 × 6,5 mm, aumente `USB_W`/`USB_H`.
- Espessura da pulseira: entre 3 e 3,5 mm. A boca do trilho (`CH_MOUTH_H`)
  ficou com 3,7 mm.
- Ponta da pulseira (`CONN_LEN`): 31 mm de largura e cerca de 5 mm de
  profundidade. O trilho tem 3,6 mm de interior mais 0,9 mm de lábio, e o
  restante fica para fora da boca.

Ainda estimado:

- O formato da seção do conector e, com ele, o interior do trilho
  (`CH_INNER_H`, `CH_INNER_D`). O perfil segue o formato aproximado do padrão
  Apple Watch e não foi testado com esta pulseira. Com a boca de 3,7 mm, sobram lábios de 0,65 mm para reter
  o conector. O `teste-trilhos` mostra se isso basta.
- A trava do conector deve ficar voltada para o pulso. O furo de Ø 1,8 mm no
  centro de cada alça, por baixo, serve para empurrá‑la com um clipe.

O USB‑C fica às 3h e as alças às 12h e 6h. Se a imagem do Chronvs ficar
girada nessa posição, gire‑a no firmware. O GC9A01 faz isso pelo registrador
de orientação, sem custo de renderização. Ajuste o mapeamento do toque junto.

## Gerar os STLs

```powershell
& 'C:\Program Files\Blender Foundation\Blender 5.2\blender.exe' --background --factory-startup --python-exit-code 1 --python body/berco-2424s012c/berco.py -- --preview
```

O script confere se cada malha é fechada, manifold e de um único sólido.
Com `--preview` ele também renderiza as quatro imagens.

## Impressão

- PETG é preferível: as nervuras cedem um pouco sem trincar. Em PLA, se o
  encaixe ficar duro demais, reduza `RIB_INTERFERENCE` para 0,05.
- Use bico de 0,4 mm, camada de 0,16–0,20 mm, 3–4 perímetros e 25 % de
  preenchimento.
- Imprima o berço com o fundo na mesa.
- Só o lábio de cima da boca de cada trilho precisa de suporte: uma faixa de
  0,9 × 31 mm, 6,2 mm acima da mesa. O resto do modelo tem saliências de no
  máximo 45°: a borda inferior, a ponta das nervuras e o teto do trilho, que
  é em duas águas a 45° e cresce a partir desse lábio. Isso foi conferido nas
  normais dos três STLs.
- No Cura:
  - **Gerar suporte:** ligado.
  - **Posicionamento do suporte:** *Em todo lugar*. Com *Tocando a mesa* não
    sai suporte, porque ele apoia no lábio de baixo do trilho, não na mesa.
  - **Ângulo de saliência do suporte:** 50°, para não gerar suporte em mais
    nada.
  - **Tipo:** *Normal*, com padrão *Linhas* ou *Zigue‑zague*.
  - **Distância Z do suporte:** 0,2 mm, e **interface de suporte**
    desligada, para soltar fácil.
- Para tirar o suporte, use uma pinça pela boca do trilho ou empurre com um
  arame pelas pontas, que são abertas. Depois, passe a pulseira algumas vezes
  para alisar.
- O `teste-trilhos` precisa do mesmo suporte. Assim ele também serve para
  testar a remoção.

## Montagem

1. Imprima o `teste-anel` e encaixe a carcaça. Ela deve entrar com pressão
   firme, não pode girar solta e tem de sair puxando com os dedos. Confira se
   o cabo USB‑C entra até o fim. Ajuste `RIB_INTERFERENCE` em passos de
   0,05 mm.
2. Teste a pulseira nos três trilhos de `teste-trilhos` e copie a folga que
   melhor segurou para as medidas `CH_*`.
3. Tire a fita de papel grossa da bateria: o compartimento tem 5,6 mm para a
   célula de 5,0 mm. Fixe‑a no fundo do berço com fita dupla face fina e isole
   os contatos com Kapton. Passe os fios até o conector traseiro da carcaça. O
   plugue JST fica dentro do compartimento.
4. Desça a carcaça com o USB‑C alinhado à abertura e pressione até ela
   assentar no degrau.
5. Deslize os conectores da pulseira pelas laterais das alças até a trava
   assentar.

O botão lateral da carcaça, que não é usado nesta placa, pode ficar coberto
pela parede. Com a bateria embaixo, os botões traseiros BOOT e RESET também
ficam cobertos. Para
gravar o firmware, tire a carcaça do berço ou preencha `BACK_BUTTON_HOLES` com
as posições medidas para abrir furos de acesso no fundo.

Nenhuma peça foi impressa ainda. A validação até aqui é só geométrica: malhas
fechadas e medidas coerentes com as fotos.

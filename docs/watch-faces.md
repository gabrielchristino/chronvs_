# Mostradores pelo celular

Desde 23/12/2026 o mostrador pode ser trocado pelo Gadgetbridge Chronvs
(**Ajustes do dispositivo → Mostradores**). O relógio guarda um mostrador
de cada vez; sem nenhum, ou com o **Clássico** escolhido, mostra o dial
analógico original ([interface](interface.md#mostrador)).

## Como funciona

- O app manda uma linha
  `GB({"t":"chronvs-face","name":"Digital","bg":"0B1510","els":"..."})`.
  Ela é lida em `c3/phone_sync_protocol.c` e guardada na NVS
  (`chronvs_face`: `name`, `bg`, `els`) por `services/watch_face.c`, na
  tarefa principal. O mostrador redesenha na hora se estiver na tela.
- O relógio não confirma o recebimento. O app marca a escolha como
  pendente e a envia ao escolher ou, com o relógio longe, depois do
  próximo `chronvs-cfg` (logo após o hello). Um relógio sem suporte ignora
  a linha.
- O desenho fica em `apps/watch_app.c`, num único objeto, como o dial
  clássico: nenhum objeto LVGL por elemento. Continua estático em repouso e
  atualiza ao acordar, ao voltar e uma vez por segundo enquanto o dedo
  segura a tela.
- Custo medido no build de 23/12/2026: cerca de 26 KB de flash (as fontes de
  números de 60 e 80 px) e cerca de 2 KB de RAM estática (o mostrador lido e a fila vinda do
  Bluetooth).

## Formato dos elementos

`els` tem até 16 itens separados por `;`, cada um
`tipo,x,y,tamanho,cor[,extra]` (`services/watch_face_spec.h`):

- `x`, `y`: centro do elemento na referência de 412 px (0–412), a mesma de
  `CHRONVS_PX()`.
- `tamanho`: para texto, 1–5 = 14, 20, 28, 60 ou 80 px; para formas, o raio
  (1–206), o comprimento do ponteiro ou o lado do ícone.
- `cor`: `RRGGBB`. `bg` usa o mesmo formato.

| Tipo | Mostra | `extra` |
| --- | --- | --- |
| `time` | `09:41` | — |
| `hour`, `min`, `sec` | `09`, `41`, `07` | — |
| `date` | `23 DEZ` | — |
| `wday` | `QUA` | — |
| `day`, `month`, `year` | `23`, `DEZ`, `2026` | — |
| `temp` | `24°`, ou `--` sem leitura | — |
| `range` | `18° / 29°`; vazio sem leitura | — |
| `wicon` | símbolo do clima (até 44 px nativos); vazio sem leitura | — |
| `alarm` | próximo alarme ou lembrete nas próximas 24 h; vazio sem nenhum | — |
| `unread` | notificações não lidas; vazio com zero | — |
| `text` | texto fixo, até 23 caracteres, sem `,` nem `;` | o texto |
| `ring` | contorno de círculo | espessura (padrão 2) |
| `disk` | círculo cheio | — |
| `ticks` | 12 marcações de hora, mais grossas em 12, 3, 6 e 9 | comprimento (padrão 12) |
| `hands` | ponteiros de hora e minuto juntos, `tamanho` = minuto | cor do ponteiro de segundos (opcional) |
| `hhand`, `mhand`, `shand` | um ponteiro só (hora, minutos ou segundos), com cor, comprimento e centro próprios | espessura (padrão 10, 6 e 2) |
| `photo` | a foto de fundo na tela inteira; `x`, `y` e `tamanho` são ignorados (o app manda `206,206,206`) e a cor a substitui enquanto a foto não chega | id da foto, obrigatório |
| `pbat` | bateria do celular, `82%`; vazio sem leitura (desde v0.5.14) | — |
| `pbatarc` | arco da bateria do celular a partir do topo, no sentido horário, sobre um trilho a 30%; `tamanho` = raio | espessura (padrão 6) |
| `palarm` | próximo alarme do Android, se for nas próximas 24 h, `06:30`; vazio sem nenhum | — |
| `event` | hora de início do próximo evento da agenda do celular nas próximas 24 h, ou do que está acontecendo, `14:30`; vazio sem evento ou se for de dia inteiro | — |
| `etitle` | título desse evento, até 16 caracteres e `...`, com acentos (fonte das Notas, 16 px, qualquer tamanho) | — |

- Números usam algarismos tabulares: cada dígito ocupa a largura do mais
  largo, então "10" tem a largura de "11" e não invade o vizinho. `:`, `-`
  e `°` mantêm a própria largura. A prévia do app faz o mesmo (`tnum`).
- Os tamanhos 4 e 5 (60 e 80 px) só têm números, `:`, `-` e `°`; textos com
  letras nesses tamanhos usam 28 px. As fontes vêm de
  `scripts/generate_face_font.ps1`.
- Ponteiros separados permitem, por exemplo, segundos de outra cor ou um
  submostrador fora do centro. O de segundos só anda enquanto o dedo segura
  a tela, como todo o mostrador.
- Itens inválidos ou de tipos desconhecidos são ignorados, e o resto do
  mostrador continua. Um app mais novo pode criar tipos sem quebrar um
  relógio antigo.
- Os nomes de dia e mês ficam em maiúsculas e sem acento: as fontes
  Montserrat do LVGL não têm acentos.

## Mostradores prontos

O app traz o **Clássico** e quatro mostradores. Os mesmos textos estão em
`ChronvsFace.presets()` no fork e em `tests/ui_render/ui_render.c`, que os
desenha no PC (`face_*.png`) com o código do relógio:

- **Digital**: dia da semana, hora grande, data, clima e não lidas.
- **Analógico**: aro, marcações, ponteiros com segundos, dia e data.
- **Minimal**: hora e minuto empilhados em 80 px e a data.
- **Clima**: símbolo, temperatura grande, mínima e máxima, e a hora.

A prévia do app é desenhada em Android (`ChronvsFaceView`) com dados de
exemplo e a fonte do sistema, então difere um pouco da Montserrat do
relógio.

## Editor no app

Na tela **Mostradores**, o cartão **Novo** cria um mostrador, e segurar um
cartão abre **Editar uma cópia** (prontos) ou **Editar**, **Editar uma
cópia** e **Excluir** (os seus). No editor (`ChronvsFaceEditorActivity`):

- Tocar na prévia seleciona o menor elemento sob o dedo, para que um aro
  não esconda o que está sobre ele. Arrastar move o selecionado, que
  encaixa nas linhas do centro a até 6 px de referência.
- As ações são ícones, com o nome no toque longo: **Adicionar** (os tipos
  acima, até 16 elementos), **Remover**, **Diminuir** e **Aumentar** (1–5
  nos textos, 4 px nas formas), **Cor**, **Detalhe**, **Centralizar na
  horizontal**, **Centralizar na vertical**, **Na frente** (desenhado por
  último) e **Fundo**. Sem elemento selecionado, os que dependem dele
  ficam apagados.
- **Cor** e **Fundo** abrem o mesmo seletor: as paletas **Tempus** (16)
  e **Padrão** (32 cores comuns), **Minhas cores** (as 16 últimas
  aplicadas fora das paletas, em `chronvs_face_colors`), o código
  `#RRGGBB` editável e um seletor visual: um quadrado de saturação (na
  horizontal) e brilho (na vertical) com uma faixa de matiz embaixo,
  tocados ou arrastados. Tocar numa
  cor a seleciona; **Aplicar** a usa. **Copiar código** e **Colar código**
  levam uma cor de um elemento a outro pela área de transferência. O
  relógio mostra 16 bits de cor, então tons muito próximos podem coincidir.
- **Detalhe** muda o texto de `text`, a espessura do aro e dos ponteiros
  separados, o comprimento das marcações ou liga o segundos dos ponteiros
  juntos.
- O texto perde acentos, vírgulas e pontos e vírgulas, e fica em até
  23 bytes, como o relógio guarda.
- **Salvar** guarda nas preferências do dispositivo
  (`chronvs_faces_custom`); **Salvar e enviar** também o envia.

## Foto de fundo

Desde 23/12/2026 o mostrador pode ter uma foto de fundo (pedido do usuário).

- **App:** **Adicionar → Foto de fundo**, ou **Fundo → Foto**, abre a
  galeria. Em **Recortar foto**, a imagem se move com um dedo e se
  aproxima com dois, até 6 vezes, por baixo de um círculo do tamanho da tela;
  o que fica fora dele aparece escurecido, e a foto sempre cobre o quadrado
  do círculo (`ChronvsPhotoCropView`). **Usar** reduz esse quadrado a
  240 × 240 e grava um JPEG baseline de até 24 KiB em `chronvs_face_photos/ID.jpg`
  (`ChronvsFacePhoto`). O id é o CRC32 do JPEG (1 a 2³¹−1). O elemento
  `photo` entra em primeiro lugar, para ser desenhado por baixo. Ele não é
  selecionável na prévia: **Fundo → Remover foto** o tira, e a cor
  escolhida em **Fundo** vale também como substituta da foto.
- **Envio:** ao enviar o mostrador, o app manda antes a foto, com as linhas
  das fotos de notificação e `"t":"chronvs-bg"`
  ([notification-pictures.md](notification-pictures.md)): 24 KiB levam
  alguns segundos.
- **Relógio:** o último slot de 140 KiB da partição `photos` guarda a foto,
  com um cabeçalho depois dos pixels (`CHBG`, id, largura e altura) que a
  mantém depois de reiniciar. Só aceita 240 × 240. Enquanto a nova chega, o
  mostrador continua com a anterior; ao decodificar, a revisão das fotos
  redesenha o mostrador. `chronvs_phone_photo_background(id)` mapeia os
  pixels uma vez, com um mapeamento próprio, separado do das notificações,
  e o `lv_draw_img` desenha direto da flash, sem heap. Sem foto com o id
  do elemento, a tela fica na cor dele.
- O renderizador do PC (`tests/ui_render`) usa um degradê no lugar da foto
  (`face_photo_x.png`).

## Complicações

Desde v0.5.14 os mostradores mostram dados do celular: `pbat` e `pbatarc`
(bateria), `palarm` (próximo alarme do Android) e `event`/`etitle` (próximo
evento da agenda, que o Gadgetbridge já manda ao relógio). Só aparecem com o
celular conectado ao menos uma vez; o mostrador é redesenhado quando a
bateria, o alarme ou a agenda mudam. `alarm` continua sendo o próximo alarme
ou lembrete criado no próprio relógio. No editor do app ficam no fim de
**Adicionar**; a prévia usa 82%, 06:30 e um evento às 14:30.

## Backup

O app exporta um mostrador, ou todos os criados, num arquivo `.json` com a
foto embutida, e importa de volta no mesmo celular ou em outro (detalhes em
`docs/gadgetbridge-fork.md`). O relógio não participa: ele só recebe o
mostrador escolhido.

## Próximos passos

- Nenhum pendente.

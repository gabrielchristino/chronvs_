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

## Próximos passos

- Fundo em imagem guardado na partição das fotos (896 KB), com os
  elementos desenhados por cima.

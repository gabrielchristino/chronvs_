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
| 1 | Medir o heap do LVGL por app: registrar o uso ao abrir cada app e com todos já visitados | Base para o item 2 | Baixo | Pendente |
| 2 | Liberar a tela dos apps pesados ao sair, no C3 (SMS, Notas, Calendário, Clima, Música, Calculadora), recriando ao voltar. Exige que cada app recrie timers e ponteiros sem vazamento | Vários KB de heap do LVGL por app | Médio | Pendente |
| 3 | Separar o teclado, o painel de emojis e o editor em `c3/text_composer.c`, deixando o visualizador só com notificações | Código mais claro, sem mudança visível | Médio | Pendente |
| 4 | Criar um auxiliar comum para o gesto de excluir para a esquerda e usá-lo em notificações e SMS | Menos código repetido | Baixo | Pendente |
| 5 | Criar um construtor comum de rótulo de uma linha em `ui/` e trocar as cópias locais | Menos código repetido | Baixo | Pendente |
| 6 | Usar um único editor de texto para Notas, Lembretes e teclado de resposta | ~2 KB de RAM interna | Médio: o rascunho de um não pode apagar o de outro | Pendente |
| 7 | Gravar o calendário sem a cópia estática | ~1,2 KB | Baixo | Pendente |
| 8 | Separar de `phone_time.c` a fila de comandos, a resposta e o SMS (`c3/phone_outbox.c`) | Código mais claro | Médio | Pendente |
| 9 | Rebaixar para DEBUG os logs de diagnóstico dos testes de 19/12 | Serial mais limpa | Baixo | Pendente |
| 10 | Avaliar se a linha de recepção pode cair de 4 KB para 2 KB, conferindo o tamanho das maiores linhas reais (notificações longas, calendário) | ~2 KB | Alto: linha maior que o buffer é perdida inteira | Pendente, só com medição |
| 11 | Separar em arquivos próprios as partes de `system_ui.c` exclusivas de cada perfil | Código mais claro | Alto: bandejas e gestos validados nos dois perfis | Pendente, por último |

Fora do plano por enquanto: `panel_pixels` em `.dram1` (item 10 do
diagnóstico), porque o ganho é só de flash e de tempo de boot.

## Registro

### 20/12/2026: base da revisão

- Commits anteriores à revisão: `d05baf0` (SMS e heap do LVGL de 84 para
  64 KB), `9942226` (interface girada 90° e contorno da bandeja de apps) e
  `9e23f81` (berço).
- Diagnóstico e plano escritos neste documento. Nenhuma mudança de código
  ainda.

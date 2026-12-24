# Chronvs — instruções para agentes

Estas instruções se aplicam a toda alteração neste repositório. Leia também
[`README.md`](README.md), [`docs/interface.md`](docs/interface.md),
[`docs/apps.md`](docs/apps.md) e
[`docs/esp32-2424s012c.md`](docs/esp32-2424s012c.md) antes de alterar
arquitetura, interface, Bluetooth ou driver de tela.

## Objetivo e plataforma

Chronvs é um relógio pessoal para a ESP32-2424S012C-I:

- ESP32-C3-MINI-1U, 4 MB de flash, **sem PSRAM** (cerca de 320 KB de RAM).
- Display redondo GC9A01 de 240 × 240 por SPI e touch CST816D por I²C.
- Sem RTC dedicado nem leitura de bateria; carga e alimentação pelo IP5306.
- Bluetooth LE (NimBLE) com o Gadgetbridge pelo protocolo Bangle.js.
- ESP-IDF 5.3.1, PlatformIO `espressif32 @ 6.9.0` e LVGL 8.3.11.

O projeto prioriza uma interface fluida, discreta e consistente: fundo verde
escuro, superfícies cinza-esverdeadas, texto claro e amarelo como acento.

Até 21/12/2026 o projeto também tinha um perfil para a Waveshare
ESP32-S3-Touch-LCD-1.46, que quebrou. O código dele está na branch
`arquivo/waveshare-s3`; não o traga de volta ao `develop` sem pedido.

## Arquitetura

```text
src/
├── apps/       telas e estado próprio de cada app
├── c3/         placa, Bluetooth/Gadgetbridge, Ajustes, energia e main.c
├── core/       catálogo e ciclo de vida de apps, editor de texto
├── platform/   teste automático das bandejas (ambiente de diagnóstico)
├── services/   dados compartilhados: alarmes, notas, clima, celular
└── ui/         painel rápido, energia, estilos, widgets e fontes
```

- Todo app é um `chronvs_app_t`, registrado com `CHRONVS_REGISTER_APP`.
  Não mantenha um array central de apps. O catálogo comporta
  `CHRONVS_MAX_APPS` (16); o boot avisa na serial se algum app ficar de fora.
- Apps criam seus objetos LVGL como filhos do `parent` recebido. Hardware e
  rádio são acessados por `services/` ou `c3/`, nunca diretamente no app.
- Use `on_show` e `on_hide` para iniciar/pausar timers ou trabalho visual.
  Apps sem estado visual a preservar liberam a tela ao sair (veja `apps.md`).
- `watch` e `apps` são internos e devem manter `launcher_visible = false`.
- Ícones de app são criados por `create_icon` dentro do contêiner fornecido;
  não adicione assets bitmap sem uma necessidade clara.
- Diferencie os ícones por silhueta e símbolo principal, mantendo a paleta
  comum. Evite repetir caixas e grades para funções distintas; confira a
  legibilidade do conjunto no tamanho real de 44 × 44 px do launcher.
- O editor de texto é único (`Notas_shared_editor`); quem o usa chama
  `Notas_editor_claim()` antes e recarrega o próprio texto se perdeu a posse.

## Navegação e interação

Priorize navegação por gestos nas novas implementações, reduzindo botões usados
apenas para trocar páginas ou períodos. Em sequências, arrastar de baixo para
cima avança e de cima para baixo retorna; arrastar para a direita mantém o
retorno hierárquico. Preserve toques para selecionar conteúdo e executar ações.
Evite duplicar os gestos com setas e não exiba o nome do app no topo quando ele
apenas repetir a identificação do launcher; deixe espaço de respiro. Toda tela
de app mostra a hora no topo (`ui/top_clock.c`); título de página é opcional,
logo abaixo dela, e o conteúdo começa abaixo de 44 px (referência). Considere
conflitos com conteúdo rolável e documente exceções e mapeamentos por app.

Preserve estes contratos, salvo pedido explícito do usuário:

- Mostrador: arrastar da borda superior para baixo abre acessos rápidos;
  arrastar para cima abre a lista de apps; arrastar para o lado abre telas
  rápidas (esquerda: Notificações; direita: Música), que voltam ao mostrador.
- Painel rápido: arrastar para cima fecha, inclusive a partir dos controles,
  consumindo o clique ao reconhecer o gesto. O círculo inferior esquerdo alterna
  `10% → 35% → 50% → 75% → 100%`, desativando ECO. O círculo Conexão alterna
  `ON → 2 min → Tela`. O ECO só se liga pelo celular (pedido de 24/12/2026).
- Lista de apps: tocar abre um item; arrastar para baixo a partir dos 60 px
  superiores volta ao relógio após 120 px de movimento.
- As duas bandejas concluem abertura, fechamento e cancelamento em 220 ms
  com `ease_out`, via `ui/panel_motion.h`. Preserve os limiares próprios dos
  gestos; o launcher distingue rolagem de fechamento. Durante a conclusão,
  novos contatos na bandeja são consumidos até soltar para evitar ativação dupla.
- Todo novo app deve voltar por arraste da esquerda para a direita, como o
  Relogio: mais de 80 px, com deslocamento horizontal maior que o vertical
  absoluto mais 20 px. Na tela inicial, volta ao launcher; em subetapas,
  volta à etapa anterior; em confirmações, cancela. Não use botão Voltar no
  topo. Consuma o contato ao reconhecer o gesto para evitar clique ao soltar.
  Arrastar para a esquerda numa linha de lista a apaga (notificações, SMS).
- O gesto deve funcionar no conteúdo e nos controles; exceções para controles
  que exigem arraste próprio devem ser documentadas. No Notas, toque posiciona
  o cursor, arraste vertical rola e arraste para a direita volta.
- Todo app deve registrar atividade real durante toques e contatos prolongados
  para reiniciar a inatividade. Use `ui/app_input.h` nos novos apps, vinculando
  cada nova subárvore uma única vez. Timers visuais não contam como interação.
- O primeiro toque com a iluminação apagada somente acorda a tela.

Os limites de gesto, layout e paleta estão documentados em
`docs/interface.md`. Atualize esse documento quando alterar comportamento
visível ou parâmetros de interface.

- As medidas de layout são escritas na referência de 412 px e convertidas com
  `CHRONVS_PX()` (`ui/layout.h`). Use essa macro; não escreva pixels nativos.
- Para conjuntos com sete opções circulares que caibam na tela, use sempre
  a disposição hexagonal **2–3–2**, como nos acessos rápidos, preservando a
  identidade visual. Ações complementares, como `Criar` e `Parar`, ficam abaixo.
- Opções e atalhos usam círculos de 70 px; ações textuais (`Criar`, `Excluir`,
  `Parar`, `Iniciar` etc.) usam pílulas de 54 px de altura (na referência).
  Use os estilos compartilhados de `ui/control_style.h` e os construtores de
  `ui/Relogio_widgets.h`; não escolha proporções diferentes para a mesma
  categoria de controle.
- Toda escolha de hora ou número (alarme, lembrete, data e hora, sono) usa o
  seletor único `ui/time_picker.h`: **−**/**+** e uma etapa por valor, com
  arraste vertical entre etapas. Não use arcos nem crie outro seletor.

## Display e desempenho

Parâmetros medidos na placa (veja `docs/esp32-2424s012c.md#fluidez-das-bandejas`).
Não os altere sem um teste isolado no relógio:

- LVGL em 240 × 240 nativos, com `LV_DISP_DEF_REFR_PERIOD = 20` ms e
  `LV_COLOR_16_SWAP = 1`, configurados em `src/c3/lv_conf.h`
  (`LV_KCONFIG_IGNORE`: o sdkconfig não vale para o LVGL).
- Buffer de faixas de 60 linhas (28.800 bytes) em RAM DMA, SPI a 80 MHz e
  envio síncrono: a tarefa espera o fim do DMA, acordada pela interrupção,
  antes de `lv_disp_flush_ready()`.
- A interface fica girada 90° pelo próprio GC9A01 (`swap_xy`); o toque é
  convertido em `read_pointer()`.
- Os gestos visuais devem ser coalescidos a cada 20 ms; não invalide a árvore
  LVGL a cada amostra do touch.
- O mostrador fica estático em repouso e atualiza ao acordar ou voltar.
  Pressionar por 600 ms inicia atualizações uma vez por segundo até soltar
  ou mover mais de 12 px em qualquer eixo; segurar 3 s ou um toque duplo
  apagam a tela (pedido de 23/12/2026). Com a tela apagada, não renderize.

### Memória

- O C3 não tem PSRAM. O heap do LVGL (`LV_MEM_SIZE`, 48 KB) é o maior bloco
  estático; o pico medido é de cerca de 36 KB. A serial registra cada novo
  pico como `LVGL heap peak`.
- Antes de cada janela Bluetooth, o relógio exige 46.000 bytes livres na RAM
  interna e um bloco contíguo de 20.000 bytes; sem isso, adia a janela.
  Antes de acrescentar tarefas, buffers ou caches, confira a RAM interna
  livre e o maior bloco durante uma janela Bluetooth.
- Prefira dados constantes na flash e desenho direto num único objeto a
  dezenas de objetos LVGL (como no teclado da Calculadora e na grade de
  emojis).
- HTTPS não cabe ao lado da interface e do Bluetooth: o Clima vem só do
  Gadgetbridge. Desde 22/12/2026 o firmware não tem Wi-Fi: a hora vem do
  Gadgetbridge a cada conexão.
- Acesse o LVGL somente pela tarefa da interface.
- Em uma regressão, preserve o firmware, capture a serial com etapas e memória,
  e altere uma variável por teste. Build e testes no PC não substituem o
  teste no relógio.

## Privacidade

O repositório é público. Não grave em código, docs, logs ou commits nomes,
números de telefone, tópicos do ntfy ou texto de notificações e SMS. A serial
não registra conteúdo de notificações nem contatos.

## Build e verificação

Antes de entregar mudança de código C, scripts de build ou configuração:

```powershell
& 'C:\Users\gabri\.platformio\penv\Scripts\platformio.exe' run
```

- Execute o build a partir da raiz do repositório. O ambiente padrão é
  `esp32_2424s012c`; os demais (`_panel_test`, `_ble_*`) são de diagnóstico.
- Grave com `pio run -t upload --upload-port COM4` (use a porta que o
  Windows atribuir). A caixa do relógio pode impedir o encaixe do USB-C;
  nesse caso, use o OTA pelo Gadgetbridge Chronvs (`docs/ota.md`), que
  volta sozinho à versão anterior se a nova não reconectar.
- Rode os testes no PC que cobrem o código alterado (`tests/run_*_tests.ps1`).
- Se `firmware.elf` estiver bloqueado, aguarde ou encerre a tarefa de upload/
  monitor que o mantém aberto; não limpe a pasta `.pio` sem necessidade.
- Não inclua `src/chronvs_secrets.h` nem credenciais Wi-Fi em commits.

## Qualidade e documentação

- Use `apply_patch` para alterar arquivos.
- Preserve mudanças não relacionadas do usuário no worktree.
- Para mudanças visuais ou de gesto, registre o comportamento em
  `docs/interface.md`.
- Para mudanças no runtime de apps, atualize `docs/apps.md`.
- Para Bluetooth, Gadgetbridge e hardware, atualize `docs/esp32-2424s012c.md`.
- Mantenha o README como visão geral e links de entrada, sem duplicar detalhes
  extensos dos documentos especializados.
- Ao informar resultado, diga o que mudou, como foi validado e qualquer limite
  que ainda exija teste no dispositivo.

## Commits

Use commits pequenos, em português ou inglês claro, descrevendo o resultado.
Não faça `reset --hard`, checkout destrutivo, limpeza ampla ou exclusão de
artefatos sem autorização explícita. Antes de commit/push, confira
`git status`, revise o diff e confirme que segredos e arquivos gerados ficaram
de fora.

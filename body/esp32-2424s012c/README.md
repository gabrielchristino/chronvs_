# Caixa de pulso para ESP32‑2424S012C

## Revisão v2

A v2 corrige o encaixe digital do módulo estimado. O módulo continua orientado 90° para pôr o USB‑C às 3h. A posição do cabo foi ajustada ao deslocamento do receptáculo, e o recorte do botão de energia passou para perto das 6h conforme a vista traseira convertida para vista frontal. Uma guia aberta por trás dá passagem à ponta da PCB e ao receptáculo durante a montagem. O corpo ganhou 0,8 mm no diâmetro e 1,0 mm na altura para obter folga nessa guia e acima da bateria.

| Medida da v2 | Valor |
| --- | --- |
| Corpo circular | Ø 44,1 mm |
| Comprimento entre as pontas das hastes | 54,4 mm |
| Espessura com fundo | 13,85 mm |
| Diâmetro externo da tampa de pressão | Ø 43,2 mm |
| Vão entre hastes | 20,25 mm para a pulseira de 20 mm |
| Alojamento de cada ponta do pino | Ø 1,25 mm × 1,4 mm de profundidade |
| Janela útil do vidro | Ø 34,6 mm |
| Abertura USB‑C | 12,4 × 5,1 mm |
| Ajuste do colar | 0,20 mm de folga radial e 0,08 mm de interferência nos quatro pontos |

Use `montagem-c3-v2.blend` para inspecionar o relógio montado e `montagem-c3-v2-explodida.png` para ver as peças separadas. No Outliner, alterne **Caixa v2**, **Módulo C3**, **Bateria 302030** e **Gabaritos de acesso**. Os arquivos de impressão são `corpo-v2.stl` e `tampa-v2.stl`. Execute `fit_model.py` no Blender para regenerar os arquivos. O script usa a geometria paramétrica de `case.py`.

```powershell
blender --background --factory-startup --python-exit-code 1 --python body/esp32-2424s012c/fit_model.py
```

## Verificação do encaixe

Os dois STLs são sólidos fechados. A checagem booleana passou com os volumes estimados do módulo, da bateria e dos gabaritos do cabo e do botão. A inserção traseira do vidro, LCD, PCB e receptáculo foi amostrada em 22 posições por peça, a intervalos de 0,5 mm, com tampa e bateria removidas. Os STLs apoiam cada peça separadamente em Z=0 para fatiar.

O desenho da Guition informa o envelope de 38,5 × 37 mm e a área visível de Ø 32,4 mm. O modelo usa Ø 37 mm × 0,9 mm para o vidro e posições estimadas para a placa, os conectores e os botões. [Ficha da Guition](https://www.guition.com/icms/upload/fb081940d6fc11f09850077a33e1404f/FTPData/UEditor/file/2026121/1768961091229/ESP32-2424S012%20Specifications-EN.pdf) · [Foto da placa desmontada](https://circuitdigest.com/review/inside-the-esp32-2424s012c-development-board-teardown#pcb-top-layer-analysis)

Confirme na unidade física o diâmetro e a espessura do vidro, a distância da frente do vidro ao componente traseiro mais alto, a posição do USB‑C e do botão, o acesso com a pulseira instalada e a passagem dos fios da bateria.

## Encaixe e montagem

1. Imprima o corpo e a tampa em escala de 100%, em milímetros. Para a prova de encaixe, use PETG, bico de 0,4 mm, camada de 0,20 mm e quatro perímetros. Os STLs já apoiam as faces traseiras no plano de impressão. No corpo, inspecione no fatiador a borda interna do vidro e a parte superior da abertura USB‑C para decidir onde usar suporte local.
2. Passe a placa e a tela pelo fundo. A borda do vidro deve assentar sem pressão sobre a área ativa. Use tiras finas isolantes na borda rígida e calços onde houver folga no perímetro da placa. Confira se o cabo USB‑C de uso real entra até o fim e se o interruptor pode ser acionado. Os botões BOOT e RESET ficam acessíveis removendo a tampa nesta versão.
3. Teste o fechamento com a caixa vazia. Pressione uniformemente na borda e use uma palheta plástica no rebaixo lateral para abrir. Se a tampa ficar apertada ou solta, ajuste `COLLAR_INTERFERENCE` em passos de 0,05 mm e reimprima a tampa. A folga radial fora dos quatro pontos é ajustada por `COLLAR_CLEARANCE`.
4. Fixe a bateria dentro do colar da tampa com fita fina própria para montagem eletrônica. Confira que a célula e os fios cabem no espaço e que a tampa assenta sem pressionar a bateria. A reserva de 3,6 mm pressupõe uma célula de 3 mm e cobre apenas o encaixe mecânico.
5. Encaixe os pinos da pulseira e confira se as duas pontas de cada pino assentaram nos furos. Teste a retenção da tampa e da pulseira fora do pulso.

A placa fica girada 90° para pôr o USB‑C às 3h. Alinhe a rotação do display e do toque no firmware usado no relógio.

# Caixa compacta para a ESP32‑2424S012C

Primeira versão, **ainda não impressa**. Parte do conjunto de tela e bateria
fina girada 90°, com 10 mm de altura medidos pelo usuário, e usa a pulseira de
20 mm do Amazfit GTS 4 Mini, com pinos de engate rápido.

![Montada](preview-montada.png)
![Lateral](preview-lateral.png)
![Fundo](preview-fundo.png)
![Explodida](preview-explodida.png)

| Medida | Valor |
| --- | --- |
| Corpo | Ø 44,2 × 11,1 mm |
| Ponta a ponta das alças | 47,4 mm |
| Altura, de baixo para cima | 0,8 de fundo + 0,3 de folga + 10,0 do conjunto, com o vidro rente ao aro |
| Vidro | Ø 42 mm num degrau de 1 mm, com 0,25 mm de folga por lado e aro de 0,84 mm |
| Espaço sob a placa | 5,3 mm, num furo livre de Ø 39,8 mm |
| Fundo | Chanfro de 2,2 mm a 45°, para a caixa parecer mais fina |
| Alças | Vão de 20,4 mm; pino a 22,0 mm do centro e 2 mm da mesa; furos cegos de Ø 1,25 × 1,4 mm |

A ponta da pulseira entra num recorte da parede, com teto a 45° para imprimir
sem suporte. Por dentro, um reforço plano às 12h e às 6h, até 4,4 mm da mesa,
mantém 0,84 mm de parede atrás dela. Na primeira versão, com o pino a 23,6 mm,
as alças mediam 51,2 mm, grandes para o pulso do usuário. Recuar mais o pino
esbarraria no corpo do interruptor, às 6h.

As janelas do USB‑C (às 3h) e do interruptor (perto das 6h) copiam as medidas
aprovadas no [berço](../berco-2424s012c/README.md).

A pulseira de encaixe estilo Apple Watch não cabe nesta altura: a fenda e a
folga sobre ela pedem 8,6 mm sob a placa, e a caixa voltaria a cerca de
13,6 mm.

O usuário aprovou este desenho (`caixa-compacta.stl`) e pediu para mantê-lo.

## Variante passante, para pulseira de tecido de 25 mm

`caixa-passante.stl`, também não impressa. A pulseira passa por baixo da caixa
e sobe por um rasgo de cada lado, por cima de uma barra fixa. Não usa pinos.

![Passante montada](preview-passante-montada.png)
![Passante por baixo](preview-passante-fundo.png)
![Passante de lado](preview-passante-lateral.png)

| Medida | Valor |
| --- | --- |
| Corpo | Ø 44,2 × 11,1 mm, igual ao da outra |
| Ponta a ponta das barras | 46,5 mm, sem contar o tecido por fora |
| Rasgo | 25,8 mm de largura e 1,8 mm livres em volta da barra (`BAND_SLOT`): tecido de até cerca de 1,6 mm |
| Barra | 2,6 × 2,2 mm, com topo arredondado, impressa direto na mesa |
| Parede atrás do rasgo | 0,84 mm no ponto mais fino |

O tecido fica entre a caixa e o pulso e soma a espessura dele à altura. Uma
pulseira costurada em anel, sem ponta livre, não entra nesses rasgos fechados.
A posição da barra vem de `ROOF_K`, que livra o corpo do interruptor às 6h.

## Suposições a conferir

- Os 10 mm incluem o vidro. Se não incluírem, mude `STACK` para 11,0.
- A bateria cabe deitada no furo de Ø 39,8 mm, sem ficar sob o USB‑C. A das
  imagens (3 × 20 × 30 mm) é ilustrativa.
- A ponta da pulseira tem até 3,5 mm de espessura (`STRAP_END_R`). Os 20 mm de
  largura vêm de lojas e análises, não de medida na peça.
- O vidro tem 1,0 mm de espessura, valor nunca medido diretamente.

## Gerar

```powershell
& 'C:\Program Files\Blender Foundation\Blender 5.2\blender.exe' --background --factory-startup --python-exit-code 1 --python body/compacta-2424s012c/compacta.py -- --preview
```

Com `-- --passante --preview`, gera só a variante passante e as imagens dela.

O script confere se a malha é fechada e de um único sólido, e se a placa, o
vidro, o USB‑C, o interruptor (posição estimada por foto), a bateria ilustrativa e a pulseira não invadem a caixa,
inclusive na descida da placa. Ele não confere fios nem os outros
componentes do verso. As funções de geometria vêm de `berco.py`.

## Impressão e montagem

1. Imprima em PETG com o fundo na mesa e linhas de 0,42 mm. As alças já
   apoiam na mesa. Confira no fatiador as pontes sobre as duas janelas.
2. Teste a placa e a pulseira antes de colar o vidro. Nada deve pressionar a
   bateria: se o vidro não assentar no degrau, aumente `STACK_CLEAR`.
3. Isole os fios, desça o conjunto por cima com o USB‑C na janela e cole a
   borda do vidro no degrau.

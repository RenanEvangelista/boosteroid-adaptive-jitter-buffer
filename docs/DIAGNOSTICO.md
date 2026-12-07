# Diagnóstico: por que o Boosteroid "trava" a 120 fps

Registro da investigação que originou este projeto. Os números são de **um** PC e de algumas sessões de Overwatch em dezembro de 2026. Outros PCs, servidores e versões do app podem dar resultados diferentes.

**Ambiente**
- Notebook Lenovo IdeaPad 3 15ALC6 (Ryzen 5000U, Radeon Vega integrada).
- Monitor LG UltraGear+ 1440p pela HDMI, em 120 Hz ou 144 Hz.
- Rede cabeada; servidor do Boosteroid em São Paulo com ~4–6 ms de ping.
- App do Boosteroid 1.11.32 (Beta), codec H.264, 1440p a 120 fps.

## 1. O que **não** é o problema

| Hipótese | Como foi verificado | Resultado |
|---|---|---|
| Rede | Log do app (`bstr_client.log`): perda de pacotes de áudio, jitter e pedidos de keyframe | Perda ~0,005% em 45 min, 1 keyframe, jitter de áudio ≤ ~5 ms. **Ok** |
| Decodificação | Benchmark do próprio app no log | H.264 a ~224 fps em 80 Mb/s com Media Foundation. **Folga** |
| PC e monitor | GeForce Now na mesma máquina, com PresentMon | 8,26–8,41 ms entre frames, 0,03% fora do ritmo. **Ok** |
| VSync, FreeSync, limite de FPS no jogo | Testes com PresentMon | Nenhum resolve sozinho |
| App de Windows | Boosteroid pelo Chrome | Mesmo defeito, em outra forma (~4 frames repetidos/s com o VSync do navegador) |

## 2. Onde está o problema

### 2.1 Chegada dos frames (pktmon + WinDivert)
Os pacotes de vídeo têm um cabeçalho legível, em little-endian:

```
[0..1] seq. do pacote   [2..3] id do frame   [4..5] índice no frame
[6..7] pacotes de dados [8..9] total (dados + FEC)   [10..11] tamanho útil (só nos de dados)
```

Com o id do frame, dá para medir quando cada frame chega:
- O servidor envia **120,15 frames/s** em média, de forma estável.
- Cada frame chega numa rajada de ~45 pacotes (~2 ms).
- O momento em que o frame fica completo varia de **6,2 a 10,5 ms** entre frames consecutivos (ideal: 8,32). Cerca de **12,7%** dos frames ficam a mais de 2 ms do ritmo.
- Em relação a um relógio ideal, 98% dos frames chegam entre **−1,7 e +2,5 ms**. A variação é pequena e tem limite, por isso um buffer curto resolve.

### 2.2 Exibição (PresentMon)
O app mostra cada frame assim que ele fica pronto. Com o VSync desligado (o padrão), os 6–10 ms de variação da chegada aparecem iguais na tela: **8,6%** de frames fora do ritmo.

### 2.3 Modos de exibição do app (log)
- **VSync desligado:** `RHI: "Direct3D11 (rendercontrol)"`, que apresenta **uma imagem por frame de vídeo**.
- **VSync ligado:** troca para o modo em que o Qt redesenha **na taxa do monitor**. Em 144 Hz isso gera 120 frames num grid de 144 (repetições constantes).
- **`-rendercontrol`** força o primeiro modo mesmo com VSync ligado. Opção encontrada no próprio executável: *"Always present the scene through the RenderControl driver"*.
- **`QT_D3D_MAX_FRAME_LATENCY=1`** reduz a fila de exibição do Qt de 2 para 1 frame: o tempo até a tela cai de ~16 para ~8 ms com VSync em 120 Hz.

## 3. O que foi tentado

| Tentativa | Resultado |
|---|---|
| RTSS, limite de FPS em front edge / back edge (120–122,3) | Não melhora (11–22% fora do ritmo) e soma 8–12 ms. O limitador só atrasa frames adiantados e depois "recupera" os atrasados. |
| Limite de 200 fps no jogo (servidor) | Sem diferença mensurável na chegada dos frames |
| Pacer v1: buffer até o **último** pacote | Ciclo vicioso: o app pedia reenvio, o buffer subia até o teto de 20 ms |
| Pacer v2: pacotes **FEC** não reconhecidos | FEC chegava antes dos dados: milhares de erros `RS Decoder !_marks` e pedidos de keyframe |
| **Pacer v3**: frame "montável" com `nd` pacotes, FEC incluído, deslocamento uniforme preservando o espaçamento | Log limpo, 97–100% dos frames no ritmo |
| v3 + VSync desligado em 120 Hz | 8,7%: a chegada fica regular, mas a variação interna do app aparece |
| **v3 + VSync em 120 Hz + `-rendercontrol` + fila de 1 frame** | **0,11% fora do ritmo, ~8 ms até a tela, ~68 ms de input lag** |
| v3 + FreeSync (144 Hz) + VSync desligado | ~56 ms de input lag, mas 8,9% fora do ritmo |
| Pacer de apresentação (hook do `Present`), em simulação | Descartado: as chamadas ao `Present` já estavam regulares; a variação restante vem depois, na GPU integrada |

## 4. Por que a GPU integrada importa

Com FreeSync, o monitor mostra cada frame na hora em que a GPU termina. No PC de teste, cada frame em 1440p ocupava **6–10 ms** da Vega integrada, com só 8,33 ms disponíveis. Os frames que demoram mais aparecem tarde.

O VSync em 120 Hz encaixa tudo no próximo ciclo fixo e esconde essa variação. Por isso, nesse hardware, a configuração mais fluida é **120 Hz + VSync**, e não VRR.

## 5. Input lag (AMD FLM, movimento do mouse até a imagem mudar)

| | Média | Faixa |
|---|---|---|
| GeForce Now | ~57 ms | 56–58 |
| Boosteroid sem ajustes | ~60 ms | 56–65 |
| Boosteroid + pacer + VSync 120 Hz (fila de 2 frames) | alto | fila de ~16 ms |
| **Boosteroid + pacer + VSync 120 Hz + fila de 1** | **~68 ms** | 60–73 |
| Boosteroid + pacer + FreeSync + VSync desligado | ~56 ms | 47–63 |

Com ~30 ms de ping, o GeForce Now tem menos input lag que o Boosteroid com ~4 ms. A diferença de ~30 ms está no processamento do servidor: renderização com NVIDIA Reflex, captura e codificação.

## 6. O que só o Boosteroid pode corrigir

1. **Um buffer de suavização dentro do app**, sincronizado com o monitor, como o GeForce Now faz. Eliminaria a necessidade do pacer externo e parte do atraso.
2. **Envio dos frames do servidor em ritmo regular** (hoje ±2,5 ms).
3. **Jogo sincronizado com a captura no servidor** (o Overwatch oscila entre 119 e 120 fps) e redução da latência de renderização, por exemplo com o AMD Anti-Lag 2.

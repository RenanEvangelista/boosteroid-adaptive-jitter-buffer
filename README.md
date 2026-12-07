# Boosteroid Adaptive Jitter Buffer (Boosteroid Pacer)

Ferramentas para deixar o **Boosteroid** (jogo na nuvem) **tão fluido quanto o GeForce Now** no Windows, e para **medir** se funcionou.

Se o contador do Boosteroid mostra **120 fps cravados**, mas a imagem dá **pequenos trancos** (como se o frame pacing estivesse irregular), este projeto é para você.

> **Experimental, não oficial e sem relação com a Boosteroid.** Foi desenvolvido e medido em **um** PC (notebook Ryzen 5000U com Radeon integrada, monitor 1440p, cabo de rede). Use por sua conta e risco e confira os termos de uso do serviço antes.

*English summary at the end.*

---

## O problema, em números

Medido com o [PresentMon](https://github.com/GameTechDev/PresentMon) (intervalo entre frames **mostrados na tela**, a 120 fps o ideal é 8,33 ms) e com o [AMD Frame Latency Meter](https://gpuopen.com/flm/) (input lag do movimento do mouse até a imagem mudar):

| | Frames fora do ritmo (> 2 ms) | Intervalo entre frames (p5–p95) | Input lag |
|---|---|---|---|
| GeForce Now (referência) | 0,03% | 8,26–8,41 ms | ~57 ms |
| **Boosteroid sem ajustes** | **8,6%** | 6,6–10,3 ms | ~60 ms |
| **Boosteroid com este projeto** | **0,11%** | 8,28–8,39 ms | ~68 ms |

O tranco vem de duas coisas somadas:
1. **Os frames chegam pela rede fora do ritmo**: o servidor envia 120 frames/s, mas cada um chega até ~2,5 ms adiantado ou atrasado. Medido com rede cabeada, perda zero e ~5 ms de ping.
2. **O app do Boosteroid não compensa**: mostra cada frame no instante em que fica pronto, sem um buffer de suavização. O GeForce Now faz essa suavização dentro do próprio app.

Detalhes da investigação em [`docs/DIAGNOSTICO.md`](docs/DIAGNOSTICO.md).

## O que tem aqui

| Arquivo | O que faz |
|---|---|
| `BoosteroidPacer/pacer.exe` | **Jitter buffer** para o vídeo do Boosteroid: intercepta os pacotes UDP de vídeo (com o [WinDivert](https://github.com/basil00/WinDivert)), segura cada frame alguns ms e entrega tudo ao app num ritmo constante, mantendo o espaçamento original dos pacotes. O atraso se ajusta sozinho (tipicamente 3–6 ms). |
| `0 - Abrir Boosteroid (modo rendercontrol).bat` | Abre o Boosteroid no modo de exibição em que cada frame de vídeo vira uma imagem na tela, e com a fila de exibição reduzida de 2 para 1 frame (menos atraso com VSync). |
| `1 … 4 - Pacer ….bat` | Atalhos do pacer: adaptativo (recomendado), só medir, buffer fixo de 5 ms ou de 3 ms. Pedem administrador sozinhos. |
| `ferramentas/medir_presentmon.bat` + `analisar_presentmon.ps1` | Grava 60 s com o PresentMon e mostra o resumo: frames fora do ritmo, frames repetidos e atraso até a tela. |
| `ferramentas/verificar_log_boosteroid.bat` | Acompanha o log do próprio Boosteroid ao vivo: fps, picos de atraso, VSync, keyframes, erros de montagem de frame. |
| `ferramentas/exportar_edid.bat` | Mostra se o seu monitor anuncia FreeSync pela conexão atual e a faixa de VRR. |
| `ferramentas/mouse_hz.exe` | Mede a taxa de atualização (Hz) do seu mouse. |

## Instalação

1. Baixe este repositório (**Code → Download ZIP**) e extraia a pasta **`BoosteroidPacer`** em qualquer lugar, por exemplo na sua pasta de Documentos.
2. Baixe o **WinDivert 2.2.x** em [github.com/basil00/WinDivert/releases](https://github.com/basil00/WinDivert/releases) (arquivo `WinDivert-2.2.2-A.zip`). Copie **`x64/WinDivert.dll`** e **`x64/WinDivert64.sys`** para dentro da pasta `BoosteroidPacer`.
   - Alguns antivírus estranham o WinDivert, porque é um driver que intercepta pacotes. Se ele for para a quarentena, o pacer avisa.
3. (Placas AMD) Use o **driver mais recente do site da AMD**. O driver da fabricante do notebook pode vir desatualizado: no PC de teste, era por isso que o FreeSync não funcionava.

## Configuração recomendada (a mais fluida)

**Uma vez:**
- Monitor em **120 Hz** (Windows → Configurações → Sistema → Tela → Configurações avançadas).
- No Boosteroid: **VSync ligado** e **tela cheia**.
- No jogo (ele roda no servidor): **V-Sync desligado**.
- AMD Adrenalin, perfil do Boosteroid: **Radeon Anti-Lag desligado** e "Aguardar atualização vertical" em *Desativado, a menos que o aplicativo especifique*.
- Sem limitador de FPS (RTSS etc.) no `Boosteroid.exe`: nos testes, o RTSS **piorou** o ritmo e somou 8–12 ms.

**Toda vez que for jogar:**
1. Feche o Boosteroid por completo, inclusive o ícone na bandeja.
2. Abra pelo **`0 - Abrir Boosteroid (modo rendercontrol).bat`**.
3. Rode o **`1 - Pacer adaptativo (recomendado).bat`**. Ele deve mostrar "Stream de video encontrado" e, depois, linhas com "no ritmo 97–100%".
4. Jogue. No fim, **Ctrl+C** na janela do pacer, que devolve o tráfego ao normal.

O resultado no PC de teste foi 0,11% de frames fora do ritmo (GeForce Now: 0,03%), sem tearing, com ~68 ms de input lag (GeForce Now: ~57 ms).

### Alternativa: menos atraso, menos fluidez (precisa de FreeSync funcionando)
Monitor em **144 Hz** + **FreeSync** + **VSync do Boosteroid desligado** + pacer: ~56 ms de input lag sem tearing, mas com ~9% de frames fora do ritmo. Em placas de vídeo integradas no limite, a variação do tempo de renderização aparece na tela.
**Sem FreeSync funcionando**, essa configuração causa **muito tearing**: confira com o contador de FPS do monitor, que deve ficar perto de 120 e não fixo em 144.

## Como saber se melhorou

- **PresentMon:** coloque o `PresentMon-<versão>-x64.exe` (do [repositório da Intel](https://github.com/GameTechDev/PresentMon/releases)) na pasta `ferramentas` e rode o `medir_presentmon.bat` com o jogo aberto. Compare com e sem o pacer.
- **Input lag:** o [AMD Frame Latency Meter (FLM)](https://gpuopen.com/flm/) mede do movimento do mouse até a imagem mudar e funciona com jogo na nuvem.
- **Log do Boosteroid:** `verificar_log_boosteroid.bat`. Se aparecerem muitos "erros de montagem de frame" ou "keyframe pedido" com o pacer ligado, feche o pacer e abra uma issue.

## Como o pacer funciona

- **Encontra o fluxo de vídeo:** identifica o fluxo UDP de vídeo pelo cabeçalho observado nos pacotes: id do frame, índice do pacote, pacotes de dados e total com FEC.
- **Aprende o ritmo do servidor:** estima por regressão o horário ideal de cada frame (~120,15 fps).
- **Calcula a reserva:** mede quanto cada frame chega atrasado em relação a esse ritmo, até ficar **montável** (dados suficientes, contando a correção FEC), e usa o percentil 98 + 0,3 ms como reserva. O teto é 12 ms, e a reserva sobe na hora e desce devagar.
- **Desloca o frame inteiro:** cada frame retido é solto como um bloco, com o mesmo espaçamento entre pacotes que tinha ao chegar, só que no horário regular. A ordem dos pacotes é sempre preservada.
- **Sai do caminho quando o stream some:** sem pacotes por 1 s ou com salto de id, ele zera e reaprende. Ao fechar, tudo que estava retido é liberado.

Na simulação com uma captura real, os frames fora do ritmo na chegada caíram de 12,1% para 0,5%, com ~3–4 ms de atraso médio (`src/pacer/sim.c`).

**Limitações:**
- Se o Boosteroid mudar o formato dos pacotes, o pacer pode não reconhecer o stream e só deixa tudo passar.
- O pacer só regulariza a **chegada**. A fluidez final na tela depende do VSync em 120 Hz, que absorve a variação de decodificação e renderização do próprio app.
- Testado com IPv4 e um único fluxo de vídeo.

## Perguntas frequentes

**Ping baixo no Boosteroid e alto no GeForce Now, mas o GeForce Now tem menos input lag?**
O ping é só a rede. No teste, o GeForce Now tinha ~30 ms de ping e ~57 ms totais; o Boosteroid, ~4 ms de ping e ~60 ms totais. A diferença está no processamento do servidor (renderização, NVIDIA Reflex, captura e codificação).

**FreeSync resolve?** Sozinho, não. O monitor acompanha o ritmo irregular que chega. O app do Boosteroid também só aproveita o VRR com o VSync dele desligado.

**Mouse importa?** Um pouco. A 125 Hz cada movimento espera ~4 ms; a 1000 Hz, ~0,5 ms. Use `ferramentas/mouse_hz.exe` para ver o seu.

## Compilar

Sem Visual Studio. De Linux, macOS ou WSL, com `clang`, `lld` e `llvm-dlltool`:

```sh
sh build/build.sh
```

Os executáveis não usam a CRT: o código é C puro e chama só APIs do Windows (`kernel32`, `user32`, `winmm`) e o `WinDivert.dll`, que é carregado em tempo de execução.

## Licença e créditos

- Código deste repositório: [MIT](LICENSE).
- [WinDivert](https://github.com/basil00/WinDivert), por basil00. **Não é distribuído aqui**; baixe do repositório oficial (LGPLv3/GPLv2).
- [PresentMon](https://github.com/GameTechDev/PresentMon) (Intel) e [FLM](https://gpuopen.com/flm/) (AMD) para as medições.
- "Boosteroid" e "GeForce Now" são marcas dos seus donos. Este projeto não é afiliado a nenhum deles.

---

## English summary

Boosteroid's Windows client shows a steady "120 fps" while the picture micro-stutters. Measurements show video frames arrive with ±2.5 ms jitter and the client presents them as soon as they are decoded, with no smoothing buffer. `pacer.exe` is an experimental **network-level jitter buffer** (built on WinDivert): it recognises the video packets, learns the server's frame cadence, and re-releases each frame on a steady grid (adaptive 3–6 ms delay), preserving packet order and spacing. Combined with Boosteroid's own VSync at a fixed 120 Hz and the `-rendercontrol` launch flag with `QT_D3D_MAX_FRAME_LATENCY=1`, display-interval irregularity dropped from 8.6% to 0.11% of frames (GeForce Now: 0.03%), at ~68 ms vs ~60 ms input lag. Use at your own risk; not affiliated with Boosteroid.

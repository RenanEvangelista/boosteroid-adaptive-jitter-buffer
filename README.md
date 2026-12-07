# Boosteroid Adaptive Jitter Buffer (Boosteroid Pacer)

Tools to make **Boosteroid** cloud gaming **as smooth as GeForce Now** on Windows, and to **measure** whether it worked.

If Boosteroid's overlay shows a **rock-solid 120 fps** but the picture still has **subtle micro-stutters** (as if frame pacing were uneven), this project is for you.

> **Experimental, unofficial, and not affiliated with Boosteroid.** Developed and measured on **one** PC (Ryzen 5000U laptop with integrated Radeon graphics, 1440p monitor, wired network). Use at your own risk and check the service's terms of use first.

---

## The problem, in numbers

Measured with [PresentMon](https://github.com/GameTechDev/PresentMon) (interval between frames **shown on screen**; at 120 fps the ideal is 8.33 ms) and [AMD Frame Latency Meter](https://gpuopen.com/flm/) (input lag from mouse movement to the picture changing):

| | Frames off-cadence (> 2 ms) | Frame interval (p5–p95) | Input lag |
|---|---|---|---|
| GeForce Now (reference) | 0.03% | 8.26–8.41 ms | ~57 ms |
| **Boosteroid, stock** | **8.6%** | 6.6–10.3 ms | ~60 ms |
| **Boosteroid with this project** | **0.11%** | 8.28–8.39 ms | ~68 ms |

The stutter comes from two things combined:
1. **Frames arrive off-cadence.** The server sends 120 frames/s, but each frame arrives up to ~2.5 ms early or late. This was measured on a wired network with zero loss and ~5 ms ping.
2. **The Boosteroid app doesn't compensate.** It shows each frame the moment it is ready, with no smoothing buffer. GeForce Now does that smoothing inside its own app.

The full investigation is in [`docs/DIAGNOSIS.md`](docs/DIAGNOSIS.md).

## What's included

| File | What it does |
|---|---|
| `BoosteroidPacer/pacer.exe` | **Jitter buffer** for Boosteroid's video. It intercepts the video UDP packets (via [WinDivert](https://github.com/basil00/WinDivert)), holds each frame for a few ms and hands everything to the app at a steady cadence, keeping the packets' original spacing. The delay adapts on its own (typically 3–6 ms). |
| `0 - Launch Boosteroid (rendercontrol mode).bat` | Launches Boosteroid in the presentation mode where each video frame becomes exactly one image on screen. It also shrinks the presentation queue from 2 frames to 1, which lowers latency with VSync on. |
| `1 … 4 - Pacer ….bat` | Pacer shortcuts: adaptive (recommended), measure only, fixed 5 ms buffer, fixed 3 ms buffer. They request administrator rights on their own. |
| `tools/measure_presentmon.bat` + `analyze_presentmon.ps1` | Records 60 s with PresentMon and prints a summary: frames off-cadence, repeated frames and present-to-screen delay. |
| `tools/watch_boosteroid_log.bat` | Follows Boosteroid's own log live: fps, delay peaks, VSync, keyframe requests and frame reassembly errors. |
| `tools/export_edid.bat` | Shows whether your monitor advertises FreeSync over the current connection, and its VRR range. |
| `tools/mouse_hz.exe` | Measures your mouse polling rate (Hz). |

## Installation

1. Download this repository (**Code → Download ZIP**) and extract the **`BoosteroidPacer`** folder anywhere, for example your Documents folder.
2. Download **WinDivert 2.2.x** from [github.com/basil00/WinDivert/releases](https://github.com/basil00/WinDivert/releases) (`WinDivert-2.2.2-A.zip`). Copy **`x64/WinDivert.dll`** and **`x64/WinDivert64.sys`** into the `BoosteroidPacer` folder.
   - Some antivirus software flags WinDivert, because it is a packet-interception driver. If it gets quarantined, the pacer tells you.
3. If you have AMD graphics, install the **latest driver from AMD's website**. The laptop manufacturer's driver may be outdated: on the test PC, that was why FreeSync did not work.

## Recommended setup (smoothest)

**Once:**
- **Monitor at 120 Hz:** Windows → Settings → System → Display → Advanced display.
- **Boosteroid:** **VSync on** and **fullscreen**.
- **In-game** (the game runs on the server): **V-Sync off**.
- **AMD Adrenalin, Boosteroid profile:** **Radeon Anti-Lag off**, and "Wait for Vertical Refresh" set to *Off, unless application specifies*.
- **No FPS limiter** (RTSS etc.) on `Boosteroid.exe`. In testing, RTSS made pacing **worse** and added 8–12 ms.

**Every time you play:**
1. Fully close Boosteroid, including its tray icon.
2. Launch it with **`0 - Launch Boosteroid (rendercontrol mode).bat`**.
3. Run **`1 - Pacer adaptive (recommended).bat`**. It should print "Video stream found", then lines showing "on time 97–100%".
4. Play. When you're done, press **Ctrl+C** in the pacer window to return traffic to normal.

Result on the test PC: 0.11% of frames off-cadence (GeForce Now: 0.03%), no tearing, ~68 ms of input lag (GeForce Now: ~57 ms).

### Alternative: less latency, less smoothness (requires working FreeSync)
Monitor at **144 Hz** + **FreeSync** + **Boosteroid VSync off** + pacer: ~56 ms of input lag and no tearing, but ~9% of frames off-cadence. When an integrated GPU runs near its limit, its render-time variation shows up on screen.
**Without working FreeSync**, this setup causes **heavy tearing**. Check with your monitor's FPS counter: it should hover near 120, not stay fixed at 144.

## How to tell whether it helped

- **PresentMon:** put `PresentMon-<version>-x64.exe` (from [Intel's repository](https://github.com/GameTechDev/PresentMon/releases)) in the `tools` folder and run `measure_presentmon.bat` while playing. Compare with and without the pacer.
- **Input lag:** [AMD Frame Latency Meter (FLM)](https://gpuopen.com/flm/) measures from mouse movement to the picture changing, and works with cloud gaming.
- **Boosteroid log:** run `watch_boosteroid_log.bat`. If you see many "frame reassembly errors" or "keyframe requested" with the pacer on, close the pacer and open an issue.

## How the pacer works

- **Finds the video flow:** it identifies the video UDP flow by the observed packet header: frame id, packet index, data packets, and total packets including FEC.
- **Learns the server cadence:** it estimates each frame's ideal time by regression (~120.15 fps).
- **Sizes the buffer:** it measures how late each frame arrives relative to that cadence until it becomes **decodable** (enough packets, counting FEC). The buffer is the 98th percentile + 0.3 ms, capped at 12 ms. It rises immediately and decreases slowly.
- **Shifts whole frames:** each held frame is released as a block, with the same inter-packet spacing it had on arrival, but at the regular time. Packet order is always preserved.
- **Gets out of the way:** if the stream disappears for 1 s or the frame id jumps, it resets and re-learns. On exit, everything held is released.

Simulated on a real capture, frames that are more than 2 ms off-cadence on arrival dropped from 12.1% to 2.5%, with ~4 ms of average added delay (`src/pacer/sim.c`).

**Limitations:**
- If Boosteroid changes its packet format, the pacer may not recognise the stream. In that case it simply lets everything through.
- The pacer only regularises **arrival**. The final smoothness on screen relies on VSync at 120 Hz, which absorbs the app's own decode/render variation.
- Tested with IPv4 and a single video flow.

### Command-line options
`pacer.exe [measure] [fixed=<µs>] [margin=<µs>]`, for example `pacer.exe fixed=3000`. The Portuguese aliases `medir`, `fixo=` and `margem=` also work.

## FAQ

**Boosteroid has a low ping and GeForce Now a high one, yet GeForce Now has less input lag?**
Ping is only the network. In testing, GeForce Now had ~30 ms ping and ~57 ms total; Boosteroid had ~4 ms ping and ~60 ms total. The difference is server-side processing: rendering, NVIDIA Reflex, capture and encoding.

**Does FreeSync fix it?** Not on its own. The monitor just follows the irregular cadence it receives. Boosteroid's app also only benefits from VRR with its own VSync off.

**Does the mouse matter?** A little. At 125 Hz each movement waits ~4 ms; at 1000 Hz, ~0.5 ms. Use `tools/mouse_hz.exe` to check yours.

## Building

No Visual Studio needed. From Linux, macOS or WSL with `clang`, `lld` and `llvm-dlltool`:

```sh
sh build/build.sh
```

The executables do not use a C runtime: the code is plain C calling only Windows APIs (`kernel32`, `user32`, `winmm`) and `WinDivert.dll`, which is loaded at runtime.

## License and credits

- Code in this repository: [MIT](LICENSE).
- [WinDivert](https://github.com/basil00/WinDivert) by basil00 is **not redistributed here**; download it from the official repository (LGPLv3/GPLv2).
- [PresentMon](https://github.com/GameTechDev/PresentMon) (Intel) and [FLM](https://gpuopen.com/flm/) (AMD) were used for measurements.
- "Boosteroid" and "GeForce Now" are trademarks of their respective owners. This project is not affiliated with either.

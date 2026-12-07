# Diagnosis: why Boosteroid stutters at 120 fps

This is a record of the investigation behind this project. All numbers come from **one** PC and a few Overwatch sessions in December 2026. Other PCs, servers and app versions may behave differently.

**Environment**
- Lenovo IdeaPad 3 15ALC6 laptop (Ryzen 5000U, integrated Radeon Vega).
- LG UltraGear+ 1440p monitor over HDMI, at 120 Hz or 144 Hz.
- Wired network; Boosteroid server in São Paulo with ~4–6 ms ping.
- Boosteroid app 1.11.32 (Beta), H.264 codec, 1440p at 120 fps.

## 1. What is **not** the problem

| Hypothesis | How it was checked | Result |
|---|---|---|
| Network | The app's own log (`bstr_client.log`): audio packet loss, jitter, keyframe requests | ~0.005% loss over 45 min, 1 keyframe, audio jitter ≤ ~5 ms. **Fine** |
| Decoding | The app's built-in decoder benchmark, in the log | H.264 at ~224 fps at 80 Mb/s with Media Foundation. **Plenty of headroom** |
| PC and monitor | GeForce Now on the same machine, measured with PresentMon | 8.26–8.41 ms between frames, 0.03% off-cadence. **Fine** |
| VSync, FreeSync, in-game FPS cap | PresentMon tests | None of them fixes it on its own |
| The Windows app itself | Boosteroid in Chrome | Same defect in a different form (~4 repeated frames/s under the browser's VSync) |

## 2. Where the problem is

### 2.1 Frame arrival (pktmon + WinDivert)
Video packets carry a readable header, little-endian:

```
[0..1] packet seq      [2..3] frame id          [4..5] index within frame
[6..7] data packets    [8..9] total (data+FEC)  [10..11] payload size (data packets only)
```

The frame id makes it possible to time each frame's arrival:
- The server sends **120.15 frames/s** on average, steadily.
- Each frame arrives as a burst of ~45 packets (~2 ms).
- The moment a frame becomes complete varies between **6.2 and 10.5 ms** between consecutive frames (ideal: 8.32). About **12.7%** of frames are more than 2 ms off-cadence.
- Against an ideal clock, 98% of frames arrive between **−1.7 and +2.5 ms**. The jitter is small and bounded, so a short buffer is enough to absorb it.

### 2.2 Presentation (PresentMon)
The app presents each frame as soon as it is ready. With VSync off (the default), the 6–10 ms arrival variation shows up unchanged on screen: **8.6%** of frames off-cadence.

### 2.3 The app's presentation modes (log)
- **VSync off:** `RHI: "Direct3D11 (rendercontrol)"` presents **one image per video frame**.
- **VSync on:** the app switches to a mode where Qt redraws **at the monitor's refresh rate**. At 144 Hz this means 120 frames on a 144 Hz grid, with constant repeats.
- **`-rendercontrol`** forces the first mode even with VSync on. The option was found in the executable itself: *"Always present the scene through the RenderControl driver"*.
- **`QT_D3D_MAX_FRAME_LATENCY=1`** shrinks Qt's presentation queue from 2 frames to 1, cutting present-to-screen time from ~16 to ~8 ms with VSync at 120 Hz.

## 3. What was tried

| Attempt | Result |
|---|---|
| RTSS FPS limiter, front edge / back edge (120–122.3) | No improvement (11–22% off-cadence) and +8–12 ms. The limiter only delays early frames, then lets the next one "catch up" after a late one. |
| 200 fps in-game cap (on the server) | No measurable difference in frame arrival |
| Pacer v1: buffer until the **last** packet | Feedback loop: the app requested retransmits and the buffer climbed to its 20 ms cap |
| Pacer v2: **FEC** packets not recognised | FEC arrived ahead of data: thousands of `RS Decoder !_marks` errors and keyframe requests |
| **Pacer v3**: a frame counts as "decodable" with `nd` packets, FEC included; uniform shift preserving packet spacing | Clean log, 97–100% of frames on time |
| v3 + VSync off at 120 Hz | 8.7%: arrival becomes regular, but the app's internal variation shows |
| **v3 + VSync at 120 Hz + `-rendercontrol` + 1-frame queue** | **0.11% off-cadence, ~8 ms present-to-screen, ~68 ms input lag** |
| v3 + FreeSync (144 Hz) + VSync off | ~56 ms input lag, but 8.9% off-cadence |
| Presentation pacer (hooking `Present`), in simulation | Dropped: the `Present` calls were already regular; the remaining variation happens later, on the integrated GPU |

## 4. Why the integrated GPU matters

With FreeSync, the monitor shows each frame the moment the GPU finishes it. On the test PC, each 1440p frame took **6–10 ms** of the integrated Vega GPU's time, with only 8.33 ms available. The slower frames appear late.

VSync at 120 Hz snaps everything to the next fixed refresh and hides that variation. That's why, on this hardware, the smoothest setup is **120 Hz + VSync**, not VRR.

## 5. Input lag (AMD FLM, mouse movement to picture change)

| | Mean | Range |
|---|---|---|
| GeForce Now | ~57 ms | 56–58 |
| Boosteroid, stock | ~60 ms | 56–65 |
| Boosteroid + pacer + VSync 120 Hz (2-frame queue) | high | ~16 ms queue |
| **Boosteroid + pacer + VSync 120 Hz + 1-frame queue** | **~68 ms** | 60–73 |
| Boosteroid + pacer + FreeSync + VSync off | ~56 ms | 47–63 |

With ~30 ms of ping, GeForce Now still has less input lag than Boosteroid with ~4 ms. The ~30 ms gap is server-side processing: rendering with NVIDIA Reflex, capture and encoding.

## 6. What only Boosteroid can fix

1. **A smoothing buffer inside the app**, synced to the display, like GeForce Now has. This would make the external pacer unnecessary and remove part of its added delay.
2. **Server-side frame sending at a regular cadence** (currently ±2.5 ms).
3. **Syncing the game to the capture on the server** (Overwatch oscillates between 119 and 120 fps) and reducing render latency, for example with AMD Anti-Lag 2.

# EmbWorkbench

A standalone, multipurpose **Qt Creator–style** embedded systems development workbench built with **Qt 6.10.3** (`Qt6::Charts`), **C++20**, **Eigen 3.4**, and **CMake**.

## Key Capabilities

1. **Unified Monitor (Serial / TCP / UDP, Network Finder & Multi-Chart `Qt6::Charts`)**:
   - Threaded `QSerialPort` (up to 2+ Mbps), TCP Client & multi-client TCP Server, UDP Unicast/Broadcast, and **Network Finder** (mDNS/DNS-SD discovery, UDP broadcast beacons, bounded async LAN port scanner with one-click connect).
   - **Multi-Chart Array** (up to 4 charts in Grid `2×2` or Horizontal `1×2`–`1×4`) built on **Qt 6.10.3 `Qt6::Charts`** with configurable Anti-Aliasing, OpenGL acceleration, and Target FPS in Settings.
   - Per-chart **HUD** with Channel/Source selector, custom line colors, Legend toggle, **Threshold line & live breach detection**, **Peak detection markers**, dynamic signal transforms (Moving Avg, EMA Lowpass, DC Remove, dy/dt, Envelope, Quick FFT), live Min/Max/Vpp/RMS/Mean stats, **static CSV/data file loading**, Rolling Strip Chart & Triggered Oscilloscope modes, Math channels, and PNG/CSV export.
2. **MQTT 3.1.1 Client**: Dependency-free Qt6 client with TLS, authentication, hierarchical live Topic Tree, formatted JSON/UTF-8 payload inspector, auto-bridge to DataBus/Charts, and command publisher.
3. **FIR & IIR Filter Lab (`libembdsp` + Eigen 3.4)**: Windowed-Sinc/Kaiser FIR and Butterworth/Chebyshev I/RBJ Notch & Peaking IIR SOS designer; **Eigen companion-matrix eigenvalue solver** for exact FIR & IIR Z-plane Pole-Zero plots; `QChart` Magnitude/Phase/Group Delay/Impulse/Step plots; `Float32`/`Q15`/`Q31` quantization analysis; **CMSIS-DSP** C header exporter; live MCU coefficient push; and synchronized **Raw vs. Hardware Filtered** residual viewer.
4. **DFSDM Audio, Directional Source Mapping (DoA), Intensity Heatmap & Noise Cancellation**: Live `QChart` FFT spectrum + high-speed `QImage` Thermal Waterfall Spectrogram, 360° **SRP-PHAT / GCC-PHAT** Polar DoA Radar, real-time **2D Audio Intensity Heat Map**, STM32 DFSDM/MEMS hardware controls with 24-bit overflow calculator, hybrid Hardware/Software Noise Cancellation (**Eigen RLS Adaptive**, NLMS, Spectral Subtraction, Wiener, Voice Bandpass), and multi-channel WAV export.
5. **Node-RED–Style Visual Flow Editor**: Searchable grouped palette (**Common**, **Network & I/O**, **Function & Logic**, **Parser & Data**, **Math & Matrix (Eigen)**, **Signal Processing (DSP)**), SVG icon toolbar, resizable & deletable node cards, Bézier wiring, and live **`QJSEngine` JavaScript**, **Eigen Matrix**, and **DSP** nodes (`.flow.json`).
6. **Qt Designer–Style Custom Dashboard Builder & Independent Threaded Runtime**: Grid & snap-to-grid canvas, corner/edge resize handles, Source & Destination `DataBus`/Transport bindings, Radial Gauges, Glowing LEDs, Numeric LCDs, `QChart` MiniPlots, Sliders, and Buttons (`.dashboard.json`). Launching **Run** opens an **independent top-level Runtime Window** driven by a dedicated worker `QThread` (also invocable via `--run-dashboard <file.dashboard.json>`).
7. **Unified Settings Dialog**: Theme switching (Flat Dark / Flat Light), Chart Anti-Aliasing, OpenGL acceleration, Target FPS, and Dashboard Grid/Snapping preferences persisted via `QSettings`.
8. **Logs & Offline Replay + Firmware SDK**: Live multi-channel CSV/JSONL session recorder, offline replayer, `.embproj.json` workspaces, and single-header C99/C11 [`firmware_sdk/emb_ctrl_proto.h`](firmware_sdk/emb_ctrl_proto.h).

## Building (Qt 6.10.3 + CMake + C++20)

```bash
# Configure & build (adjust CMAKE_PREFIX_PATH in CMakePresets.json for your Qt 6.10.3 install)
cmake --preset linux-qt6103-debug
cmake --build --preset debug

# Run all unit tests (Core, DSP/Eigen, MQTT & Node Flow)
ctest --test-dir build/debug --output-on-failure

# Launch (optional --demo starts the built-in 200 Hz telemetry simulator)
./build/debug/EmbWorkbench --demo

# Launch a standalone dashboard runtime window directly
./build/debug/EmbWorkbench --demo --run-dashboard panel.dashboard.json
```

## Shortcuts
- `Ctrl+1` .. `Ctrl+7`: Switch Mode Bar tabs
- `Ctrl+,`: Open Settings Dialog
- `Ctrl+B`: Toggle Navigation Sidebar
- `Ctrl+J`: Toggle Bottom Terminal / Output Pane
- `Ctrl+S` / `Ctrl+O`: Save / Open `.embproj.json` Workspace Project

## Credits
- **Md. Nur A Shams** — [nurashams313@gmail.com](mailto:nurashams313@gmail.com)

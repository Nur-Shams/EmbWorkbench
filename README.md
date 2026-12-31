# EmbWorkbench

A standalone, multipurpose **Qt Creator–style** embedded systems development workbench built with **Qt 6.10.3**, **C++20**, **Eigen 3.4**, and **CMake**.

## Key Capabilities

1. **Unified Monitor (Serial / TCP / UDP, Network Finder & Universal Charts)**:
   - Threaded `QSerialPort` (up to 2+ Mbps), TCP Client & multi-client TCP Server, UDP Unicast/Broadcast, and **Network Finder** (mDNS/DNS-SD discovery, UDP broadcast beacons, bounded async LAN port scanner with one-click connect).
   - High-FPS min-max decimated `QCustomPlot` oscilloscope & plotter bundled in the same mode tab, consuming *all* active interfaces via the unified `DataBus` (`serial://`, `tcp://`, `udp://`, `mqtt://`, `dfsdm://`, `flow://`, `sim://`), with Rolling Strip Chart, Triggered Oscilloscope, X-Y Phase mode, A/B `Δt`/`Hz` cursors, live Math channels, and PNG/CSV export.
2. **MQTT 3.1.1 Client**: Dependency-free Qt6 client with TLS, authentication, hierarchical live Topic Tree, formatted JSON/UTF-8 payload inspector, auto-bridge to DataBus/Charts, and command publisher.
3. **FIR & IIR Filter Lab (`libembdsp` + Eigen 3.4)**: Windowed-Sinc/Kaiser FIR and Butterworth/Chebyshev I/RBJ Notch & Peaking IIR SOS designer; **Eigen companion-matrix eigenvalue solver** for exact FIR & IIR Z-plane Pole-Zero plots; Magnitude/Phase/Group Delay/Impulse/Step plots; `Float32`/`Q15`/`Q31` quantization analysis; **CMSIS-DSP** C header exporter; live MCU coefficient push; and synchronized **Raw vs. Hardware Filtered** residual viewer.
4. **DFSDM Audio, Directional Source Mapping (DoA) & Noise Cancellation**: Live FFT spectrum + Thermal Waterfall Spectrogram, 360° **SRP-PHAT / GCC-PHAT** Polar DoA Radar with configurable MEMS mic array geometries, STM32 DFSDM/MEMS hardware controls with real-time 24-bit overflow calculator, hybrid Hardware/Software Noise Cancellation (**Eigen RLS Adaptive**, NLMS, Spectral Subtraction, Wiener, Voice Bandpass), and multi-channel WAV export.
5. **Node-RED–Style Visual Flow Editor**: Interactive node canvas with Bézier wiring, DataBus/Transport/MQTT nodes, DSP/Threshold blocks, and live **`QJSEngine` JavaScript function nodes** (`.flow.json`).
6. **LabVIEW–Style Custom Dashboard Builder**: Switchable Edit/Run front panel with Radial Gauges, Glowing LEDs, Numeric LCDs, Live Waveform tiles, Control Sliders, and Command Buttons bound bidirectionally to DataBus channels and MCU transports (`.dashboard.json`).
7. **Logs & Offline Replay + Project Workspaces**: Live multi-channel CSV/JSONL session recorder, offline replayer back into `DataBus`, and unified `.embproj.json` workspace save/load.
8. **Firmware SDK**: Single-header C99/C11 [`firmware_sdk/emb_ctrl_proto.h`](firmware_sdk/emb_ctrl_proto.h) for STM32 / ESP32 binary CRC16 framing and live remote control.

## Building (Qt 6.10.3 + CMake + C++20)

```bash
# Configure & build (adjust CMAKE_PREFIX_PATH in CMakePresets.json for your Qt 6.10.3 install)
cmake --preset linux-qt6103-debug
cmake --build --preset debug

# Run all unit tests (Core, DSP/Eigen, MQTT & Node Flow)
ctest --test-dir build/debug --output-on-failure

# Launch (optional --demo starts the built-in 200 Hz telemetry simulator)
./build/debug/EmbWorkbench --demo
```

## Shortcuts
- `Ctrl+1` .. `Ctrl+7`: Switch Mode Bar tabs
- `Ctrl+B`: Toggle Navigation Sidebar
- `Ctrl+J`: Toggle Bottom Terminal / Output Pane
- `Ctrl+S` / `Ctrl+O`: Save / Open `.embproj.json` Workspace Project

## Credits
- **Md. Nur A Shams** — [nurashams313@gmail.com](mailto:nurashams313@gmail.com)

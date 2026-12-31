# EmbWorkbench (Evolution of QtSerialMonitor)

A multipurpose, VS Code–style embedded development workbench built with **Qt 6.10.3**, **C++20**, and **CMake**.

## Key Capabilities

1. **Serial / TCP / UDP & Network Finder**: Threaded `QSerialPort` (up to 2+ Mbps), TCP Client & multi-client TCP Server, UDP Unicast/Broadcast, plus **Network Finder** (mDNS/DNS-SD discovery, UDP broadcast beacons, async LAN subnet port scanner with one-click connect).
2. **Universal Multi-Interface Charts**: High-FPS min-max decimated `QCustomPlot` across *all* active interfaces via a unified `DataBus` (`serial://`, `tcp://`, `udp://`, `mqtt://`, `dfsdm://`, `flow://`, `sim://`), with Rolling Strip Chart, Triggered Oscilloscope, X-Y Phase mode, A/B Δt/Hz cursors, live Math channels, and PNG/CSV export.
3. **MQTT 3.1.1 Client**: Portable dependency-free Qt6 client with TLS, authentication, hierarchical live Topic Tree, formatted JSON/UTF-8 payload inspector, one-click DataBus/Chart bridging, and command publisher.
4. **FIR & IIR Filter Lab**: Pure C++20 `libembdsp` designer (Windowed-Sinc/Kaiser FIR; Butterworth/Chebyshev I/RBJ Notch & Peaking IIR SOS), Magnitude/Phase/Group Delay/Impulse/Step & Z-Plane Pole-Zero plots, `Float32`/`Q15`/`Q31` quantization analysis, **CMSIS-DSP** C header export, live MCU coefficient push, and synchronized **Raw vs. Hardware Filtered** residual viewer.
5. **DFSDM Audio, Directional Source Mapping (DoA) & Noise Cancellation**: Live FFT spectrum + Thermal Waterfall Spectrogram, 360° **SRP-PHAT / GCC-PHAT** Polar DoA Radar with configurable MEMS mic array geometries, STM32 DFSDM/MEMS hardware controls with real-time 24-bit overflow calculator, hybrid Hardware/Software Noise Cancellation (NLMS, Spectral Subtraction, Wiener, Voice Bandpass), and multi-channel WAV export.
6. **Node-RED–Style Visual Flow Editor**: Interactive node canvas with Bézier wiring, DataBus/Transport/MQTT nodes, DSP/Threshold blocks, and live **`QJSEngine` JavaScript function nodes** (`.flow.json`).
7. **LabVIEW–Style Custom Dashboard Builder**: Switchable Edit/Run mode front panel with Radial Gauges, Glowing LEDs, Numeric LCDs, Live Waveform tiles, Control Sliders, and Command Buttons bound bidirectionally to DataBus channels and MCU transports (`.dashboard.json`).
8. **Logs & Offline Replay + Project Workspaces**: Live multi-channel CSV/JSONL session recorder, offline replayer back into `DataBus`, and unified `.embproj.json` workspace save/load.
9. **Firmware SDK**: Single-header C99/C11 [`firmware_sdk/emb_ctrl_proto.h`](firmware_sdk/emb_ctrl_proto.h) for STM32 / ESP32 binary CRC16 framing and remote control.

## Building (Qt 6.10.3 + CMake + C++20)

```bash
# Configure & build (adjust CMAKE_PREFIX_PATH in CMakePresets.json for your Qt 6.10.3 install)
cmake --preset linux-qt6103-debug
cmake --build --preset debug

# Run all unit tests (Core, DSP, MQTT & Node Flow)
ctest --test-dir build/debug --output-on-failure

# Launch (optional --demo starts the built-in 200 Hz signal simulator)
./build/debug/EmbWorkbench --demo
```

## Shortcuts
- `Ctrl+1` .. `Ctrl+8`: Switch Activity Bar modules
- `Ctrl+B`: Toggle Primary Side Bar
- `Ctrl+J`: Toggle Bottom Terminal / Hex / Output Panel
- `Ctrl+S` / `Ctrl+O`: Save / Open `.embproj.json` Workspace Project

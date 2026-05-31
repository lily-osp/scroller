# Scroller-Pro

Bluetooth Low Energy (BLE) HID scrolling peripheral utilizing the ESP32-C3 microcontroller and a rotary encoder.

## Overview
Scroller-Pro implements a standalone BLE HID Mouse profile to provide precise, tactile scrolling control. It features a pulse-multiplier velocity engine with configurable precision ratios, compatible with any host supporting BLE HID without requiring specialized drivers.

## Hardware Specifications
- **Microcontroller:** ESP32-C3 Super Mini
- **Sensor:** Incremental Rotary Encoder (EC11)
- **Clock Frequency:** 80 MHz (Optimized for thermal management and power efficiency)

### Pin Mapping
| Component | Pin (GPIO) | Mode |
| :--- | :--- | :--- |
| Encoder CLK | 2 | Input (Pull-up, Interrupt) |
| Encoder DT | 3 | Input (Pull-up) |
| Encoder SW | 4 | Input (Pull-up, Interrupt) |
| Onboard LED | 8 | Output (Active Low) |

## Technical Implementation

### Pulse-Multiplier Engine
The firmware utilizes a high-resolution sub-step model (20 steps per line) with a configurable multiplier:
- **High-Precision Gearing (B:1):** 1 physical encoder click generates 10 sub-steps. It requires exactly 2 physical clicks to trigger 1 line of scroll on the host system.
- **Standard Gearing (B:2):** 1 physical click generates 20 sub-steps, resulting in a 1:1 rotation-to-line ratio.
- **Velocity Acceleration:** Rapid rotation applies a dynamic bonus (up to 3.5x), allowing for high-speed navigation without sacrificing low-speed precision.
- **Smoothing:** A high-frequency (200Hz) loop manages sub-step "bleeding" to the host, ensuring fluid movement.

### Operating Modes
Modes are toggled via the encoder switch. The onboard LED indicates the active mode through blink frequency:
1. **Vertical Scroll (Mode 0):** Standard Y-axis wheel reports. (1000ms blink)
2. **Horizontal Scroll (Mode 1):** X-axis pan reports. (300ms blink)
3. **Resolution (Mode 2):** Adjusts the `pulseMultiplier` (B) on a 1-50 scale. (100ms blink)

### BLE HID Configuration
- **Stack:** NimBLE-Arduino 2.5.0
- **Security:** Bonding enabled; MITM protection and Secure Connections configured for OS compatibility.
- **Latency:** High-priority connection parameters (6ms - 12ms interval) requested upon connection.

## Setup & Deployment

### Build Requirements
- PlatformIO Core
- Toolchain: espressif32 @ 7.0.1+

### Installation
1. Initialize the transmitter environment:
   ```bash
   cd transmiter
   ```
2. Compile and flash the firmware:
   ```bash
   pio run --target upload --upload-port [PORT]
   ```

### Host Pairing
1. Power the device. The LED remains OFF until a connection is established.
2. Search for **Scroller-Pro** in the host's Bluetooth manager.
3. Establish a bond. The device will automatically reconnect on subsequent power cycles.

## License
MIT License - Copyright (c) 2026 Azzar.

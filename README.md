# Scroller-Pro

Bluetooth Low Energy (BLE) HID scrolling peripheral utilizing the ESP32-C3 microcontroller and a rotary encoder.

## Overview
Scroller-Pro implements a standalone BLE HID Mouse profile to provide precise, tactile scrolling control. It features a "Premium Engine" with dynamic acceleration and kinetic momentum, designed for maximum battery efficiency and zero-jitter precision.

## Hardware Specifications
- **Microcontroller:** ESP32-C3 Super Mini
- **Sensor:** Incremental Rotary Encoder (EC11)
- **Clock Frequency:** 80 MHz (Capped for maximum battery efficiency while maintaining BLE stability)

### Pin Mapping
| Component | Pin (GPIO) | Mode |
| :--- | :--- | :--- |
| Encoder CLK | 2 | Input (Pull-up, Interrupt) |
| Encoder DT | 3 | Input (Pull-up, Interrupt) |
| Encoder SW | 4 | Input (Pull-up, Interrupt) |
| Onboard LED | 8 | Output (Active Low) |

## Technical Implementation

### The Premium Engine
The firmware utilizes a high-resolution sub-step model (20 steps per line) featuring:
- **Zero-Jitter State-Machine:** A robust Quadrature Decoder with strict path-tracking instantly resets on invalid transitions, making electrical noise and reverse mechanical bounce mathematically impossible.
- **Dynamic EMA Acceleration:** Slow rotations guarantee exact 1:1 precision. Fast rotations seamlessly scale the multiplier up to 5x using an Exponential Moving Average filter for organic acceleration.
- **Kinetic Momentum:** High-velocity flicks store 20% of their energy as momentum, allowing the scroll to gracefully decay and glide after physical rotation stops.
- **Proportional Delivery:** Instead of bottlenecking at 1 line per loop, the engine dynamically bundles up to 5 scroll lines per BLE packet during fast flicks, eliminating latency while letting the host OS handle graphical smoothness.

### Operating Modes
Modes are toggled cleanly via a single click of the encoder switch. A "Stealth LED" flashes briefly only during mode changes to conserve battery.
1. **Vertical Scroll (Mode 0):** Standard Y-axis wheel reports. (2 rapid flashes)
2. **Horizontal Scroll (Mode 1):** X-axis pan reports. (1 slow flash)

### Power & Battery Optimizations
Designed to run for weeks on a standard 500mAh LiPo battery:
- **CPU & Radio:** Locked at 80MHz (minimum for BLE). TX Power set to `P18` for rock-solid stability.
- **Tiered Advertising:** Advertises aggressively (20ms) for 30 seconds after disconnect for instant pairing, then drops to a low-power mode (1000ms).
- **Deep Sleep:** Enters deep sleep after 5 minutes of inactivity. Wakes instantly via hardware interrupts (Encoder Rotation or Button Press).
- **NVS Bonding:** Secure keys are explicitly stored in non-volatile memory to guarantee instant auto-reconnection after deep sleep cold-boots.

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
1. Power the device. The LED will flash briefly upon boot.
2. Search for **Scroller-Pro** in the host's Bluetooth manager.
3. Establish a bond. The device will automatically reconnect on subsequent power cycles and deep sleep wake-ups.

## License
MIT License - Copyright (c) 2026 Azzar.

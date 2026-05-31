# Scroller-C3

Bluetooth Low Energy (BLE) HID scrolling device built with ESP32-C3 and a rotary encoder. 

## Overview
This project transforms an ESP32-C3 Super Mini into a dedicated scrolling peripheral. By leveraging the BLE HID protocol, it acts as a native mouse device, allowing for precise, tactile scroll control on any Bluetooth-enabled host without additional software.

## Hardware Requirements
- **Microcontroller:** ESP32-C3 (Super Mini or similar).
- **Sensor:** Incremental Rotary Encoder (EC11 or compatible).
- **Wiring:**
  - Encoder Phase A -> GPIO 4
  - Encoder Phase B -> GPIO 5
  - Encoder Switch (Button) -> GPIO 2
  - Encoder GND -> GND

## Technical Architecture
- **Protocol:** BLE HID (Human Interface Device).
- **Interrupts:** 
  - Hardware-level CHANGE interrupts on Phase A for low-latency rotation tracking.
  - FALLING edge interrupt on GPIO 2 for mode switching.
- **Operating Modes (Toggled via Button):**
  1. **Vertical Scroll:** Standard mouse wheel behavior.
  2. **Horizontal Scroll:** Pan behavior (tilt-wheel equivalent).
  3. **Resolution:** Adjusts scroll sensitivity (1x to 10x multiplier).
- **Debouncing:** 
  - Software state tracking for rotation.
  - 50ms software debounce + release-wait logic for the mode switch.

## Setup & Installation

### Build Environment
The project uses PlatformIO. Ensure you have the [PlatformIO Core](https://platformio.org/install) installed.

### Compilation
1. Navigate to the project directory:
   ```bash
   cd transmiter
   ```
2. Build and upload to the target:
   ```bash
   pio run --target upload
   ```

### Pairing
1. Power the device.
2. Open Bluetooth settings on your host computer.
3. Locate and pair with **Scroller-C3**.

## Project Structure
- `transmiter/src/main.cpp`: Main application logic and BLE HID stack.
- `transmiter/platformio.ini`: Dependency management and build flags.

## License
MIT License - Copyright (c) 2026 Azzar.

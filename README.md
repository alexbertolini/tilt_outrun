# Tilt Out Run - Valassina edition

A pseudo-3D arcade road racer for the **Waveshare ESP32-S3-LCD-1.28** (round 240×240 GC9A01 IPS display + QMI8658 6-axis IMU).

Hold the board like a steering wheel and drive a moss-green **1980s Fiat Panda 4x4 Sisley** (complete with black roof rack) down an endless rendition of the Valassina highway—dodging traffic, smoking the tyres through fast bends, and racing the clock from checkpoint to checkpoint.

## Features

- **Steering-wheel IMU controls** — Complementary sensor fusion blends the QMI8658 gyroscope and accelerometer for smooth, drift-free roll steering even when holding the board flat at full throttle, with automatic gyro bias tracking, shake rejection, and automatic gyro axis-sign detection.
- **Classic pseudo-3D road engine** — Curved, hilly road segments projected near-to-far into a 240×240 RGB565 software framebuffer with distance fog, parallax clouds, and a seamless mirrored snow-capped mountain panorama.
- **Dynamic stages & road geometry** — Three rotating palettes (**Beach**, **Meadow**, and **Sunset**) that smoothly cross-fade at each checkpoint. The 4-lane road narrows to 3 lanes ahead of every checkpoint gate and widens again afterward.
- **Arcade physics & visual polish** — Centrifugal drift on curves, off-road grass slowdown with dust particles, dynamic tyre smoke when cornering hard at speed, forgiving side scrapes vs. solid traffic/scenery hits, and brake-light / leaning player sprites.
- **Stage retry & persistent high score** — Running out of time lets you retry the **current stage** rather than restarting from Stage 1, and your best score is saved to ESP32 NVS flash (`Preferences`).
- **Clean hardware/engine separation** — Both the game engine (`outrun_engine.h`) and IMU filter (`tilt_input.h`) are hardware-independent headers.

## Hardware Requirements

- **Board:** Waveshare **ESP32-S3-LCD-1.28** (non-touch version)
  - **Display:** 1.28" round 240×240 IPS LCD (`GC9A01` over SPI)
  - **IMU:** `QMI8658` 6-axis accelerometer + gyroscope (I²C, auto-detected at `0x6B` or `0x6A`)
  - **Button:** On-board `BOOT` button (`GPIO 0`)

### Pin Mapping

| Interface | Signal | GPIO |
|---|---|---|
| LCD (SPI) | SCK | 10 |
| LCD (SPI) | MOSI | 11 |
| LCD (SPI) | CS | 9 |
| LCD (SPI) | DC | 8 |
| LCD (SPI) | RST | 12 |
| LCD (SPI) | Backlight (`BL`) | 40 |
| IMU (I²C) | SDA | 6 |
| IMU (I²C) | SCL | 7 |
| Input | `BOOT` button | 0 |

## Controls

Hold the board like a steering wheel with the screen facing you:

| Action | Gesture / Input | Tuning Range |
|---|---|---|
| **Steer Left / Right** | Roll board counter-clockwise / clockwise | 2.5° dead zone, 35° full lock |
| **Accelerate** | Tilt top edge away from you (toward flat) | Starts at 50°, full throttle ≤ 10° |
| **Coast** | Hold between throttle and brake angles | 50° – 62° |
| **Brake** | Raise top edge toward vertical | Starts at 62°, full brake at 88° |
| **Centre Steering Wheel** | Short-press `BOOT` during gameplay | Also auto-centres at the end of the 3-2-1 countdown |
| **Retry Current Stage** | Short-press `BOOT` on Game Over | Restarts current stage with score restored to stage start |
| **Recalibrate Level** | Hold `BOOT` for ~1.5 s | Hold board flat and still, screen up |

## Gameplay & Scoring

- **Checkpoints:** Reach each gate before the timer expires to earn `+1000` points and a time extension (starts at 75 s on Stage 1; subsequent checkpoints add `max(24, 46 - 3 * stage)` seconds) while transitioning into the next biome.
- **Overtaking:** Cleanly passing traffic awards `+50` points per vehicle, alongside continuous distance-based scoring.
- **Hazards:** Driving onto the grass slows you down and kicks up dust; colliding with roadside scenery (palms, buildings, billboards, bushes, rocks) triggers a 1.5 s crash recovery.

## Building & Flashing (Arduino IDE)

1. Install the **ESP32** board package (Espressif) in Arduino IDE.
2. Install **GFX Library for Arduino** (`Arduino_GFX_Library` by *moononournation*) via the Library Manager.
   - `Wire` and `Preferences` are included with the ESP32 core.
3. Open `tilt_outrun.ino` (all `.h` files must be in the same `tilt_outrun/` sketch folder).
4. Configure **Tools** settings:
   - **Board:** `ESP32S3 Dev Module`
   - **USB CDC On Boot:** `Disabled`
   - **Flash Size:** `16MB`
   - **PSRAM:** Optional (the 115 KB RGB565 framebuffer allocates in internal RAM first and falls back to PSRAM if needed)
5. Upload the sketch. On boot, keep the board flat and still (screen up) during the **Hold level** prompt (~1.5 s calibration).

### Serial Debug Output

Connect a serial monitor at **115200 baud** to view live telemetry logged every 2 seconds:

```text
fps 45.2  roll -3.4 deg  tilt 22.1 deg  steer -0.02  thr 0.70  brk 0.00  gyro sign +1
```

## Project Structure

| File | Description |
|---|---|
| `tilt_outrun.ino` | Hardware setup, GC9A01 display & QMI8658 I²C driver, level calibration, NVS high-score storage, boot logo, main loop, and serial telemetry |
| `outrun_engine.h` | Hardware-independent pseudo-3D road engine (`namespace orun`): track generation, car/traffic physics, tyre smoke, HUD, and RGB565 software renderer |
| `tilt_input.h` | Hardware-independent IMU filter (`struct Tilt`): gyro + accelerometer roll fusion, throttle/brake mapping, shake rejection, and auto gyro-sign detection |
| `outrun_sprites.h` | Original RGB565 pixel art sprites (`0xF81F` transparent key): Fiat Panda 4x4 Sisley (left/centre/right + brake frames), traffic vehicles, roadside scenery, clouds, and checkpoint banner |
| `outrun_mountains.h` | Seamless `1952×64` mirrored RGB565 mountain range horizon strip stored in `PROGMEM` |
| `outrun_font.h` | Compact 3×5 bit-packed pixel font (ASCII 32–90) for the HUD |

## Tuning & Customization

- **Steering & tilt sensitivity:** Adjust `STEER_FULL_DEG`, `STEER_DEAD_DEG`, `THR_FULL_DEG`, `THR_ZERO_DEG`, `BRAKE_START_DEG`, and `BRAKE_FULL_DEG` at the top of `tilt_input.h`.
- **Camera, speed & stage length:** Adjust `HC` (horizon height), `CAMH`, `MAXSPEED`, `DRAW`, `STAGE_SEG`, and `NCARS` in `outrun_engine.h`.

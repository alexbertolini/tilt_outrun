# Tilt Out Run - Valassina edition

A pseudo-3D arcade road racer for the **Waveshare ESP32-S3-LCD-1.28** (round 240×240 LCD with a built-in IMU).
**The board is the steering wheel**: roll it to steer, tilt it forward for gas, hold it upright to brake.
You drive an 80s Fiat Panda 4x4 Sisley along an endless coast road, through traffic, against the clock.

![Tilt Out Run screenshots](docs/preview.png)

> A fan-made homage to the classic arcade road racers. Not affiliated with or endorsed by SEGA, Fiat, Sisley or Benetton.
> All code and pixel art in this repository were written from scratch (see [Credits and legal](#credits-and-legal)).

## Features

- **Tilt controls.** The QMI8658 gyroscope and accelerometer are blended so the wheel angle stays accurate even when the board is held flat (where gravity alone cannot see the roll).
- **Arcade pseudo-3D engine.** A ring of road segments with curves and hills, projected near to far, with roadside scenery, a checkpoint gate, clouds, a snow-capped mountain range, traffic (cars, vans and lorries) and tyre smoke.
- **Endless stages.** Each checkpoint adds time and the scenery fades, without stopping, from beach to meadow to sunset, and round again.
- **4 lanes, narrowing to 3** before every checkpoint.
- **"Rookie mode".** If the clock runs out you retry the *same stage*, not the whole game.
- **Attract mode.** After calibration the car waits at the start with a flashing **INSERT COIN**. After 10 s without a button press the computer drives a clean demo race.
- **Best score** is kept over power cycles.
- Everything fits in the chip: no SD card, no PSRAM required, a single 115 KB frame buffer.

## Hardware

| Part | Notes |
|---|---|
| Waveshare **ESP32-S3-LCD-1.28** (non-touch version) | GC9A01 240×240 round LCD, QMI8658 6-axis IMU, BOOT button on GPIO0 |
| USB-C cable | power and programming |
| LiPo battery (optional) | see the warning below |

There is no wiring: the display, IMU and button are all on the board.

| Signal | GPIO |
|---|---|
| LCD SCK / MOSI / CS / DC / RST / backlight | 10 / 11 / 9 / 8 / 12 / 40 |
| IMU SDA / SCL (I²C, address 0x6B, 0x6A as fallback) | 6 / 7 |
| BOOT button | 0 |

> **Battery warning.** The on-board charger is set to roughly 1 A by default. Check the board documentation for the charge current before connecting a small LiPo cell, and use a cell that can take it (or change the charge current on the board).

## Build and flash (Arduino IDE)

1. Install the **ESP32** board package (Espressif) in the Boards Manager.
2. Install the library **GFX Library for Arduino** by *moononournation* (Library Manager).
3. Open `tilt_outrun.ino`. Keep all the files in the same folder (the sketch folder must be named `tilt_outrun`).
4. Tools settings:

   | Setting | Value |
   |---|---|
   | Board | **ESP32S3 Dev Module** |
   | USB CDC On Boot | **Disabled** (the board has a separate USB-serial chip) |
   | Flash size | 16 MB |
   | PSRAM | QSPI (optional: the game only needs internal RAM) |
   | Partition scheme | any with at least a 1.5 MB app partition |

5. Select the serial port and upload. If the port does not appear, hold **BOOT** while plugging the board in.

Serial monitor (115200 baud) prints the frame rate and the tilt values every 2 seconds, which is handy for tuning.

## How to play

1. **Power on.** The screen shows *Hold level*. Put the board flat on the table, screen up, and keep it still for about 2 seconds. This calibrates the IMU.
2. **INSERT COIN.** The car waits at the start line. Press **BOOT** to start (or wait 10 s and watch the demo).
3. Hold the board **like a steering wheel, screen towards you**. Hold it straight during the 3-2-1 countdown: that angle becomes "straight ahead".
4. Drive. Reach the **CHECKPOINT** gate before the clock runs out to earn more time and start the next stage.

### Controls

| You do | The car does |
|---|---|
| Roll the board clockwise / counter-clockwise | steer right / left (full lock at about 35°) |
| Tilt the top edge away from you, towards **flat** | accelerate (full throttle at about 10° from flat or less) |
| Bring the board upright (**vertical**) | brake (starts at about 62°, full at about 88°) |
| In between | coast |

| BOOT button | Effect |
|---|---|
| Press on the INSERT COIN screen, or during the demo | start a game |
| Press while driving | re-centre the wheel ("this angle is now straight") |
| Press on the game-over screen | retry the current stage |
| Hold for about 1.5 s | recalibrate "level" |

### Rules

- You start with **75 s**. Each checkpoint adds `max(24, 46 − 3·stage)` seconds (and 1000 points).
- Overtaking a car is worth 50 points; driving fast scores too.
- The **grass slows you down** and roadside scenery is solid: hit it and you crash.
- Light contact with the side of another car is a scrape (a nudge and a little speed lost); a proper hit slows you to that car's speed.
- Cornering hard at speed makes the tyres smoke.
- When the time is up, **BOOT** restarts the stage you were on, from the same score you had when you entered it.

## How it works

| File | What it is |
|---|---|
| `tilt_outrun.ino` | hardware: display, IMU driver, BOOT button, calibration, main loop |
| `outrun_engine.h` | the game, with no hardware in it: road, physics, traffic, demo driver, renderer, HUD |
| `tilt_input.h` | roll / throttle / brake from the IMU (gyro + accelerometer filter) |
| `outrun_sprites.h` | car, traffic and scenery sprites (RGB565, generated) |
| `outrun_mountains.h` | the mountain backdrop (RGB565, generated) |
| `outrun_font.h` | 3×5 pixel HUD font |
| `art_source/` | the scripts that draw the sprites and build the mountain strip |

- **Renderer.** The road is a ring of 200-unit segments. Curves and hills are defined per section and projected each frame, drawing near to far; sprites are drawn far to near with clipping against hills. Lane count, palette and scenery depend on the position on the track, so stages blend into each other.
- **Tilt filter.** The roll angle integrates the gyro and is pulled towards the accelerometer's angle only when the board is tilted enough for gravity to show the roll. The gyro bias is learned while driving and the gyro's sign is detected automatically.
- **Demo driver.** It sees every car, keeps to a lane, goes round slower cars through safe gaps, merges early when the road narrows, and brakes only when it must. In simulation it drove 400 different roads without touching anything.
- **Memory.** One 240×240 frame buffer (115 KB) in internal RAM; all art lives in flash.

## Tuning

| Where | Constant | Effect |
|---|---|---|
| `tilt_input.h` | `STEER_FULL_DEG`, `STEER_DEAD_DEG` | steering lock angle and dead zone |
| `tilt_input.h` | `THR_FULL_DEG`, `THR_ZERO_DEG` | throttle range |
| `tilt_input.h` | `BRAKE_START_DEG`, `BRAKE_FULL_DEG` | brake range |
| `outrun_engine.h` | `LANEW` | lane width (wider = easier to pass traffic) |
| `outrun_engine.h` | `HC`, `CAMH` | horizon row and camera height (more or less sky, flatter or steeper road) |
| `outrun_engine.h` | `MAXSPEED`, `STAGE_SEG` | top speed and stage length |
| `outrun_engine.h` | the `0.80f` in the traffic collision code | how forgiving contact with other cars is |
| `art_source/mountains/build.py` | `SNOW_Y`, `F`, `Y_BASE` | snow line, size and crop of the mountains |

## Troubleshooting

- **Steering is reversed.** Check the serial output: turning the board clockwise should increase `roll`. The gyro sign is detected automatically after a few seconds of steering; recalibrate (hold BOOT) if the board was moving during start-up.
- **The car drifts or the wheel "walks away" while flat.** Recalibrate with the board still and level; the gyro bias is measured during *Hold level*.
- **"IMU not found".** The sketch looks for a QMI8658 at I²C address 0x6B or 0x6A on GPIO 6/7.
- **Frame rate.** It is printed on the serial monitor every 2 seconds. The physics uses the real frame time, so the game stays playable if it drops.
- **Other compile errors.** Update *GFX Library for Arduino* to the latest version and make sure all the files are in a folder named `tilt_outrun`.

## Rebuilding the art

The sprites and the mountain strip are generated, so you can change them.

```bash
pip install pillow numpy scipy

# car, traffic, scenery, clouds, checkpoint gate -> outrun_sprites.h
cd art_source
python3 make_header.py          # edit sprites_art.py first, e.g. the Panda's colour in panda2()

# mountain backdrop -> outrun_mountains.h
cd mountains
python3 extract.py && python3 build.py
```

Copy the generated `.h` files next to the sketch.

![The Panda, drawn from a photo of a real 4x4 Sisley](docs/panda.png)

## Credits and legal

- Code and pixel art: written for this project. The Panda sprite was drawn from a photograph of a real Fiat Panda 4x4 Sisley.
- **Fiat**, **Panda**, **Sisley** and **Benetton** are trademarks of their owners; **Out Run** is a trademark of SEGA. They are mentioned only to describe what this fan project imitates. No SEGA code, graphics or ROMs are used.
- The mountain backdrop is made from a panorama photograph that appears to come from Google Earth. **Check the terms of that imagery before publishing, or replace `art_source/mountains/mountains_source.png` with your own photo** and re-run `build.py`.
- Libraries: [GFX Library for Arduino](https://github.com/moononournation/Arduino_GFX) (moononournation), ESP32 Arduino core (Espressif).

## Licence

Code: MIT, copyright (c) *your name and year*. See `LICENSE`.
Art in `outrun_sprites.h` and `art_source/`: CC BY 4.0, except the mountain photograph (see above).

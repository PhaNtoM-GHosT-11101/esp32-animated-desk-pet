# ESP32 Animated Desk Pet

An interactive desk robot companion built with an ESP32 starter kit, featuring animated pixel eyes on a 0.96" OLED display, RGB mood lighting, passive buzzer sound effects, touchless petting via an IR sensor, push-button treats, and automatic dark-room sleep mode.

![ESP32 Animated Desk Pet Pictorial Wiring Diagram](desk_pet_wiring_diagram.png)

## Controls

| Action | In **1. Robo Pet** | In **2. Cyber Matrix** | In **3. Robo Dodger** | In **4. Robo Clock** |
| :--- | :--- | :--- | :--- | :--- |
| **Short Press Button** | Feed Treat (`YUM! TREAT!`) | Trigger Shockwave Ping | **Jump** / Retry | Switch Clock Face (Digital / Pet / Analog) *(or `+1` when editing)* |
| **Double-Tap Button** | Cycle Show-Off Tricks (*Deal With It* Sunglasses, Laser Eyes, Love, Droid Talk) | Trigger Shockwave Ping | **Jump** | Set Time (`SET HOUR` → `SET MIN` → Done) |
| **Wave Hand (IR Sensor)** | Pet (`HAPPY! ^ ^` + Droid Chirp) | Trigger Shockwave Ping | **Touchless Jump!** | Toggle `12H` / `24H` + Chime + Nightlight Pulse |
| **Hold Hand Near IR (`>0.9s`)** | **`PURRRRR.. ♥`** Cuddle Mode | — | — | — |
| **Hold Button (`0.65s`)** | **Switch to Next Mode** (`Pet → Matrix → Dodger → Clock → Status`) | **Switch Mode** | **Switch Mode** | **Switch Mode** |
| **Cover LDR (Dark)** | **`SLEEPY.. Zzz`** + Breathing Blue Nightlight | Sleep Mode | *(Disabled during game)* | Dims RGB to Soft Bedside Nightlight *(keeps clock visible!)* |

## Features

- **5 Interactive Modes (Zero Rewiring):**
  1. **Robo Pet (`MODE_PET`):** Living Tamagotchi companion with Hunger/Energy stats, XP & **Level-Up (`LV 1, 2, 3...`)** saved automatically to ESP32 Flash (`Preferences`), Wall-E/R2-D2 synth voice glides, warp-star boot intro, smooth eye interpolation + double-blinks, and **8 personality tricks** (*Deal With It* dropping sunglasses with shine sweep, laser eyes, beating hearts, curious scanner, woozy eyes, wink, yawn, droid chatter).
  2. **Cyber Matrix (`MODE_MATRIX`):** Futuristic digital rain + bottom spectrum equalizer + smooth rainbow RGB glow. Wave your hand at the IR sensor or tap the button to fire an expanding shockwave ripple & sonar ping!
  3. **Robo Dodger Arcade (`MODE_GAME`):** Playable side-scrolling runner right on the OLED! Dodge ground spikes and flying UFO drones using either the **Push Button** or **touchless IR hand-waves**, with persistent high scores saved to flash.
  4. **Robo Desk Clock (`MODE_CLOCK`):** 3 switchable watch faces (**Big Cyber Digital**, **Mini Robo Pet + Clock**, **Analog Watch Dial**), `12H`/`24H` toggle on IR hand-wave, bedside night-dimming via LDR, compile-time initial sync, button time-adjust (`2x` tap), Serial `T=HH:MM:SS` sync, and optional Wi-Fi NTP auto-sync (`WIFI_SSID` / `WIFI_PASS` at the top of `desk_pet.ino`).
  5. **Pet Status (`MODE_STATS`):** Live Food/Energy bars, Pet Level, and saved High Score dashboard.
- **Every-5-Hearts Party Mode:** Every 5th heart triggers a `PARTY!! :D` hyperspace starfield celebration with rainbow RGB and fanfare.
- **Auto I2C Detection:** Automatically detects `0x3C` or `0x3D` for the 0.96" SSD1306 OLED and logs live sensor states over Serial (`115200` baud).

## Hardware Needed

- 30-pin **ESP32** + **ESP32 Expansion Shield** + USB Type-C cable
- **Large Breadboard**
- **0.96" I2C OLED Display** (`SSD1306`, 128×64)
- **IR Obstacle Avoidance Sensor** (`VCC`, `GND`, `OUT`)
- **3-Pin LDR Light Sensor Module** (`DO`, `GND`, `VCC`)
- **Push Button** (tactile switch)
- **Passive Buzzer**
- **RGB LED Module**
- Male-to-Female and Male-to-Male jumper wires

## Pin Mapping (3.3V Logic)

| ESP32 / Shield Pin | Component | Breadboard Column |
| :--- | :--- | :--- |
| **`3V3`** | Breadboard Red (`+`) rail | Col `2` (`+`) |
| **`GND`** | Breadboard Blue (`-`) rail | Col `1` (`-`) |
| **`D22`** | OLED `SCL` | `a5` |
| **`D21`** | OLED `SDA` | `a6` |
| **`D19`** | IR Sensor `OUT` | `a14` |
| **`D34`** | 3-Pin LDR Module `DO` | `a21` |
| **`D33`** | Push Button (diagonal corner) | `j34` |
| **`D18`** | Passive Buzzer `+` | `a39` |
| **`D25`** | RGB LED `R` | `a47` |
| **`D26`** | RGB LED `G` | `a48` |
| **`D27`** | RGB LED `B` | `a49` |

> **Note:** Check the printed pin labels on your OLED (`VCC` vs `GND` order) and RGB LED module (`-`/`GND` vs `+`/`VCC`), and adjust `RGB_COMMON_ANODE`, `IR_DETECTED`, or `LDR_DARK_STATE` at the top of [`desk_pet.ino`](desk_pet.ino) if needed.

## Software Setup & Upload

### Required Libraries
Install **`Adafruit SSD1306`** (along with its dependencies **`Adafruit GFX Library`** and **`Adafruit BusIO`**) in Arduino IDE Library Manager or via CLI:

```bash
arduino-cli lib install "Adafruit SSD1306"
```

### Compile & Upload (CLI)
```bash
arduino-cli compile --fqbn esp32:esp32:esp32 .
arduino-cli upload -p /dev/ttyUSB0 --fqbn esp32:esp32:esp32 .
```

Or open `desk_pet.ino` in **Arduino IDE**, select **`ESP32 Dev Module`** and your USB port, and click **Upload**.

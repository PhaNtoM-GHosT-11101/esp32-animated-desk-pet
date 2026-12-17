# ESP32 Animated Desk Pet

An interactive desk robot companion built with an ESP32 starter kit, featuring animated pixel eyes on a 0.96" OLED display, RGB mood lighting, passive buzzer sound effects, touchless petting via an IR sensor, push-button treats, and automatic dark-room sleep mode.

![ESP32 Animated Desk Pet Pictorial Wiring Diagram](desk_pet_wiring_diagram.png)

## Features

- **Boot-Up Wake Animation:** Eyes smoothly open while playing a non-blocking wake chime.
- **Smooth Idle Mode & 5 Spontaneous Tricks:** Smoothly eased eye glances and natural double-blinks, plus spontaneous personality tricks every few seconds:
  - **Wink** (`;)` with chirp)
  - **Heart Eyes** (`<3` beating pixel hearts + blush + pink pulse)
  - **Curious Scan** (narrow scanning visor eyes)
  - **Woozy / Dizzy** (`@ @` orbiting eyeballs)
  - **Mid-Day Yawn** (squinting eyes + expanding/shrinking yawn mouth)
- **Petting (IR Obstacle Sensor):** Wave your hand in front of the IR sensor to trigger bouncing `^ ^` eyes, blushing cheeks, 3 floating mini hearts, a warm pink RGB pulse, and a cheerful chirp.
- **Treat Mode (Push Button):** Press the button for a 2-stage treat animation (excited sparkle eyes → chomping `> <` mouth + sparkles), smooth rainbow RGB sweep, and a celebratory jingle.
- **Every-5-Hearts Party Mode:** Every 5th heart (`5, 10, 15...`) triggers a `PARTY!! :D` celebration with bouncing star/happy eyes, confetti, fast rainbow RGB, and a 6-note fanfare!
- **Sleep Mode (3-Pin LDR Sensor):** Cover the light sensor or turn off room lights to hear a sleepy sigh, switch to gently breathing `SLEEPY.. Zzz` eyes with floating `z / Z` letters, and dim the RGB LED to a soft breathing nightlight. Uncover to wake up with surprised `GOOD MORNING!` eyes.
- **Auto I2C Detection:** Automatically checks both `0x3C` and `0x3D` for the 0.96" SSD1306 OLED and logs live sensor states over Serial (`115200` baud).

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

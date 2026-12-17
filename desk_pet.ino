#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>

// -------- OLED SCREEN --------
#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, -1);
bool oledReady = false;

// -------- PINS (Match desk_pet_wiring_diagram.png) --------
const int IR_PIN     = 19;   // IR sensor OUT (D19)
const int LDR_PIN    = 34;   // 3-pin LDR module DO (D34)
const int BTN_PIN    = 33;   // Push button (D33)
const int BUZZER_PIN = 18;   // Passive buzzer + (D18)
const int RGB_R_PIN  = 25;   // RGB Red (D25)
const int RGB_G_PIN  = 26;   // RGB Green (D26)
const int RGB_B_PIN  = 27;   // RGB Blue (D27)

// -------- EASY SETTINGS --------
const int  IR_DETECTED      = LOW;    // Change to HIGH if your IR sensor triggers backwards
const int  LDR_DARK_STATE   = HIGH;   // Change to LOW if your LDR sleeps in light & wakes in dark
const bool RGB_COMMON_ANODE = false;  // Change to true if your RGB module's 4th pin is + (3.3V)

// -------- PET STATE --------
int loveCount = 0;
bool isSleeping = false;
bool lastDarkSample = false;
unsigned long darkChangeMs = 0;
unsigned long happyUntil   = 0;
unsigned long treatUntil   = 0;
unsigned long wakeUntil    = 0;
unsigned long lastPetMs    = 0;
unsigned long lastBtnMs    = 0;
unsigned long lastBlinkMs  = 0;
unsigned long lastLookMs   = 0;
unsigned long lastPrintMs  = 0;
bool isBlinking = false;
int lookOffset = 0;

void setRGB(int r, int g, int b) {
  if (RGB_COMMON_ANODE) {
    r = 255 - r;
    g = 255 - g;
    b = 255 - b;
  }
  analogWrite(RGB_R_PIN, r);
  analogWrite(RGB_G_PIN, g);
  analogWrite(RGB_B_PIN, b);
}

void beep(int freq, int ms) {
  ledcWriteTone(BUZZER_PIN, freq);
  delay(ms);
  ledcWriteTone(BUZZER_PIN, 0);
  delay(15);
}

void playHappyChirp() {
  beep(1047, 70);  // C6
  beep(1319, 70);  // E6
  beep(1568, 110); // G6
}

void playTreatSound() {
  beep(988, 60);   // B5
  beep(1319, 70);  // E6
  beep(1568, 70);  // G6
  beep(2093, 140); // C7
}

void playSleepSound() {
  beep(659, 130);  // E5
  beep(523, 220);  // C5
}

void playWakeSound() {
  beep(523, 80);   // C5
  beep(784, 90);   // G5
  beep(1047, 130); // C6
}

bool i2cDevicePresent(uint8_t addr) {
  Wire.beginTransmission(addr);
  return (Wire.endTransmission() == 0);
}

uint8_t detectOledAddress() {
  if (i2cDevicePresent(0x3C)) return 0x3C;
  if (i2cDevicePresent(0x3D)) return 0x3D;
  return 0;
}

void drawHeart(int x, int y) {
  display.fillCircle(x, y, 2, SSD1306_WHITE);
  display.fillCircle(x + 4, y, 2, SSD1306_WHITE);
  display.fillTriangle(x - 2, y + 1, x + 6, y + 1, x + 2, y + 6, SSD1306_WHITE);
}

void drawTopBar(const char* statusText) {
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);
  display.setCursor(4, 4);
  display.print(statusText);

  drawHeart(96, 4);
  display.setCursor(106, 4);
  display.print(loveCount);
  display.drawLine(0, 15, 127, 15, SSD1306_WHITE);
}

void drawNormalEye(int cx, int cy, bool blink) {
  if (blink) {
    display.fillRoundRect(cx - 14, cy - 2, 28, 5, 2, SSD1306_WHITE);
  } else {
    display.fillRoundRect(cx - 14, cy - 13, 28, 26, 7, SSD1306_WHITE);
  }
}

void drawHappyEye(int cx, int cy) {
  display.fillCircle(cx, cy + 4, 15, SSD1306_WHITE);
  display.fillCircle(cx, cy + 8, 10, SSD1306_BLACK);
  display.fillRect(cx - 16, cy + 5, 32, 18, SSD1306_BLACK);
}

void drawSleepEye(int cx, int cy) {
  display.fillCircle(cx, cy - 2, 13, SSD1306_WHITE);
  display.fillCircle(cx, cy - 6, 9, SSD1306_BLACK);
  display.fillRect(cx - 15, cy - 17, 30, 15, SSD1306_BLACK);
}

void drawTreatEyes() {
  for (int t = 0; t < 3; t++) {
    display.drawLine(28, 30 + t, 46, 39 + t, SSD1306_WHITE);
    display.drawLine(28, 48 + t, 46, 39 + t, SSD1306_WHITE);
    display.drawLine(100, 30 + t, 82, 39 + t, SSD1306_WHITE);
    display.drawLine(100, 48 + t, 82, 39 + t, SSD1306_WHITE);
  }
  display.fillCircle(64, 52, 7, SSD1306_WHITE);
  display.fillRect(55, 44, 18, 8, SSD1306_BLACK);
}

void drawWakeEyes() {
  display.fillCircle(40, 39, 13, SSD1306_WHITE);
  display.fillCircle(40, 39, 5, SSD1306_BLACK);
  display.fillCircle(88, 39, 13, SSD1306_WHITE);
  display.fillCircle(88, 39, 5, SSD1306_BLACK);
  display.drawCircle(64, 55, 4, SSD1306_WHITE);
}

void setup() {
  Serial.begin(115200);
  delay(200);
  Serial.println("\n=== ESP32 Animated Desk Pet Booting ===");

  pinMode(IR_PIN, INPUT);
  pinMode(LDR_PIN, INPUT);
  pinMode(BTN_PIN, INPUT_PULLUP);

  ledcAttach(BUZZER_PIN, 2000, 8);
  ledcWriteTone(BUZZER_PIN, 0);

  Wire.begin(21, 22);
  uint8_t oledAddr = detectOledAddress();
  if (oledAddr != 0 && display.begin(SSD1306_SWITCHCAPVCC, oledAddr)) {
    oledReady = true;
    Serial.print("OLED READY at address 0x");
    Serial.println(oledAddr, HEX);
  } else {
    Serial.println("WARNING: OLED not detected on SDA=D21, SCL=D22 (checked 0x3C & 0x3D).");
    for (int i = 0; i < 3; i++) {
      setRGB(255, 0, 0);
      delay(200);
      setRGB(0, 0, 0);
      delay(200);
    }
  }

  setRGB(0, 180, 255); // Calm cyan glow
  playWakeSound();
}

void loop() {
  unsigned long now = millis();

  // 1. Check 3-pin LDR module (must stay dark/light for 250ms to switch)
  bool darkNow = (digitalRead(LDR_PIN) == LDR_DARK_STATE);
  if (darkNow != lastDarkSample) {
    lastDarkSample = darkNow;
    darkChangeMs = now;
  }
  if (now - darkChangeMs > 250) {
    if (!isSleeping && darkNow) {
      isSleeping = true;
      playSleepSound();
    } else if (isSleeping && !darkNow) {
      isSleeping = false;
      wakeUntil = now + 1000;
      playWakeSound();
    }
  }

  // 2. Check Push Button (Give a Treat!)
  if (digitalRead(BTN_PIN) == LOW && now - lastBtnMs > 300) {
    lastBtnMs = now;
    treatUntil = now + 1500;
    loveCount++;
    setRGB(255, 180, 0);
    playTreatSound();
  }

  // 3. Check IR Sensor (Petting!)
  if (digitalRead(IR_PIN) == IR_DETECTED && now - lastPetMs > 1800) {
    lastPetMs = now;
    happyUntil = now + 1800;
    loveCount++;
    setRGB(255, 20, 140);
    playHappyChirp();
  }

  // 4. Print live status to Serial Monitor (115200 baud)
  if (now - lastPrintMs > 1000) {
    lastPrintMs = now;
    Serial.print("OLED: ");     Serial.print(oledReady ? "OK" : "NOT_FOUND");
    Serial.print(" | LDR(DO): "); Serial.print(digitalRead(LDR_PIN));
    Serial.print(" | IR: ");    Serial.print(digitalRead(IR_PIN));
    Serial.print(" | BTN: ");   Serial.println(digitalRead(BTN_PIN));
  }

  // 5. Update Eyes & RGB Mood Color
  if (oledReady) display.clearDisplay();

  if (now < treatUntil) {
    if (oledReady) {
      drawTopBar("YUM! TREAT!");
      drawTreatEyes();
    }
    int step = (now / 120) % 3;
    if (step == 0) setRGB(255, 40, 0);
    if (step == 1) setRGB(0, 255, 80);
    if (step == 2) setRGB(60, 80, 255);
  }
  else if (now < happyUntil) {
    if (oledReady) {
      drawTopBar("HAPPY! ^ ^");
      drawHappyEye(40, 40);
      drawHappyEye(88, 40);
      display.drawPixel(63, 53, SSD1306_WHITE);
      display.drawPixel(64, 54, SSD1306_WHITE);
      display.drawPixel(65, 53, SSD1306_WHITE);
    }
    setRGB(255, 20, 140);
  }
  else if (now < wakeUntil) {
    if (oledReady) {
      drawTopBar("GOOD MORNING!");
      drawWakeEyes();
    }
    setRGB(0, 255, 160);
  }
  else if (isSleeping) {
    if (oledReady) {
      drawTopBar((now / 600) % 2 ? "SLEEPY.. z" : "SLEEPY.. Z");
      drawSleepEye(40, 41);
      drawSleepEye(88, 41);
    }
    setRGB(0, 0, 25);
  }
  else {
    if (oledReady) {
      drawTopBar("ROBO PET");
      if (!isBlinking && now - lastBlinkMs > 3500) {
        isBlinking = true;
        lastBlinkMs = now;
      } else if (isBlinking && now - lastBlinkMs > 150) {
        isBlinking = false;
        lastBlinkMs = now;
      }
      if (now - lastLookMs > 2400) {
        lastLookMs = now;
        int r = random(0, 4);
        if (r == 0) lookOffset = -6;
        else if (r == 1) lookOffset = 6;
        else lookOffset = 0;
      }
      drawNormalEye(40 + lookOffset, 39, isBlinking);
      drawNormalEye(88 + lookOffset, 39, isBlinking);
    }
    setRGB(0, 180, 255);
  }

  if (oledReady) display.display();
  delay(25);
}

#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <math.h>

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

// -------- NON-BLOCKING MELODY ENGINE --------
struct Note {
  uint16_t freq;
  uint16_t ms;
};

const Note MEL_WAKE[]  = {{523, 75}, {784, 85}, {1047, 130}};
const Note MEL_SLEEP[] = {{659, 130}, {523, 220}};
const Note MEL_HAPPY[] = {{1047, 65}, {1319, 65}, {1568, 110}};
const Note MEL_TREAT[] = {{988, 60}, {1319, 65}, {1568, 65}, {2093, 140}};
const Note MEL_PARTY[] = {{1047, 70}, {1319, 70}, {1568, 70}, {2093, 95}, {1568, 70}, {2093, 180}};
const Note MEL_WINK[]  = {{1319, 45}, {1760, 75}};

enum MelodyState { MEL_IDLE, MEL_PLAYING, MEL_GAP };
MelodyState melState = MEL_IDLE;
const Note* curMelody = nullptr;
int curMelodyLen = 0;
int curNoteIdx = 0;
unsigned long melTimerMs = 0;

void startMelody(const Note* notes, int len) {
  curMelody = notes;
  curMelodyLen = len;
  curNoteIdx = 0;
  melState = MEL_PLAYING;
  ledcWriteTone(BUZZER_PIN, curMelody[0].freq);
  melTimerMs = millis() + curMelody[0].ms;
}

void updateMelody(unsigned long now) {
  if (melState == MEL_IDLE || now < melTimerMs) return;

  if (melState == MEL_PLAYING) {
    ledcWriteTone(BUZZER_PIN, 0);
    curNoteIdx++;
    if (curNoteIdx >= curMelodyLen) {
      melState = MEL_IDLE;
    } else {
      melState = MEL_GAP;
      melTimerMs = now + 16;
    }
  } else if (melState == MEL_GAP) {
    melState = MEL_PLAYING;
    ledcWriteTone(BUZZER_PIN, curMelody[curNoteIdx].freq);
    melTimerMs = now + curMelody[curNoteIdx].ms;
  }
}

// -------- RGB HELPERS --------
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

// Smooth rainbow color wheel (hue: 0..255, brightness: 0..255)
void setRainbowRGB(uint8_t hue, uint8_t bright) {
  uint8_t region = hue / 43;
  uint8_t rem = (hue - (region * 43)) * 6;
  uint8_t q = (bright * (255 - rem)) >> 8;
  uint8_t t = (bright * rem) >> 8;
  switch (region) {
    case 0:  setRGB(bright, t, 0); break;
    case 1:  setRGB(q, bright, 0); break;
    case 2:  setRGB(0, bright, t); break;
    case 3:  setRGB(0, q, bright); break;
    case 4:  setRGB(t, 0, bright); break;
    default: setRGB(bright, 0, q); break;
  }
}

// -------- PET STATE & ANIMATION TIMERS --------
enum IdleTrick {
  TRICK_NONE = 0,
  TRICK_WINK,
  TRICK_LOVE,
  TRICK_CURIOUS,
  TRICK_DIZZY,
  TRICK_YAWN
};

int loveCount = 0;
bool isSleeping = false;
bool lastDarkSample = false;
unsigned long darkChangeMs    = 0;
unsigned long happyUntil      = 0;
unsigned long treatUntil      = 0;
unsigned long treatStartMs    = 0;
unsigned long wakeUntil       = 0;
unsigned long partyUntil      = 0;
unsigned long heartPulseUntil = 0;
unsigned long lastPetMs       = 0;
unsigned long lastBtnMs       = 0;
unsigned long lastPrintMs     = 0;

// Smooth idle eye motion
float curLookX = 0, targetLookX = 0;
float curLookY = 0, targetLookY = 0;
unsigned long nextLookMs  = 0;
unsigned long nextBlinkMs = 2000;
unsigned long blinkEndMs  = 0;
int doubleBlinkPending    = 0;

// Idle spontaneous tricks
IdleTrick curTrick = TRICK_NONE;
unsigned long trickStartMs = 0;
unsigned long trickEndMs   = 0;
unsigned long nextTrickMs  = 6500;

// -------- OLED DRAWING HELPERS --------
bool i2cDevicePresent(uint8_t addr) {
  Wire.beginTransmission(addr);
  return (Wire.endTransmission() == 0);
}

uint8_t detectOledAddress() {
  if (i2cDevicePresent(0x3C)) return 0x3C;
  if (i2cDevicePresent(0x3D)) return 0x3D;
  return 0;
}

void drawMiniHeart(int x, int y, bool big) {
  if (big) {
    display.fillCircle(x - 1, y, 3, SSD1306_WHITE);
    display.fillCircle(x + 5, y, 3, SSD1306_WHITE);
    display.fillTriangle(x - 4, y + 1, x + 8, y + 1, x + 2, y + 8, SSD1306_WHITE);
  } else {
    display.fillCircle(x, y, 2, SSD1306_WHITE);
    display.fillCircle(x + 4, y, 2, SSD1306_WHITE);
    display.fillTriangle(x - 2, y + 1, x + 6, y + 1, x + 2, y + 6, SSD1306_WHITE);
  }
}

void drawBigHeart(int cx, int cy, int r) {
  display.fillCircle(cx - r, cy - 3, r, SSD1306_WHITE);
  display.fillCircle(cx + r, cy - 3, r, SSD1306_WHITE);
  display.fillTriangle(cx - 2 * r - 1, cy - 1, cx + 2 * r + 1, cy - 1, cx, cy + 2 * r + 2, SSD1306_WHITE);
}

void drawTopBar(const char* statusText, unsigned long now) {
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);
  display.setCursor(4, 4);
  display.print(statusText);

  drawMiniHeart(95, 4, now < heartPulseUntil);
  display.setCursor(106, 4);
  display.print(loveCount);
  display.drawLine(0, 15, 127, 15, SSD1306_WHITE);
}

void drawNormalEye(int cx, int cy, int w, int h, bool blink) {
  if (blink) {
    display.fillRoundRect(cx - w / 2, cy - 2, w, 5, 2, SSD1306_WHITE);
  } else {
    display.fillRoundRect(cx - w / 2, cy - h / 2, w, h, 7, SSD1306_WHITE);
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

void drawBlushCheeks() {
  // Cute blushing diagonal lines below both eyes
  for (int i = 0; i < 3; i++) {
    int lx = 20 + i * 5;
    int rx = 98 + i * 5;
    display.drawLine(lx, 54, lx - 3, 58, SSD1306_WHITE);
    display.drawLine(rx, 54, rx - 3, 58, SSD1306_WHITE);
  }
}

void drawStar(int cx, int cy, int arm) {
  display.drawLine(cx - arm, cy, cx + arm, cy, SSD1306_WHITE);
  display.drawLine(cx, cy - arm, cx, cy + arm, SSD1306_WHITE);
  int d = (arm * 2) / 3;
  display.drawLine(cx - d, cy - d, cx + d, cy + d, SSD1306_WHITE);
  display.drawLine(cx - d, cy + d, cx + d, cy - d, SSD1306_WHITE);
}

void drawCuteMouth(int cx, int cy, bool openChomp) {
  if (openChomp) {
    display.fillCircle(cx, cy, 7, SSD1306_WHITE);
    display.fillRect(cx - 8, cy - 8, 16, 8, SSD1306_BLACK);
  } else {
    display.drawLine(cx - 5, cy - 1, cx - 2, cy + 2, SSD1306_WHITE);
    display.drawLine(cx - 2, cy + 2, cx + 2, cy + 2, SSD1306_WHITE);
    display.drawLine(cx + 2, cy + 2, cx + 5, cy - 1, SSD1306_WHITE);
  }
}

// -------- INDIVIDUAL ANIMATION SCENES --------
void renderBootIntro() {
  if (!oledReady) return;
  for (int step = 0; step <= 14; step++) {
    updateMelody(millis());
    display.clearDisplay();
    drawTopBar("WAKING UP...", 0);
    int h = 4 + step * 2;
    if (h > 28) h = 28;
    drawNormalEye(40, 39, 28, h, false);
    drawNormalEye(88, 39, 28, h, false);
    display.display();
    delay(28);
  }
}

void renderPartyScene(unsigned long now) {
  setRainbowRGB((now / 4) & 255, 255);
  if (!oledReady) return;
  drawTopBar("PARTY!! :D", now);
  int bounce = (int)(sin(now * 0.020) * 5.0);
  if ((now / 160) % 2 == 0) {
    drawHappyEye(40, 39 + bounce);
    drawHappyEye(88, 39 - bounce);
  } else {
    drawStar(40, 39 + bounce, 12);
    drawStar(88, 39 - bounce, 12);
  }
  drawCuteMouth(64, 52 + (bounce / 2), true);

  // Twinkling confetti around screen (staying below top bar y=15)
  for (int i = 0; i < 6; i++) {
    int sx = (10 + i * 21 + (now / 40) * (i % 2 ? 1 : -1)) % 120 + 4;
    int sy = 19 + ((i * 11 + now / 30) % 41);
    if ((i + (now / 120)) % 2 == 0) {
      display.fillRect(sx, sy, 3, 3, SSD1306_WHITE);
    } else {
      display.drawPixel(sx, sy, SSD1306_WHITE);
    }
  }
}

void renderTreatScene(unsigned long now) {
  setRainbowRGB((now / 6) & 255, 255);
  if (!oledReady) return;
  drawTopBar("YUM! TREAT!", now);
  unsigned long elapsed = now - treatStartMs;

  if (elapsed < 340) {
    // Phase 1: Excited big sparkle eyes!
    int arm = 10 + ((elapsed / 70) % 4);
    drawStar(40, 38, arm);
    drawStar(88, 38, arm);
    drawCuteMouth(64, 53, true);
  } else {
    // Phase 2: Happy > < chomping eyes + mouth!
    int bounce = (int)(sin(now * 0.022) * 2.0);
    for (int t = 0; t < 3; t++) {
      display.drawLine(28, 30 + t + bounce, 46, 39 + t + bounce, SSD1306_WHITE);
      display.drawLine(28, 48 + t + bounce, 46, 39 + t + bounce, SSD1306_WHITE);
      display.drawLine(100, 30 + t + bounce, 82, 39 + t + bounce, SSD1306_WHITE);
      display.drawLine(100, 48 + t + bounce, 82, 39 + t + bounce, SSD1306_WHITE);
    }
    bool chomp = ((now / 140) % 2) == 0;
    drawCuteMouth(64, 51, chomp);

    // Floating happy sparkles
    int y1 = 58 - ((elapsed / 22) % 36);
    int y2 = 58 - (((elapsed + 400) / 22) % 36);
    display.fillCircle(14, y1, 2, SSD1306_WHITE);
    display.fillCircle(114, y2, 2, SSD1306_WHITE);
  }
}

void renderHappyScene(unsigned long now) {
  uint8_t pulse = 150 + (uint8_t)(sin(now * 0.012) * 100.0);
  setRGB(pulse, 15, pulse / 2);
  if (!oledReady) return;
  drawTopBar("HAPPY! ^ ^", now);
  int bounce = (int)(sin(now * 0.018) * 3.0);
  drawHappyEye(40, 40 + bounce);
  drawHappyEye(88, 40 + bounce);
  drawBlushCheeks();
  drawCuteMouth(64, 52 + (bounce / 2), false);

  // 3 floating hearts rising cleanly inside y=19..58
  for (int i = 0; i < 3; i++) {
    int hx = (i == 0) ? 12 : (i == 1 ? 62 : 110);
    int hy = 56 - (((now / 28) + i * 14) % 36);
    drawMiniHeart(hx, hy, false);
  }
}

void renderWakeScene(unsigned long now) {
  setRGB(0, 255, 160);
  if (!oledReady) return;
  drawTopBar("GOOD MORNING!", now);
  int pupilShift = (int)(sin(now * 0.015) * 3.0);
  display.fillCircle(40, 39, 14, SSD1306_WHITE);
  display.fillCircle(40 + pupilShift, 39, 5, SSD1306_BLACK);
  display.fillCircle(88, 39, 14, SSD1306_WHITE);
  display.fillCircle(88 + pupilShift, 39, 5, SSD1306_BLACK);
  display.drawCircle(64, 56, 4, SSD1306_WHITE);
}

void renderSleepScene(unsigned long now) {
  // Soft breathing blue nightlight
  int glow = 18 + (int)(sin(now * 0.0028) * 14.0);
  setRGB(0, 0, glow);
  if (!oledReady) return;

  drawTopBar("SLEEPY.. Zzz", now);
  int breath = (int)(sin(now * 0.0028) * 2.0);
  drawSleepEye(40, 42 + breath);
  drawSleepEye(88, 42 + breath);

  // 3 drifting Zzz letters rising gently
  display.setTextColor(SSD1306_WHITE);
  for (int i = 0; i < 3; i++) {
    unsigned long phase = (now / 38 + i * 14) % 34;
    int zx = 60 + i * 24 + (int)(sin((now + i * 400) * 0.005) * 4.0);
    int zy = 54 - phase;
    if (zy >= 18 && zy <= 55) {
      display.setTextSize(1);
      display.setCursor(zx, zy);
      display.print(i == 2 ? "Z" : "z");
    }
  }
}

void renderIdleOrTrick(unsigned long now) {
  // End trick when finished
  if (curTrick != TRICK_NONE && now >= trickEndMs) {
    curTrick = TRICK_NONE;
    nextTrickMs = now + random(6500, 11500);
  }

  // Start a random spontaneous trick
  if (curTrick == TRICK_NONE && now >= nextTrickMs) {
    curTrick = (IdleTrick)random(1, 6);
    trickStartMs = now;
    trickEndMs = now + (curTrick == TRICK_YAWN ? 2500 : 2200);
    if (curTrick == TRICK_WINK) {
      startMelody(MEL_WINK, 2);
    }
  }

  if (curTrick == TRICK_WINK) {
    drawTopBar("WINK ;)", now);
    drawHappyEye(40, 40); // winking eye
    drawNormalEye(88, 39, 30, 28, false); // big open eye
    drawCuteMouth(64, 54, false);
    setRGB(0, 220, 255);
    return;
  }

  if (curTrick == TRICK_LOVE) {
    drawTopBar("LOVE U! <3", now);
    int r = ((now / 260) % 2 == 0) ? 7 : 6; // heartbeat pulse!
    drawBigHeart(40, 40, r);
    drawBigHeart(88, 40, r);
    drawBlushCheeks();
    uint8_t glow = 160 + (uint8_t)(sin(now * 0.012) * 80.0);
    setRGB(glow, 10, 90);
    return;
  }

  if (curTrick == TRICK_CURIOUS) {
    drawTopBar("CURIOUS...", now);
    int scanX = (int)(sin((now - trickStartMs) * 0.006) * 7.0);
    display.fillRoundRect(40 - 15 + scanX, 33, 30, 12, 4, SSD1306_WHITE);
    display.fillRoundRect(88 - 15 + scanX, 33, 30, 12, 4, SSD1306_WHITE);
    display.drawLine(58, 54, 70, 54, SSD1306_WHITE);
    setRGB(0, 255, 130);
    return;
  }

  if (curTrick == TRICK_DIZZY) {
    drawTopBar("WOOZY! @ @", now);
    int dy = (int)(sin(now * 0.016) * 6.0);
    int dx = (int)(cos(now * 0.016) * 4.0);
    display.drawCircle(40, 39, 13, SSD1306_WHITE);
    display.fillCircle(40 + dx, 39 + dy, 5, SSD1306_WHITE);
    display.drawCircle(88, 39, 13, SSD1306_WHITE);
    display.fillCircle(88 - dx, 39 - dy, 5, SSD1306_WHITE);
    display.drawLine(57, 55, 61, 52, SSD1306_WHITE);
    display.drawLine(61, 52, 67, 55, SSD1306_WHITE);
    display.drawLine(67, 55, 71, 52, SSD1306_WHITE);
    setRGB(150, 40, 255);
    return;
  }

  if (curTrick == TRICK_YAWN) {
    drawTopBar("*YAWN*..", now);
    unsigned long el = now - trickStartMs;
    int mouthR = (el < 1250) ? (2 + (el * 6) / 1250) : (8 - ((el - 1250) * 6) / 1250);
    if (mouthR < 2) mouthR = 2;
    drawSleepEye(40, 38);
    drawSleepEye(88, 38);
    display.fillCircle(64, 53, mouthR, SSD1306_WHITE);
    setRGB(40, 120, 255);
    return;
  }

  // Default smooth idle looking + natural double-blinking
  drawTopBar("ROBO PET", now);

  if (now >= nextLookMs) {
    nextLookMs = now + random(1600, 3400);
    int r = random(0, 5);
    if (r == 0)      { targetLookX = -7; targetLookY = 0; }
    else if (r == 1) { targetLookX =  7; targetLookY = 0; }
    else if (r == 2) { targetLookX = -4; targetLookY = -3; }
    else if (r == 3) { targetLookX =  4; targetLookY =  3; }
    else             { targetLookX =  0; targetLookY =  0; }
  }

  // Smooth exponential easing
  curLookX += (targetLookX - curLookX) * 0.24f;
  curLookY += (targetLookY - curLookY) * 0.24f;

  // Blinking logic (occasional natural double-blink!)
  bool blinking = (now < blinkEndMs);
  if (!blinking && now >= nextBlinkMs) {
    blinkEndMs = now + 130;
    if (doubleBlinkPending > 0) {
      doubleBlinkPending--;
      nextBlinkMs = now + 260;
    } else {
      if (random(0, 4) == 0) doubleBlinkPending = 1;
      nextBlinkMs = now + random(2400, 4600);
    }
  }

  // Subtle perspective sizing when glancing sideways
  int wL = 28 - (curLookX < -2 ? 3 : 0);
  int wR = 28 - (curLookX >  2 ? 3 : 0);
  int h  = 26 + (int)(sin(now * 0.003) * 1.5); // subtle breathing height!

  drawNormalEye(40 + (int)curLookX, 39 + (int)curLookY, wL, h, blinking);
  drawNormalEye(88 + (int)curLookX, 39 + (int)curLookY, wR, h, blinking);
  setRGB(0, 180, 255);
}

void setup() {
  Serial.begin(115200);
  delay(200);
  Serial.println("\n=== ESP32 Animated Desk Pet (Enhanced Animations) ===");

  pinMode(IR_PIN, INPUT);
  pinMode(LDR_PIN, INPUT);
  pinMode(BTN_PIN, INPUT_PULLUP);

  ledcAttach(BUZZER_PIN, 2000, 8);
  ledcWriteTone(BUZZER_PIN, 0);

  Wire.begin(21, 22);
  Wire.setClock(400000);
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

  setRGB(0, 180, 255);
  startMelody(MEL_WAKE, 3);
  renderBootIntro();
}

void loop() {
  unsigned long now = millis();
  updateMelody(now);

  // 1. Check 3-pin LDR module (must stay dark/light for 250ms to switch)
  bool darkNow = (digitalRead(LDR_PIN) == LDR_DARK_STATE);
  if (darkNow != lastDarkSample) {
    lastDarkSample = darkNow;
    darkChangeMs = now;
  }
  if (now - darkChangeMs > 250) {
    if (!isSleeping && darkNow) {
      isSleeping = true;
      curTrick = TRICK_NONE;
      startMelody(MEL_SLEEP, 2);
    } else if (isSleeping && !darkNow) {
      isSleeping = false;
      wakeUntil = now + 1100;
      startMelody(MEL_WAKE, 3);
    }
  }

  // 2. Check Push Button (Give a Treat!)
  if (digitalRead(BTN_PIN) == LOW && now - lastBtnMs > 300) {
    lastBtnMs = now;
    loveCount++;
    heartPulseUntil = now + 450;
    curTrick = TRICK_NONE;
    if (loveCount % 5 == 0) {
      partyUntil = now + 2600;
      startMelody(MEL_PARTY, 6);
    } else {
      treatStartMs = now;
      treatUntil = now + 1750;
      startMelody(MEL_TREAT, 4);
    }
  }

  // 3. Check IR Sensor (Petting!)
  if (digitalRead(IR_PIN) == IR_DETECTED && now - lastPetMs > 1800) {
    lastPetMs = now;
    loveCount++;
    heartPulseUntil = now + 450;
    curTrick = TRICK_NONE;
    if (loveCount % 5 == 0) {
      partyUntil = now + 2600;
      startMelody(MEL_PARTY, 6);
    } else {
      happyUntil = now + 1900;
      startMelody(MEL_HAPPY, 3);
    }
  }

  // 4. Print live status to Serial Monitor (115200 baud)
  if (now - lastPrintMs > 1000) {
    lastPrintMs = now;
    Serial.print("OLED: ");       Serial.print(oledReady ? "OK" : "NOT_FOUND");
    Serial.print(" | LDR(DO): "); Serial.print(digitalRead(LDR_PIN));
    Serial.print(" | IR: ");      Serial.print(digitalRead(IR_PIN));
    Serial.print(" | BTN: ");     Serial.println(digitalRead(BTN_PIN));
  }

  // 5. Render current animation frame at ~50 FPS
  if (oledReady) display.clearDisplay();

  if (now < partyUntil) {
    renderPartyScene(now);
  } else if (now < treatUntil) {
    renderTreatScene(now);
  } else if (now < happyUntil) {
    renderHappyScene(now);
  } else if (now < wakeUntil) {
    renderWakeScene(now);
  } else if (isSleeping) {
    renderSleepScene(now);
  } else if (oledReady) {
    renderIdleOrTrick(now);
  } else {
    setRGB(0, 180, 255);
  }

  if (oledReady) display.display();
  delay(16);
}

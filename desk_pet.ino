#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <Preferences.h>
#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <time.h>
#include <sys/time.h>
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

// Built-in Wi-Fi Hotspot (Connect your phone to control everything!)
const char* AP_SSID = "RoboPet-ESP32";
const char* AP_PASS = "12345678";

// Optional Home Wi-Fi for automatic Internet NTP Clock sync (leave "" to use AP-only)
const char* WIFI_SSID      = "";
const char* WIFI_PASS      = "";
const long  GMT_OFFSET_SEC = 19800;   // +05:30 IST

WebServer server(80);
DNSServer dnsServer;

// -------- PERSISTENT STORAGE --------
Preferences prefs;
bool prefsDirty = false;
unsigned long lastSaveMs = 0;

// -------- MODES & PET STATS --------
enum AppMode {
  MODE_PET = 0,
  MODE_SCANNER,
  MODE_LDRLAB,
  MODE_MATRIX,
  MODE_GAME,
  MODE_CLOCK,
  MODE_FOCUS,
  MODE_SIGN,
  MODE_COUNT
};

AppMode currentMode = MODE_PET;
unsigned long modeBannerUntil = 0;

int loveCount  = 0;
int highScore  = 0;
int petLevel   = 1;
int petXP      = 0;
float hunger   = 90.0f;
float energy   = 95.0f;

// -------- RGB OVERRIDE (Controlled from Phone Web App!) --------
enum RgbOverride {
  RGB_AUTO = 0,
  RGB_SOLID,
  RGB_RAINBOW,
  RGB_BREATHE,
  RGB_POLICE,
  RGB_CANDLE,
  RGB_OFF
};
RgbOverride rgbOverride = RGB_AUTO;
uint8_t customR = 0, customG = 180, customB = 255;

// -------- DESK SIGNBOARD & REMOTE DANCE --------
int signSubMode = 0; // 0 = Custom Desk Sign / Wi-Fi Card, 1 = Pet Status Bars
String deskMsg = "ROBO PET ONLINE";
unsigned long danceUntil = 0;

// -------- CLOCK STATE --------
int clockFace = 0;
int clockEditField = 0;
bool clockUse24H = false;
unsigned long clockFlashUntil = 0;

// -------- FOCUS TIMER / STOPWATCH STATE --------
int focusPreset = 0;        // 0 = 25m Pomodoro, 1 = 5m Break, 2 = Stopwatch
bool focusRunning = false;
unsigned long focusTotalSec = 1500;
unsigned long focusRemainMs = 1500000;
unsigned long focusElapsedMs = 0;
unsigned long focusLastTickMs = 0;
unsigned long focusDoneUntil = 0;

// -------- NON-BLOCKING SOUND & JUKEBOX ENGINE --------
struct Note {
  uint16_t freq;
  uint16_t ms;
};

const Note MEL_WAKE[]     = {{523, 65}, {784, 75}, {1047, 120}};
const Note MEL_SLEEP[]    = {{659, 120}, {523, 180}, {392, 220}};
const Note MEL_TREAT[]    = {{988, 55}, {1319, 60}, {1568, 60}, {2093, 130}};
const Note MEL_PARTY[]    = {{1047, 65}, {1319, 65}, {1568, 65}, {2093, 90}, {1568, 65}, {2093, 170}};
const Note MEL_LEVELUP[]  = {{784, 65}, {988, 65}, {1175, 65}, {1568, 85}, {1976, 180}};
const Note MEL_SWAG[]     = {{330, 80}, {330, 80}, {392, 80}, {440, 140}, {392, 110}};
const Note MEL_WINK[]     = {{1319, 45}, {1760, 75}};
const Note MEL_CHIME[]    = {{1047, 80}, {1568, 160}};
const Note MEL_GAMEOVER[] = {{494, 95}, {440, 95}, {392, 95}, {262, 240}};

// Jukebox Melodies
const Note MEL_MARIO[] = {
  {659, 110}, {659, 110}, {0, 90}, {659, 110}, {0, 90}, {523, 110}, {659, 110}, {0, 90},
  {784, 220}, {0, 180}, {392, 220}
};
const Note MEL_IMPERIAL[] = {
  {440, 280}, {440, 280}, {440, 280}, {349, 200}, {523, 90},
  {440, 280}, {349, 200}, {523, 90}, {440, 480}
};
const Note MEL_TETRIS[] = {
  {659, 200}, {494, 110}, {523, 110}, {587, 200}, {523, 110}, {494, 110},
  {440, 200}, {440, 110}, {523, 110}, {659, 200}, {587, 110}, {523, 110}, {494, 300}
};
const Note MEL_NOKIA[] = {
  {1319, 100}, {1175, 100}, {740, 200}, {831, 200},
  {1109, 100}, {988, 100}, {587, 200}, {659, 200},
  {988, 100}, {880, 100}, {554, 200}, {659, 200}, {880, 400}
};

enum SoundKind { SND_NONE, SND_MELODY, SND_SWEEP, SND_DROID };
SoundKind sndKind = SND_NONE;

const Note* curMel = nullptr;
int curMelLen = 0, curMelIdx = 0;
bool melInGap = false;
unsigned long sndTimerMs = 0;

float sweepFreq = 0, sweepStep = 0;
int sweepStepsLeft = 0;
uint16_t sweepStepMs = 15;
int droidLeft = 0;

void stopSound() {
  sndKind = SND_NONE;
  ledcWriteTone(BUZZER_PIN, 0);
}

void startMelody(const Note* notes, int len) {
  curMel = notes;
  curMelLen = len;
  curMelIdx = 0;
  melInGap = false;
  sndKind = SND_MELODY;
  ledcWriteTone(BUZZER_PIN, curMel[0].freq);
  sndTimerMs = millis() + curMel[0].ms;
}

void startSweep(float fStart, float fEnd, int steps, uint16_t stepMs) {
  sndKind = SND_SWEEP;
  sweepFreq = fStart;
  sweepStepsLeft = steps;
  sweepStep = (fEnd - fStart) / (float)steps;
  sweepStepMs = stepMs;
  ledcWriteTone(BUZZER_PIN, (uint32_t)sweepFreq);
  sndTimerMs = millis() + stepMs;
}

void startDroidChat(int chirps) {
  sndKind = SND_DROID;
  droidLeft = chirps;
  sndTimerMs = 0;
}

void updateSound(unsigned long now) {
  if (sndKind == SND_NONE || now < sndTimerMs) return;

  if (sndKind == SND_MELODY) {
    if (!melInGap) {
      ledcWriteTone(BUZZER_PIN, 0);
      curMelIdx++;
      if (curMelIdx >= curMelLen) {
        sndKind = SND_NONE;
      } else {
        melInGap = true;
        sndTimerMs = now + 18;
      }
    } else {
      melInGap = false;
      ledcWriteTone(BUZZER_PIN, curMel[curMelIdx].freq);
      sndTimerMs = now + curMel[curMelIdx].ms;
    }
  } else if (sndKind == SND_SWEEP) {
    sweepStepsLeft--;
    if (sweepStepsLeft <= 0) {
      stopSound();
    } else {
      sweepFreq += sweepStep;
      if (sweepFreq < 60) sweepFreq = 60;
      ledcWriteTone(BUZZER_PIN, (uint32_t)sweepFreq);
      sndTimerMs = now + sweepStepMs;
    }
  } else if (sndKind == SND_DROID) {
    if (droidLeft <= 0) {
      stopSound();
    } else {
      droidLeft--;
      int f = random(750, 2100);
      ledcWriteTone(BUZZER_PIN, f);
      sndTimerMs = now + random(24, 52);
    }
  }
}

// -------- RGB HELPERS --------
void writeRgbPins(int r, int g, int b) {
  if (RGB_COMMON_ANODE) {
    r = 255 - r;
    g = 255 - g;
    b = 255 - b;
  }
  analogWrite(RGB_R_PIN, constrain(r, 0, 255));
  analogWrite(RGB_G_PIN, constrain(g, 0, 255));
  analogWrite(RGB_B_PIN, constrain(b, 0, 255));
}

void setRGB(int r, int g, int b) {
  if (rgbOverride != RGB_AUTO) return;
  writeRgbPins(r, g, b);
}

void rainbowCalc(uint8_t hue, uint8_t bright, int &r, int &g, int &b) {
  uint8_t region = hue / 43;
  uint8_t rem = (hue - (region * 43)) * 6;
  uint8_t q = (bright * (255 - rem)) >> 8;
  uint8_t t = (bright * rem) >> 8;
  switch (region) {
    case 0:  r = bright; g = t;      b = 0; break;
    case 1:  r = q;      g = bright; b = 0; break;
    case 2:  r = 0;      g = bright; b = t; break;
    case 3:  r = 0;      g = q;      b = bright; break;
    case 4:  r = t;      g = 0;      b = bright; break;
    default: r = bright; g = 0;      b = q; break;
  }
}

void setRainbowRGB(uint8_t hue, uint8_t bright) {
  if (rgbOverride != RGB_AUTO) return;
  int r, g, b;
  rainbowCalc(hue, bright, r, g, b);
  writeRgbPins(r, g, b);
}

void updateRgbOverride(unsigned long now) {
  if (rgbOverride == RGB_SOLID) {
    writeRgbPins(customR, customG, customB);
  } else if (rgbOverride == RGB_RAINBOW) {
    int r, g, b;
    rainbowCalc((now / 12) & 255, 255, r, g, b);
    writeRgbPins(r, g, b);
  } else if (rgbOverride == RGB_BREATHE) {
    float k = (sin(now * 0.004) + 1.0f) * 0.5f;
    writeRgbPins((int)(customR * k), (int)(customG * k), (int)(customB * k));
  } else if (rgbOverride == RGB_POLICE) {
    if ((now / 110) % 2 == 0) writeRgbPins(255, 0, 0);
    else writeRgbPins(0, 30, 255);
  } else if (rgbOverride == RGB_CANDLE) {
    int flick = random(140, 255);
    writeRgbPins(flick, (flick * 45) / 100, 0);
  } else if (rgbOverride == RGB_OFF) {
    writeRgbPins(0, 0, 0);
  }
}

// -------- CLOCK TIME HELPERS --------
void initClockFromCompileTime() {
  const char* months = "JanFebMarAprMayJunJulAugSepOctNovDec";
  char mStr[4] = { __DATE__[0], __DATE__[1], __DATE__[2], '\0' };
  const char* found = strstr(months, mStr);
  int mon  = found ? (int)((found - months) / 3) : 0;
  int day  = atoi(__DATE__ + 4);
  int year = atoi(__DATE__ + 7);
  int hh   = atoi(__TIME__);
  int mm   = atoi(__TIME__ + 3);
  int ss   = atoi(__TIME__ + 6) + 12;

  struct tm t = {0};
  t.tm_year = year - 1900;
  t.tm_mon  = mon;
  t.tm_mday = day;
  t.tm_hour = hh;
  t.tm_min  = mm;
  t.tm_sec  = ss;
  time_t epoch = mktime(&t);
  struct timeval tv = { .tv_sec = epoch, .tv_usec = 0 };
  settimeofday(&tv, nullptr);
}

void setClockFull(int year, int mon, int day, int hh, int mm, int ss) {
  struct tm t = {0};
  t.tm_year = year - 1900;
  t.tm_mon  = constrain(mon, 0, 11);
  t.tm_mday = constrain(day, 1, 31);
  t.tm_hour = constrain(hh, 0, 23);
  t.tm_min  = constrain(mm, 0, 59);
  t.tm_sec  = constrain(ss, 0, 59);
  time_t epoch = mktime(&t);
  struct timeval tv = { .tv_sec = epoch, .tv_usec = 0 };
  settimeofday(&tv, nullptr);
}

void setClockHMS(int hh, int mm, int ss) {
  time_t nowSec = time(nullptr);
  struct tm ti;
  localtime_r(&nowSec, &ti);
  ti.tm_hour = constrain(hh, 0, 23);
  ti.tm_min  = constrain(mm, 0, 59);
  ti.tm_sec  = constrain(ss, 0, 59);
  time_t epoch = mktime(&ti);
  struct timeval tv = { .tv_sec = epoch, .tv_usec = 0 };
  settimeofday(&tv, nullptr);
}

void adjustClockStep(int addHours, int addMins) {
  time_t nowSec = time(nullptr);
  struct tm ti;
  localtime_r(&nowSec, &ti);
  ti.tm_hour = (ti.tm_hour + addHours) % 24;
  ti.tm_min  = (ti.tm_min + addMins) % 60;
  if (addMins != 0) ti.tm_sec = 0;
  time_t epoch = mktime(&ti);
  struct timeval tv = { .tv_sec = epoch, .tv_usec = 0 };
  settimeofday(&tv, nullptr);
}

void processSerialCommands() {
  if (!Serial.available()) return;
  String cmd = Serial.readStringUntil('\n');
  cmd.trim();
  if (cmd.startsWith("T=") || cmd.startsWith("t=")) {
    int hh = 0, mm = 0, ss = 0;
    int parsed = sscanf(cmd.c_str() + 2, "%d:%d:%d", &hh, &mm, &ss);
    if (parsed >= 2) {
      setClockHMS(hh, mm, ss);
      Serial.printf("Clock set to %02d:%02d:%02d\n", hh, mm, ss);
      startMelody(MEL_CHIME, 2);
    }
  }
}

// -------- PET ANIMATION & INTERACTION STATE --------
enum IdleTrick {
  TRICK_NONE = 0,
  TRICK_WINK,
  TRICK_LOVE,
  TRICK_CURIOUS,
  TRICK_DIZZY,
  TRICK_YAWN,
  TRICK_SWAG,
  TRICK_LASER,
  TRICK_DROID
};

bool isSleeping = false;
bool lastDarkSample = false;
unsigned long darkChangeMs    = 0;
unsigned long happyUntil      = 0;
unsigned long treatUntil      = 0;
unsigned long treatStartMs    = 0;
unsigned long wakeUntil       = 0;
unsigned long partyUntil      = 0;
unsigned long levelUpUntil    = 0;
unsigned long swagUntil       = 0;
unsigned long swagStartMs     = 0;
bool isPurring                = false;
unsigned long heartPulseUntil = 0;
unsigned long lastPetMs       = 0;
unsigned long lastStatTickMs  = 0;
unsigned long lastPrintMs     = 0;

bool irWasActive = false;
unsigned long irActiveSince = 0;

bool btnWasDown = false;
bool btnLongHandled = false;
unsigned long btnDownMs = 0;
unsigned long lastTapUpMs = 0;
bool pendingSingleTap = false;

float curLookX = 0, targetLookX = 0;
float curLookY = 0, targetLookY = 0;
unsigned long nextLookMs  = 0;
unsigned long nextBlinkMs = 2000;
unsigned long blinkEndMs  = 0;
int doubleBlinkPending    = 0;

IdleTrick curTrick = TRICK_NONE;
unsigned long trickStartMs = 0;
unsigned long trickEndMs   = 0;
unsigned long nextTrickMs  = 5500;
int nextSwagCycle          = 0;

// -------- CYBER MATRIX & SHOCKWAVE STATE --------
const int MATRIX_COLS = 21;
int matrixY[MATRIX_COLS];
int matrixSpeed[MATRIX_COLS];
int matrixLen[MATRIX_COLS];
bool shockActive = false;
unsigned long shockStartMs = 0;

// -------- IR SCANNER STATE --------
int scanSubMode = 0;
bool scanMute = false;
int scanHits = 0;
unsigned long scanLastDurMs = 0;
bool scanAlarmActive = false;
unsigned long scanAlarmUntil = 0;
const int SCOPE_LEN = 120;
uint8_t scopeHist[SCOPE_LEN];
float scanAngle = 0.0f;

// -------- LDR LIGHT LAB STATE --------
int ldrSubMode = 0;
int ldrLampColor = 0;
bool ldrMute = false;
int ldrFlips = 0;
int ldrBpm = 0;
bool ldrPrevDark = false;
bool ldrInit = false;
unsigned long ldrStateStartMs = 0;
unsigned long ldrLastDurMs = 0;
unsigned long ldrLastDarkEdgeMs = 0;
uint8_t ldrScopeHist[SCOPE_LEN];

// -------- STARFIELD PARTICLES --------
struct Star { float x, y, vx, vy; };
const int NUM_STARS = 18;
Star stars[NUM_STARS];

void resetStars() {
  for (int i = 0; i < NUM_STARS; i++) {
    float ang = (random(0, 360)) * 0.01745f;
    float spd = 0.8f + (random(10, 32) * 0.1f);
    stars[i] = {64.0f, 39.0f, cos(ang) * spd, sin(ang) * spd};
  }
}

// -------- MINI ARCADE GAME ("ROBO DODGER") --------
float playerY = 48.0f;
float playerVy = 0.0f;
bool playerOnGround = true;
struct Obstacle {
  float x;
  int type;
  bool passed;
  bool active;
};
const int MAX_OBS = 3;
Obstacle obs[MAX_OBS];
int gameScore = 0;
bool gameOver = false;
bool newBest = false;
unsigned long gameOverMs = 0;
unsigned long nextSpawnMs = 0;
unsigned long gameFlashGreenUntil = 0;

void resetGame() {
  playerY = 48.0f;
  playerVy = 0.0f;
  playerOnGround = true;
  gameScore = 0;
  gameOver = false;
  newBest = false;
  nextSpawnMs = millis() + 900;
  for (int i = 0; i < MAX_OBS; i++) obs[i].active = false;
}

void triggerJump() {
  if (gameOver) {
    if (millis() - gameOverMs > 700) {
      resetGame();
      startSweep(500, 1100, 6, 12);
    }
    return;
  }
  if (playerOnGround) {
    playerVy = -5.1f;
    playerOnGround = false;
    startSweep(420, 1050, 5, 14);
  }
}

// -------- FOCUS TIMER HELPERS --------
void resetFocusPreset() {
  focusRunning = false;
  focusElapsedMs = 0;
  if (focusPreset == 0)      { focusTotalSec = 1500; focusRemainMs = 1500000UL; }
  else if (focusPreset == 1) { focusTotalSec = 300;  focusRemainMs = 300000UL;  }
  else                       { focusTotalSec = 0;    focusRemainMs = 0;         }
}

// -------- OLED PRIMITIVES --------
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
  display.setCursor(3, 4);
  display.print(statusText);

  drawMiniHeart(93, 4, now < heartPulseUntil);
  display.setCursor(104, 4);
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

void drawSadPuppyEye(int cx, int cy, bool leftSide) {
  display.fillRoundRect(cx - 13, cy - 10, 26, 22, 7, SSD1306_WHITE);
  if (leftSide) {
    display.fillTriangle(cx - 14, cy - 12, cx + 14, cy - 12, cx - 14, cy - 2, SSD1306_BLACK);
  } else {
    display.fillTriangle(cx - 14, cy - 12, cx + 14, cy - 12, cx + 14, cy - 2, SSD1306_BLACK);
  }
  display.fillCircle(cx, cy + 3, 4, SSD1306_BLACK);
  display.fillCircle(cx - 1, cy + 2, 1, SSD1306_WHITE);
}

void drawBlushCheeks() {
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

void drawSunglasses(int yTop, int gleamOffset) {
  display.fillRect(16, yTop + 3, 96, 4, SSD1306_WHITE);
  display.fillRoundRect(22, yTop, 36, 20, 4, SSD1306_WHITE);
  display.fillRoundRect(70, yTop, 36, 20, 4, SSD1306_WHITE);
  display.fillRoundRect(25, yTop + 3, 30, 14, 2, SSD1306_BLACK);
  display.fillRoundRect(73, yTop + 3, 30, 14, 2, SSD1306_BLACK);
  if (gleamOffset >= 0 && gleamOffset < 36) {
    int gx1 = 26 + gleamOffset;
    if (gx1 < 54) display.drawLine(gx1, yTop + 15, gx1 + 5, yTop + 4, SSD1306_WHITE);
    int gx2 = 74 + gleamOffset;
    if (gx2 < 102) display.drawLine(gx2, yTop + 15, gx2 + 5, yTop + 4, SSD1306_WHITE);
  }
}

void updateAndDrawWarpStars() {
  for (int i = 0; i < NUM_STARS; i++) {
    stars[i].x += stars[i].vx;
    stars[i].y += stars[i].vy;
    if (stars[i].x < 2 || stars[i].x > 125 || stars[i].y < 17 || stars[i].y > 62) {
      float ang = (random(0, 360)) * 0.01745f;
      float spd = 1.0f + (random(10, 32) * 0.1f);
      stars[i] = {64.0f, 39.0f, cos(ang) * spd, sin(ang) * spd};
    }
    int px = (int)stars[i].x;
    int py = (int)stars[i].y;
    display.drawLine(px, py, px - (int)(stars[i].vx * 1.4f), py - (int)(stars[i].vy * 1.4f), SSD1306_WHITE);
  }
}

// -------- PET AWARD & SAVE HELPERS --------
void grantLove(int xpGain) {
  loveCount++;
  petXP += xpGain;
  if (petXP >= petLevel * 5) {
    petXP = 0;
    petLevel++;
    levelUpUntil = millis() + 2600;
    resetStars();
    startMelody(MEL_LEVELUP, 5);
  }
  prefsDirty = true;
}

void saveProgressIfNeeded(unsigned long now) {
  if (!prefsDirty) return;
  if (now - lastSaveMs < 10000) return;
  lastSaveMs = now;
  prefsDirty = false;
  prefs.putInt("love", loveCount);
  prefs.putInt("best", highScore);
  prefs.putInt("lvl", petLevel);
  prefs.putInt("xp", petXP);
}

// -------- SCENE RENDERERS --------
void renderBootIntro() {
  if (!oledReady) return;
  resetStars();
  for (int step = 0; step <= 18; step++) {
    updateSound(millis());
    display.clearDisplay();
    drawTopBar("BOOTING PET", 0);
    updateAndDrawWarpStars();
    int h = 4 + (step * 24) / 18;
    drawNormalEye(40, 39, 28, h, false);
    drawNormalEye(88, 39, 28, h, false);
    display.display();
    delay(24);
  }
}

void renderModeBanner(unsigned long now) {
  setRainbowRGB((now / 5) & 255, 220);
  if (!oledReady) return;
  display.fillRoundRect(8, 12, 112, 42, 7, SSD1306_WHITE);
  display.fillRoundRect(11, 15, 106, 36, 5, SSD1306_BLACK);
  display.setTextColor(SSD1306_WHITE);
  display.setTextSize(1);
  display.setCursor(32, 21);
  display.print("SWITCHED TO:");
  display.setCursor(16, 36);
  if (currentMode == MODE_PET)     display.print("1. ROBO PET");
  if (currentMode == MODE_SCANNER) display.print("2. IR SCANNER");
  if (currentMode == MODE_LDRLAB)  display.print("3. LDR LIGHT LAB");
  if (currentMode == MODE_MATRIX)  display.print("4. CYBER MATRIX");
  if (currentMode == MODE_GAME)    display.print("5. ROBO DODGER!");
  if (currentMode == MODE_CLOCK)   display.print("6. ROBO CLOCK");
  if (currentMode == MODE_FOCUS)   display.print("7. FOCUS TIMER");
  if (currentMode == MODE_SIGN)    display.print("8. WIFI & SIGN");
}

void renderDanceScene(unsigned long now) {
  setRainbowRGB((now / 5) & 255, 255);
  if (!oledReady) return;
  drawTopBar("JUKEBOX!!", now);

  int bobX = (int)(sin(now * 0.015) * 4.0);
  int bobY = abs((int)(sin(now * 0.030) * 3.0));
  // Cute pixel headphones band & ear cups
  display.drawCircle(64 + bobX, 39 - bobY, 22, SSD1306_WHITE);
  display.fillRect(36 + bobX, 40 - bobY, 56, 23, SSD1306_BLACK);
  display.fillRoundRect(16 + bobX, 31 - bobY, 7, 16, 2, SSD1306_WHITE);
  display.fillRoundRect(105 + bobX, 31 - bobY, 7, 16, 2, SSD1306_WHITE);

  drawHappyEye(44 + bobX, 39 - bobY);
  drawHappyEye(84 + bobX, 39 - bobY);
  drawCuteMouth(64 + bobX, 52 - bobY, ((now / 160) % 2) == 0);

  // Floating music notes on left & right
  int ny1 = 56 - ((now / 26) % 34);
  int ny2 = 56 - (((now / 26) + 17) % 34);
  display.fillCircle(8, ny1, 2, SSD1306_WHITE);
  display.drawLine(10, ny1, 10, ny1 - 6, SSD1306_WHITE);
  display.fillCircle(118, ny2, 2, SSD1306_WHITE);
  display.drawLine(120, ny2, 120, ny2 - 6, SSD1306_WHITE);
}

void renderLevelUpScene(unsigned long now) {
  setRainbowRGB((now / 3) & 255, 255);
  if (!oledReady) return;
  drawTopBar("LEVEL UP!!", now);
  updateAndDrawWarpStars();
  display.fillRoundRect(24, 24, 80, 30, 6, SSD1306_BLACK);
  display.drawRoundRect(24, 24, 80, 30, 6, SSD1306_WHITE);
  display.setTextSize(2);
  display.setCursor(36, 32);
  display.print("LV ");
  display.print(petLevel);
}

void renderSwagScene(unsigned long now) {
  setRainbowRGB(((now / 8) + 128) & 255, 230);
  if (!oledReady) return;
  drawTopBar("DEAL WITH IT!", now);
  unsigned long el = now - swagStartMs;
  drawNormalEye(40, 41, 26, 22, false);
  drawNormalEye(88, 41, 26, 22, false);

  int glassesY = 16 + (int)(el / 16);
  if (glassesY > 30) glassesY = 30;
  int gleam = (glassesY == 30) ? (int)(((el - 224) / 14) % 45) : -1;
  drawSunglasses(glassesY, gleam);
  display.drawLine(56, 56, 66, 56, SSD1306_WHITE);
  display.drawLine(66, 56, 72, 53, SSD1306_WHITE);
}

void renderPurrScene(unsigned long now) {
  uint8_t pulse = 130 + (uint8_t)(sin(now * 0.018) * 110.0);
  setRGB(pulse, 45, 25);
  if (!oledReady) return;
  drawTopBar("PURRRRR.. ♥", now);
  int vibX = ((now / 45) % 2) ? 1 : -1;
  drawHappyEye(40 + vibX, 41);
  drawHappyEye(88 + vibX, 41);
  drawBlushCheeks();
  drawCuteMouth(64, 53, false);
  for (int i = 0; i < 4; i++) {
    int hx = 10 + i * 32;
    int hy = 57 - (((now / 26) + i * 11) % 37);
    drawMiniHeart(hx, hy, true);
  }
}

void renderPartyScene(unsigned long now) {
  setRainbowRGB((now / 4) & 255, 255);
  if (!oledReady) return;
  drawTopBar("PARTY!! :D", now);
  updateAndDrawWarpStars();
  int bounce = (int)(sin(now * 0.020) * 5.0);
  if ((now / 150) % 2 == 0) {
    drawHappyEye(40, 39 + bounce);
    drawHappyEye(88, 39 - bounce);
  } else {
    drawStar(40, 39 + bounce, 12);
    drawStar(88, 39 - bounce, 12);
  }
  drawCuteMouth(64, 52 + (bounce / 2), true);
}

void renderTreatScene(unsigned long now) {
  setRainbowRGB((now / 6) & 255, 255);
  if (!oledReady) return;
  drawTopBar("YUM! TREAT!", now);
  unsigned long elapsed = now - treatStartMs;

  if (elapsed < 340) {
    int arm = 10 + ((elapsed / 70) % 4);
    drawStar(40, 38, arm);
    drawStar(88, 38, arm);
    drawCuteMouth(64, 53, true);
  } else {
    int bounce = (int)(sin(now * 0.022) * 2.0);
    for (int t = 0; t < 3; t++) {
      display.drawLine(28, 30 + t + bounce, 46, 39 + t + bounce, SSD1306_WHITE);
      display.drawLine(28, 48 + t + bounce, 46, 39 + t + bounce, SSD1306_WHITE);
      display.drawLine(100, 30 + t + bounce, 82, 39 + t + bounce, SSD1306_WHITE);
      display.drawLine(100, 48 + t + bounce, 82, 39 + t + bounce, SSD1306_WHITE);
    }
    bool chomp = ((now / 140) % 2) == 0;
    drawCuteMouth(64, 51, chomp);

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
  int glow = 18 + (int)(sin(now * 0.0028) * 14.0);
  setRGB(0, 0, glow);
  if (!oledReady) return;

  drawTopBar("SLEEPY.. Zzz", now);
  int breath = (int)(sin(now * 0.0028) * 2.0);
  drawSleepEye(40, 42 + breath);
  drawSleepEye(88, 42 + breath);

  // Cute expanding/shrinking snore bubble!
  int bubR = 2 + (int)((sin(now * 0.0035) + 1.0) * 2.5);
  display.drawCircle(69, 53, bubR, SSD1306_WHITE);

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

void triggerNextSwagOrTrick() {
  nextSwagCycle = (nextSwagCycle + 1) % 4;
  if (nextSwagCycle == 0) {
    swagStartMs = millis();
    swagUntil = swagStartMs + 2800;
    startMelody(MEL_SWAG, 5);
  } else if (nextSwagCycle == 1) {
    curTrick = TRICK_LASER;
    trickStartMs = millis();
    trickEndMs = trickStartMs + 2200;
    startSweep(2200, 280, 12, 16);
  } else if (nextSwagCycle == 2) {
    curTrick = TRICK_LOVE;
    trickStartMs = millis();
    trickEndMs = trickStartMs + 2400;
    startDroidChat(5);
  } else {
    curTrick = TRICK_DROID;
    trickStartMs = millis();
    trickEndMs = trickStartMs + 2200;
    startDroidChat(8);
  }
}

void renderIdleOrTrick(unsigned long now) {
  if (curTrick != TRICK_NONE && now >= trickEndMs) {
    curTrick = TRICK_NONE;
    nextTrickMs = now + random(6000, 10500);
  }

  if (curTrick == TRICK_NONE && now >= nextTrickMs) {
    int pick = random(1, 9);
    curTrick = (IdleTrick)pick;
    trickStartMs = now;
    trickEndMs = now + 2300;
    if (curTrick == TRICK_WINK)   startMelody(MEL_WINK, 2);
    if (curTrick == TRICK_SWAG) {
      curTrick = TRICK_NONE;
      swagStartMs = now;
      swagUntil = now + 2600;
      startMelody(MEL_SWAG, 5);
      return;
    }
    if (curTrick == TRICK_LASER)  startSweep(2100, 320, 12, 15);
    if (curTrick == TRICK_DROID)  startDroidChat(6);
  }

  if (curTrick == TRICK_WINK) {
    drawTopBar("WINK ;)", now);
    drawHappyEye(40, 40);
    drawNormalEye(88, 39, 30, 28, false);
    drawCuteMouth(64, 54, false);
    setRGB(0, 220, 255);
    return;
  }

  if (curTrick == TRICK_LOVE) {
    drawTopBar("LOVE U! <3", now);
    int r = ((now / 260) % 2 == 0) ? 7 : 6;
    drawBigHeart(40, 40, r);
    drawBigHeart(88, 40, r);
    drawBlushCheeks();
    uint8_t glow = 160 + (uint8_t)(sin(now * 0.012) * 80.0);
    setRGB(glow, 10, 90);
    return;
  }

  if (curTrick == TRICK_CURIOUS) {
    drawTopBar("SCANNING...", now);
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
    int mouthR = (el < 1150) ? (2 + (el * 6) / 1150) : (8 - ((el - 1150) * 6) / 1150);
    if (mouthR < 2) mouthR = 2;
    drawSleepEye(40, 38);
    drawSleepEye(88, 38);
    display.fillCircle(64, 53, mouthR, SSD1306_WHITE);
    setRGB(40, 120, 255);
    return;
  }

  if (curTrick == TRICK_LASER) {
    drawTopBar("PEW PEW!!", now);
    int sweepX = (int)(sin((now - trickStartMs) * 0.014) * 20.0);
    drawNormalEye(40, 34, 24, 14, false);
    drawNormalEye(88, 34, 24, 14, false);
    for (int t = -1; t <= 1; t++) {
      display.drawLine(40 + t, 40, 40 + sweepX + t, 63, SSD1306_WHITE);
      display.drawLine(88 + t, 40, 88 + sweepX + t, 63, SSD1306_WHITE);
    }
    setRGB(255, 20, 0);
    return;
  }

  if (curTrick == TRICK_DROID) {
    drawTopBar("BEEP BOOP!", now);
    int talk = ((now / 70) % 2);
    drawNormalEye(40, 37, 26, 26, false);
    drawNormalEye(88, 37, 26, 26, false);
    if (talk) {
      display.fillRoundRect(50, 52, 28, 7, 3, SSD1306_WHITE);
    } else {
      display.fillRoundRect(54, 54, 20, 4, 2, SSD1306_WHITE);
    }
    setRainbowRGB((now / 4) & 255, 220);
    return;
  }

  if (hunger < 25.0f) {
    drawTopBar("FEED ME! :(", now);
    int shake = ((now / 200) % 2) ? 1 : 0;
    drawSadPuppyEye(40 + shake, 39, true);
    drawSadPuppyEye(88 + shake, 39, false);
    display.drawLine(58, 56, 64, 53, SSD1306_WHITE);
    display.drawLine(64, 53, 70, 56, SSD1306_WHITE);
    setRGB(255, 90, 0);
    return;
  }

  char titleBuf[18];
  snprintf(titleBuf, sizeof(titleBuf), "ROBO PET L%d", petLevel);
  drawTopBar(titleBuf, now);

  if (now >= nextLookMs) {
    nextLookMs = now + random(1500, 3200);
    int r = random(0, 5);
    if (r == 0)      { targetLookX = -7; targetLookY = 0; }
    else if (r == 1) { targetLookX =  7; targetLookY = 0; }
    else if (r == 2) { targetLookX = -4; targetLookY = -3; }
    else if (r == 3) { targetLookX =  4; targetLookY =  3; }
    else             { targetLookX =  0; targetLookY =  0; }
  }

  curLookX += (targetLookX - curLookX) * 0.24f;
  curLookY += (targetLookY - curLookY) * 0.24f;

  bool blinking = (now < blinkEndMs);
  if (!blinking && now >= nextBlinkMs) {
    blinkEndMs = now + 130;
    if (doubleBlinkPending > 0) {
      doubleBlinkPending--;
      nextBlinkMs = now + 260;
    } else {
      if (random(0, 4) == 0) doubleBlinkPending = 1;
      nextBlinkMs = now + random(2400, 4500);
    }
  }

  int wL = 28 - (curLookX < -2 ? 3 : 0);
  int wR = 28 - (curLookX >  2 ? 3 : 0);
  int h  = 26 + (int)(sin(now * 0.003) * 1.5);

  drawNormalEye(40 + (int)curLookX, 39 + (int)curLookY, wL, h, blinking);
  drawNormalEye(88 + (int)curLookX, 39 + (int)curLookY, wR, h, blinking);
  setRGB(0, 180, 255);
}

// -------- MODE 2: IR SENSOR SCANNER --------
void renderScannerMode(unsigned long now) {
  int rawIr = digitalRead(IR_PIN);
  bool detected = (rawIr == IR_DETECTED);

  for (int i = 0; i < SCOPE_LEN - 1; i++) scopeHist[i] = scopeHist[i + 1];
  scopeHist[SCOPE_LEN - 1] = detected ? 1 : 0;

  if (scanAlarmActive && now >= scanAlarmUntil && !detected) scanAlarmActive = false;

  if (scanSubMode == 2 && scanAlarmActive) {
    if ((now / 110) % 2 == 0) setRGB(255, 0, 0);
    else setRGB(0, 40, 255);
  } else if (detected) {
    setRGB(255, 45, 0);
  } else {
    setRGB(0, 180, 75);
  }

  if (!oledReady) return;

  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);
  display.setCursor(3, 4);
  if (scanSubMode == 0)      display.print("IR RADAR");
  else if (scanSubMode == 1) display.print("IR SCOPE");
  else                       display.print("TRIPWIRE");

  display.setCursor(62, 4);
  display.print("D19:");
  display.print(rawIr);
  display.print(scanMute ? " MUTE" : " SFX");
  display.drawLine(0, 15, 127, 15, SSD1306_WHITE);

  if (scanSubMode == 0) {
    const int cx = 29, cy = 39, r = 21;
    display.drawCircle(cx, cy, r, SSD1306_WHITE);
    display.drawCircle(cx, cy, 11, SSD1306_WHITE);
    display.drawLine(cx - r, cy, cx + r, cy, SSD1306_WHITE);
    display.drawLine(cx, cy - r, cx, cy + r, SSD1306_WHITE);

    scanAngle += 0.14f;
    display.drawLine(cx, cy, cx + (int)(cos(scanAngle) * (r - 1)), cy + (int)(sin(scanAngle) * (r - 1)), SSD1306_WHITE);

    if (detected) {
      int pulseR = 3 + ((now / 120) % 3);
      display.fillCircle(cx + 7, cy - 6, pulseR, SSD1306_WHITE);
      display.drawRect(cx + 1, cy - 12, 13, 13, SSD1306_WHITE);
    }

    display.setCursor(55, 19);
    display.print(detected ? "OBJ: DETECT!" : "OBJ: CLEAR");
    display.setCursor(55, 30);
    display.print("PIN: ");
    display.print(rawIr ? "HIGH(1)" : "LOW(0)");

    float secVal = detected ? ((now - irActiveSince) / 1000.0f) : (scanLastDurMs / 1000.0f);
    display.setCursor(55, 41);
    display.print(detected ? "HOLD:" : "LAST:");
    display.print(secVal, 1);
    display.print("s");

    display.setCursor(55, 52);
    display.print("HITS:");
    display.print(scanHits);
    display.print(" Tap>");
  } else if (scanSubMode == 1) {
    const int yHigh = 24, yLow = 46;
    display.drawLine(4, yHigh, 6, yHigh, SSD1306_WHITE);
    display.drawLine(4, yLow, 6, yLow, SSD1306_WHITE);
    for (int i = 1; i < SCOPE_LEN; i++) {
      int x0 = 4 + (i - 1), x1 = 4 + i;
      int y0 = scopeHist[i - 1] ? yHigh : yLow;
      int y1 = scopeHist[i] ? yHigh : yLow;
      display.drawLine(x0, y0, x1, y0, SSD1306_WHITE);
      if (y0 != y1) display.drawLine(x1, y0, x1, y1, SSD1306_WHITE);
    }
    display.setCursor(4, 53);
    display.print(detected ? "DETECTED!  " : "CLEAR      ");
    display.setCursor(78, 53);
    display.print("HITS:");
    display.print(scanHits);
  } else {
    if (scanAlarmActive) {
      if ((now / 150) % 2 == 0) {
        display.fillRoundRect(6, 20, 116, 24, 5, SSD1306_WHITE);
        display.setTextColor(SSD1306_BLACK);
      } else {
        display.drawRoundRect(6, 20, 116, 24, 5, SSD1306_WHITE);
        display.setTextColor(SSD1306_WHITE);
      }
      display.setTextSize(2);
      display.setCursor(16, 25);
      display.print("INTRUDER!");
      display.setTextColor(SSD1306_WHITE);
      display.setTextSize(1);
      display.setCursor(8, 51);
      display.print("Hits:"); display.print(scanHits);
      display.print("  2xTap=Reset");
    } else {
      int lineY = 20 + (int)((sin(now * 0.005) + 1.0) * 14.0);
      display.drawRect(6, 19, 116, 31, SSD1306_WHITE);
      display.drawLine(8, lineY, 119, lineY, SSD1306_WHITE);
      display.setCursor(18, 31);
      display.print("ARMED - GUARDING");
      display.setCursor(8, 54);
      display.print("Hits:"); display.print(scanHits);
      display.print("  2xTap=Mute");
    }
  }
}

// -------- MODE 3: LDR LIGHT LAB --------
void renderLdrLabMode(unsigned long now) {
  int rawLdr = digitalRead(LDR_PIN);
  bool isDark = (rawLdr == LDR_DARK_STATE);
  bool isBright = !isDark;

  for (int i = 0; i < SCOPE_LEN - 1; i++) ldrScopeHist[i] = ldrScopeHist[i + 1];
  ldrScopeHist[SCOPE_LEN - 1] = isBright ? 1 : 0;

  if (ldrSubMode == 2) {
    if (isDark) {
      if (ldrLampColor == 0)      setRGB(255, 210, 145);
      else if (ldrLampColor == 1) setRGB(255, 130, 0);
      else if (ldrLampColor == 2) setRGB(0, 220, 255);
      else                        setRainbowRGB((now / 16) & 255, 255);
    } else {
      setRGB(0, 0, 0);
    }
  } else {
    if (isBright) setRGB(255, 175, 20);
    else          setRGB(15, 25, 170);
  }

  if (!oledReady) return;

  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);
  display.setCursor(3, 4);
  if (ldrSubMode == 0)      display.print("LIGHT SUN");
  else if (ldrSubMode == 1) display.print("LIGHT SCOPE");
  else                      display.print("SMART LAMP");

  display.setCursor(74, 4);
  display.print("D34:");
  display.print(rawLdr);
  if (ldrSubMode == 2) {
    const char* cNames[] = {" WRM", " GLD", " CYN", " RNB"};
    display.print(cNames[ldrLampColor]);
  } else {
    display.print(ldrMute ? " M" : " S");
  }
  display.drawLine(0, 15, 127, 15, SSD1306_WHITE);

  if (ldrSubMode == 0) {
    const int cx = 27, cy = 39;
    if (isBright) {
      display.fillCircle(cx, cy, 8, SSD1306_WHITE);
      float rot = now * 0.0025f;
      for (int i = 0; i < 8; i++) {
        float a = rot + i * 0.7854f;
        display.drawLine(cx + (int)(cos(a) * 11), cy + (int)(sin(a) * 11),
                         cx + (int)(cos(a) * 17), cy + (int)(sin(a) * 17), SSD1306_WHITE);
      }
    } else {
      display.fillCircle(cx, cy, 12, SSD1306_WHITE);
      display.fillCircle(cx + 5, cy - 3, 10, SSD1306_BLACK);
      if ((now / 300) % 2 == 0) display.drawPixel(10, 24, SSD1306_WHITE);
      else display.drawPixel(45, 25, SSD1306_WHITE);
      display.drawPixel(13, 52, SSD1306_WHITE);
      display.drawPixel(42, 54, SSD1306_WHITE);
    }
    display.setCursor(52, 19);
    display.print(isBright ? "SKY: BRIGHT!" : "SKY: DARK!");
    display.setCursor(52, 30);
    display.print("PIN: ");
    display.print(rawLdr ? "HIGH(1)" : "LOW(0)");
    float secNow = (now - ldrStateStartMs) / 1000.0f;
    display.setCursor(52, 41);
    display.print(isBright ? "DAY: " : "DRK: ");
    display.print(secNow, 1);
    display.print("s");
    display.setCursor(52, 52);
    display.print("FLIPS:");
    display.print(ldrFlips);
    display.print(" >");
  } else if (ldrSubMode == 1) {
    const int yBright = 23, yDark = 45;
    display.drawLine(4, yBright, 6, yBright, SSD1306_WHITE);
    display.drawLine(4, yDark, 6, yDark, SSD1306_WHITE);
    for (int i = 1; i < SCOPE_LEN; i++) {
      int x0 = 4 + (i - 1), x1 = 4 + i;
      int y0 = ldrScopeHist[i - 1] ? yBright : yDark;
      int y1 = ldrScopeHist[i] ? yBright : yDark;
      display.drawLine(x0, y0, x1, y0, SSD1306_WHITE);
      if (y0 != y1) display.drawLine(x1, y0, x1, y1, SSD1306_WHITE);
    }
    display.setCursor(4, 53);
    if (ldrLastDurMs >= 1000) {
      display.print("LAST:"); display.print(ldrLastDurMs / 1000.0f, 1); display.print("s");
    } else {
      display.print("LAST:"); display.print(ldrLastDurMs); display.print("ms");
    }
    display.setCursor(74, 53);
    if (ldrBpm > 0) { display.print("BPM:"); display.print(ldrBpm); }
    else            { display.print("FLIPS:"); display.print(ldrFlips); }
  } else {
    display.fillRect(10, 56, 26, 4, SSD1306_WHITE);
    display.drawLine(22, 56, 16, 36, SSD1306_WHITE);
    display.drawLine(16, 36, 30, 24, SSD1306_WHITE);
    display.fillTriangle(24, 32, 36, 21, 44, 32, SSD1306_WHITE);
    if (isDark) {
      int flick = ((now / 150) % 2);
      display.drawLine(28, 35, 22, 51 + flick, SSD1306_WHITE);
      display.drawLine(34, 35, 34, 53 - flick, SSD1306_WHITE);
      display.drawLine(40, 35, 46, 51 + flick, SSD1306_WHITE);
    }
    if (isDark) {
      display.fillRoundRect(54, 19, 68, 15, 3, SSD1306_WHITE);
      display.setTextColor(SSD1306_BLACK);
      display.setCursor(62, 23);
      display.print("LAMP: ON!");
      display.setTextColor(SSD1306_WHITE);
    } else {
      display.drawRoundRect(54, 19, 68, 15, 3, SSD1306_WHITE);
      display.setCursor(62, 23);
      display.print("STANDBY");
    }
    display.setCursor(54, 39);
    display.print("MODE: ");
    const char* fullNames[] = {"WARM", "GOLD", "CYAN", "RNBW"};
    display.print(fullNames[ldrLampColor]);
    display.setCursor(54, 51);
    display.print("2xTap=Color");
  }
}

// -------- MODE 4: CYBER MATRIX --------
void renderMatrixMode(unsigned long now) {
  setRainbowRGB((now / 15) & 255, 190);
  if (!oledReady) return;

  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);
  display.setCursor(3, 4);
  display.print("CYBER MATRIX");
  display.setCursor(82, 4);
  display.print("WAVE=PING");
  display.drawLine(0, 15, 127, 15, SSD1306_WHITE);

  for (int c = 0; c < MATRIX_COLS; c++) {
    matrixY[c] += matrixSpeed[c];
    if (matrixY[c] - matrixLen[c] * 6 > 64) {
      matrixY[c] = 16;
      matrixSpeed[c] = random(1, 4);
      matrixLen[c] = random(3, 7);
    }
    int cx = 2 + c * 6;
    for (int k = 0; k < matrixLen[c]; k++) {
      int py = matrixY[c] - k * 5;
      if (py >= 17 && py <= 61) {
        if (k == 0) {
          display.fillRect(cx, py, 3, 4, SSD1306_WHITE);
        } else {
          display.drawPixel(cx + 1, py + 1, SSD1306_WHITE);
          if (k < 3) display.drawPixel(cx + 1, py + 3, SSD1306_WHITE);
        }
      }
    }
  }

  for (int b = 0; b < 8; b++) {
    int bh = 4 + (int)((sin(now * 0.012 + b * 0.9) + 1.0) * 6.0);
    display.fillRect(4 + b * 4, 63 - bh, 2, bh, SSD1306_WHITE);
  }

  if (shockActive) {
    unsigned long el = now - shockStartMs;
    int r = (int)(el / 10);
    if (r > 70) {
      shockActive = false;
    } else {
      display.drawCircle(64, 39, r, SSD1306_WHITE);
      if (r > 6) display.drawCircle(64, 39, r - 6, SSD1306_WHITE);
      setRGB(255, 255, 255);
    }
  }
}

// -------- MODE 5: ROBO DODGER GAME --------
void renderGameMode(unsigned long now) {
  if (oledReady) {
    display.setTextSize(1);
    display.setTextColor(SSD1306_WHITE);
    display.setCursor(3, 3);
    display.print("SCORE:");
    display.print(gameScore);
    display.setCursor(74, 3);
    display.print("BEST:");
    display.print(highScore);
    display.drawLine(0, 13, 127, 13, SSD1306_WHITE);
  }

  if (gameOver) {
    setRGB(255, 0, 0);
    if (!oledReady) return;
    display.fillRoundRect(16, 18, 96, 40, 5, SSD1306_BLACK);
    display.drawRoundRect(16, 18, 96, 40, 5, SSD1306_WHITE);
    display.setCursor(34, 23);
    display.print(newBest ? "NEW BEST!!" : "GAME OVER!");
    display.setCursor(26, 35);
    display.print("Score: ");
    display.print(gameScore);
    display.setCursor(22, 47);
    display.print("Tap/Wave=Retry");
    return;
  }

  if (!playerOnGround) {
    playerY += playerVy;
    playerVy += 0.42f;
    if (playerY >= 48.0f) {
      playerY = 48.0f;
      playerVy = 0.0f;
      playerOnGround = true;
    }
  }

  float speed = 2.5f + min(3.2f, gameScore * 0.12f);

  if (now >= nextSpawnMs) {
    for (int i = 0; i < MAX_OBS; i++) {
      if (!obs[i].active) {
        obs[i] = {128.0f, (int)random(0, 3), false, true};
        nextSpawnMs = now + random(850, 1550) - min(400, gameScore * 12);
        break;
      }
    }
  }

  int px = 16, py = (int)playerY;
  for (int i = 0; i < MAX_OBS; i++) {
    if (!obs[i].active) continue;
    obs[i].x -= speed;

    int ox = (int)obs[i].x;
    int oy = (obs[i].type == 2) ? 35 : (obs[i].type == 1 ? 45 : 50);
    int ow = (obs[i].type == 2) ? 10 : 7;
    int oh = (obs[i].type == 2) ? 6  : (60 - oy);

    if (px + 10 > ox + 1 && px + 2 < ox + ow - 1 &&
        py + 11 > oy + 1 && py + 1 < oy + oh - 1) {
      gameOver = true;
      gameOverMs = now;
      if (gameScore > highScore) {
        highScore = gameScore;
        newBest = true;
        prefsDirty = true;
      }
      startMelody(MEL_GAMEOVER, 4);
    }

    if (!obs[i].passed && ox + ow < px) {
      obs[i].passed = true;
      gameScore++;
      gameFlashGreenUntil = now + 160;
      startSweep(1100, 1700, 3, 18);
    }
    if (obs[i].x < -15) obs[i].active = false;
  }

  if (now < gameFlashGreenUntil) setRGB(0, 255, 60);
  else setRGB(0, 110, 255);

  if (!oledReady) return;

  display.drawLine(0, 60, 127, 60, SSD1306_WHITE);
  int scroll = (int)(now / 35) % 16;
  for (int gx = -scroll; gx < 128; gx += 16) display.drawLine(gx, 62, gx + 6, 62, SSD1306_WHITE);
  for (int s = 0; s < 5; s++) {
    int sx = 127 - (((now / 45) + s * 29) % 128);
    display.drawPixel(sx, 16 + s * 7, SSD1306_WHITE);
  }

  for (int i = 0; i < MAX_OBS; i++) {
    if (!obs[i].active) continue;
    int ox = (int)obs[i].x;
    if (obs[i].type == 2) {
      display.fillRoundRect(ox, 36, 10, 5, 2, SSD1306_WHITE);
      display.fillRect(ox + 3, 34, 4, 2, SSD1306_WHITE);
    } else {
      int oy = (obs[i].type == 1) ? 45 : 50;
      display.fillTriangle(ox, 60, ox + 3, oy, ox + 7, 60, SSD1306_WHITE);
    }
  }

  display.fillRoundRect(px, py, 12, 10, 2, SSD1306_WHITE);
  display.fillRect(px + 3, py + 3, 2, 3, SSD1306_BLACK);
  display.fillRect(px + 8, py + 3, 2, 3, SSD1306_BLACK);
  if (playerOnGround) {
    bool leg = ((now / 90) % 2) == 0;
    display.drawLine(px + 3, py + 10, px + (leg ? 2 : 5), py + 12, SSD1306_WHITE);
    display.drawLine(px + 9, py + 10, px + (leg ? 10 : 7), py + 12, SSD1306_WHITE);
  }
}

// -------- MODE 6: ROBO DESK CLOCK --------
void renderClockMode(unsigned long now) {
  if (now < clockFlashUntil) {
    setRGB(255, 210, 120);
  } else if (isSleeping) {
    setRGB(0, 0, 14);
  } else {
    int breath = 35 + (int)((sin(now * 0.002) + 1.0) * 40.0);
    setRGB(0, breath, breath + 60);
  }

  if (!oledReady) return;

  time_t nowSec = time(nullptr);
  struct tm ti;
  localtime_r(&nowSec, &ti);

  int rawH = ti.tm_hour;
  int dispH = rawH;
  const char* ampm = (rawH >= 12) ? "PM" : "AM";
  if (!clockUse24H) {
    dispH = rawH % 12;
    if (dispH == 0) dispH = 12;
  }

  char dateBuf[16];
  strftime(dateBuf, sizeof(dateBuf), "%a %b %d", &ti);
  for (int i = 0; dateBuf[i]; i++) dateBuf[i] = toupper(dateBuf[i]);

  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);
  display.setCursor(3, 4);
  if (clockEditField == 1)      display.print("SET HOUR (+1)");
  else if (clockEditField == 2) display.print("SET MIN  (+1)");
  else                          display.print(dateBuf);

  display.setCursor(86, 4);
  if (clockEditField != 0)      display.print("2x=NEXT");
  else if (clockUse24H)         display.print("24H CLK");
  else                          display.print("12H CLK");
  display.drawLine(0, 15, 127, 15, SSD1306_WHITE);

  bool blinkOn = ((now / 500) % 2) == 0;
  bool hideHr  = (clockEditField == 1 && !blinkOn);
  bool hideMin = (clockEditField == 2 && !blinkOn);

  char hStr[4], mStr[4], sStr[4];
  snprintf(hStr, sizeof(hStr), "%02d", dispH);
  snprintf(mStr, sizeof(mStr), "%02d", ti.tm_min);
  snprintf(sStr, sizeof(sStr), "%02d", ti.tm_sec);

  if (clockFace == 0) {
    display.setTextSize(3);
    display.setCursor(5, 24);
    display.print(hideHr ? "  " : hStr);
    display.print((clockEditField == 0 && !blinkOn) ? " " : ":");
    display.print(hideMin ? "  " : mStr);

    display.setTextSize(1);
    display.setCursor(102, 21);
    display.print(clockUse24H ? "24H" : ampm);
    display.setTextSize(2);
    display.setCursor(100, 32);
    display.print(sStr);

    display.drawRect(4, 55, 120, 6, SSD1306_WHITE);
    display.fillRect(6, 57, (ti.tm_sec * 116) / 59, 2, SSD1306_WHITE);
  } else if (clockFace == 1) {
    display.drawRoundRect(3, 19, 44, 41, 6, SSD1306_WHITE);
    bool petBlink = ((now % 3200) < 140);
    int lookX = (int)(sin(now * 0.0018) * 3.0);
    if (isSleeping) {
      display.drawLine(10, 36, 18, 36, SSD1306_WHITE);
      display.drawLine(30, 36, 38, 36, SSD1306_WHITE);
    } else {
      drawNormalEye(16 + lookX, 35, 10, 13, petBlink);
      drawNormalEye(34 + lookX, 35, 10, 13, petBlink);
    }
    drawCuteMouth(25, 51, false);

    display.setTextSize(2);
    display.setCursor(54, 23);
    display.print(hideHr ? "  " : hStr);
    display.print((clockEditField == 0 && !blinkOn) ? " " : ":");
    display.print(hideMin ? "  " : mStr);

    display.setTextSize(1);
    display.setCursor(56, 44);
    display.print(":");
    display.print(sStr);
    display.print(" ");
    if (!clockUse24H) display.print(ampm);

    display.drawRect(54, 55, 70, 5, SSD1306_WHITE);
    display.fillRect(56, 57, (ti.tm_sec * 66) / 59, 1, SSD1306_WHITE);
  } else {
    const int cx = 31, cy = 39, r = 21;
    display.drawCircle(cx, cy, r, SSD1306_WHITE);
    display.fillCircle(cx, cy, 2, SSD1306_WHITE);
    for (int i = 0; i < 12; i++) {
      float a = (i * 30.0f - 90.0f) * 0.0174533f;
      display.drawLine(cx + (int)(cos(a) * (r - 3)), cy + (int)(sin(a) * (r - 3)),
                       cx + (int)(cos(a) * r), cy + (int)(sin(a) * r), SSD1306_WHITE);
    }
    float hAng = (((rawH % 12) + ti.tm_min / 60.0f) * 30.0f - 90.0f) * 0.0174533f;
    float mAng = ((ti.tm_min + ti.tm_sec / 60.0f) * 6.0f - 90.0f) * 0.0174533f;
    float sAng = (ti.tm_sec * 6.0f - 90.0f) * 0.0174533f;

    display.drawLine(cx, cy, cx + (int)(cos(hAng) * 10), cy + (int)(sin(hAng) * 10), SSD1306_WHITE);
    display.drawLine(cx, cy, cx + (int)(cos(mAng) * 15), cy + (int)(sin(mAng) * 15), SSD1306_WHITE);
    display.drawLine(cx, cy, cx + (int)(cos(sAng) * 17), cy + (int)(sin(sAng) * 17), SSD1306_WHITE);

    display.setTextSize(2);
    display.setCursor(60, 23);
    display.print(hideHr ? "  " : hStr);
    display.print(":");
    display.print(hideMin ? "  " : mStr);

    display.setTextSize(1);
    display.setCursor(62, 44);
    display.print(":"); display.print(sStr);
    if (!clockUse24H) { display.print(" "); display.print(ampm); }
    display.setCursor(62, 54);
    display.print("Tap=Face");
  }
}

// -------- MODE 7: FOCUS POMODORO TIMER & STOPWATCH --------
void renderFocusMode(unsigned long now) {
  if (focusRunning) {
    unsigned long dt = now - focusLastTickMs;
    focusLastTickMs = now;
    if (focusPreset == 2) {
      focusElapsedMs += dt;
    } else {
      if (dt >= focusRemainMs) {
        focusRemainMs = 0;
        focusRunning = false;
        focusDoneUntil = now + 3500;
        startMelody(MEL_PARTY, 6);
      } else {
        focusRemainMs -= dt;
      }
    }
  } else {
    focusLastTickMs = now;
  }

  if (now < focusDoneUntil) setRainbowRGB((now / 4) & 255, 255);
  else if (focusRunning)    setRGB(0, 210, 90);
  else                      setRGB(255, 130, 0);

  if (!oledReady) return;

  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);
  display.setCursor(3, 4);
  if (focusPreset == 0)      display.print("FOCUS 25M");
  else if (focusPreset == 1) display.print("BREAK 5M");
  else                       display.print("STOPWATCH");

  display.setCursor(78, 4);
  if (now < focusDoneUntil)  display.print("DONE!!");
  else if (focusRunning)     display.print("RUNNING");
  else                       display.print("PAUSED");
  display.drawLine(0, 15, 127, 15, SSD1306_WHITE);

  unsigned long showSec = (focusPreset == 2) ? (focusElapsedMs / 1000UL) : ((focusRemainMs + 999UL) / 1000UL);
  int mins = showSec / 60;
  int secs = showSec % 60;
  char tStr[8];
  snprintf(tStr, sizeof(tStr), "%02d:%02d", min(99, mins), secs);

  display.setTextSize(3);
  display.setCursor(19, 22);
  display.print(tStr);

  if (focusPreset != 2 && focusTotalSec > 0) {
    display.drawRect(6, 51, 116, 6, SSD1306_WHITE);
    int w = (int)((showSec * 112UL) / focusTotalSec);
    display.fillRect(8, 53, w, 2, SSD1306_WHITE);
  } else {
    display.setTextSize(1);
    display.setCursor(12, 53);
    display.print("Tap/Wave=Run 2x=Rst");
  }
}

// -------- MODE 8: WI-FI REMOTE DESK SIGN & PET STATUS --------
void renderSignAndStatsMode(unsigned long now) {
  setRGB(120, 40, 255);
  if (!oledReady) return;

  if (signSubMode == 0) {
    display.setTextSize(1);
    display.setTextColor(SSD1306_WHITE);
    display.setCursor(3, 4);
    display.print("DESK SIGN");
    display.setCursor(66, 4);
    display.print("192.168.4.1");
    display.drawLine(0, 15, 127, 15, SSD1306_WHITE);

    // Animated border box
    display.drawRoundRect(3, 18, 122, 32, 5, SSD1306_WHITE);
    int msgLen = deskMsg.length();
    if (msgLen <= 9) {
      display.setTextSize(2);
      int cx = max(6, (128 - msgLen * 12) / 2);
      display.setCursor(cx, 27);
      display.print(deskMsg);
    } else if (msgLen <= 19) {
      display.setTextSize(1);
      int cx = max(6, (128 - msgLen * 6) / 2);
      display.setCursor(cx, 30);
      display.print(deskMsg);
    } else {
      display.setTextSize(1);
      display.setTextWrap(false);
      int totalW = msgLen * 6 + 40;
      int offset = (now / 40) % totalW;
      display.setCursor(124 - offset, 30);
      display.print(deskMsg);
      display.setTextWrap(true);
    }

    display.setTextSize(1);
    display.setCursor(4, 54);
    display.print("WiFi:");
    display.print(AP_SSID);
  } else {
    drawTopBar("PET STATUS", now);
    display.setTextSize(1);
    display.setTextColor(SSD1306_WHITE);
    display.setCursor(4, 19);
    display.print("LV:"); display.print(petLevel);
    display.print("  BEST:"); display.print(highScore);

    display.setCursor(4, 31);
    display.print("FOOD");
    display.drawRect(34, 31, 88, 7, SSD1306_WHITE);
    display.fillRect(36, 33, (int)((hunger / 100.0f) * 84.0f), 3, SSD1306_WHITE);

    display.setCursor(4, 42);
    display.print("ENGY");
    display.drawRect(34, 42, 88, 7, SSD1306_WHITE);
    display.fillRect(36, 44, (int)((energy / 100.0f) * 84.0f), 3, SSD1306_WHITE);

    display.setCursor(4, 54);
    display.print("WiFi: ");
    display.print(WiFi.softAPgetStationNum());
    display.print(" phone(s)");
  }
}

// -------- BUTTON & SENSOR HANDLERS --------
void switchMode(unsigned long now) {
  currentMode = (AppMode)((currentMode + 1) % MODE_COUNT);
  modeBannerUntil = now + 1100;
  curTrick = TRICK_NONE;
  isPurring = false;
  clockEditField = 0;
  if (currentMode == MODE_GAME) {
    isSleeping = false;
    resetGame();
  }
  if (currentMode == MODE_SCANNER) {
    isSleeping = false;
    scanAlarmActive = false;
  }
  if (currentMode == MODE_LDRLAB) {
    isSleeping = false;
    ldrInit = false;
  }
  startSweep(650, 1400, 6, 14);
}

void handleSingleTap(unsigned long now) {
  if (currentMode == MODE_PET) {
    grantLove(2);
    hunger = min(100.0f, hunger + 28.0f);
    heartPulseUntil = now + 450;
    curTrick = TRICK_NONE;
    if (loveCount % 5 == 0) {
      partyUntil = now + 2600;
      resetStars();
      startMelody(MEL_PARTY, 6);
    } else {
      treatStartMs = now;
      treatUntil = now + 1800;
      startMelody(MEL_TREAT, 4);
    }
  } else if (currentMode == MODE_SCANNER) {
    scanSubMode = (scanSubMode + 1) % 3;
    startSweep(800, 1250, 3, 12);
  } else if (currentMode == MODE_LDRLAB) {
    ldrSubMode = (ldrSubMode + 1) % 3;
    startSweep(900, 1350, 3, 12);
  } else if (currentMode == MODE_MATRIX) {
    shockActive = true;
    shockStartMs = now;
    startSweep(1500, 350, 10, 15);
  } else if (currentMode == MODE_CLOCK) {
    if (clockEditField == 1) {
      adjustClockStep(1, 0);
      startSweep(900, 1100, 2, 12);
    } else if (clockEditField == 2) {
      adjustClockStep(0, 1);
      startSweep(1100, 1300, 2, 12);
    } else {
      clockFace = (clockFace + 1) % 3;
      startSweep(800, 1250, 3, 12);
    }
  } else if (currentMode == MODE_FOCUS) {
    focusRunning = !focusRunning;
    focusLastTickMs = now;
    startSweep(focusRunning ? 700 : 1100, focusRunning ? 1200 : 600, 3, 14);
  } else if (currentMode == MODE_SIGN) {
    signSubMode = (signSubMode + 1) % 2;
    startSweep(850, 1200, 2, 12);
  }
}

void handleDoubleTap(unsigned long now) {
  if (currentMode == MODE_PET) {
    curTrick = TRICK_NONE;
    triggerNextSwagOrTrick();
  } else if (currentMode == MODE_SCANNER) {
    if (scanAlarmActive) {
      scanAlarmActive = false;
      scanHits = 0;
      stopSound();
    } else {
      scanHits = 0;
      scanMute = !scanMute;
      stopSound();
      if (!scanMute) startMelody(MEL_WINK, 2);
    }
  } else if (currentMode == MODE_LDRLAB) {
    if (ldrSubMode == 2) {
      ldrLampColor = (ldrLampColor + 1) % 4;
      startMelody(MEL_WINK, 2);
    } else {
      ldrFlips = 0;
      ldrBpm = 0;
      ldrMute = !ldrMute;
      stopSound();
      if (!ldrMute) startMelody(MEL_WINK, 2);
    }
  } else if (currentMode == MODE_CLOCK) {
    clockEditField = (clockEditField + 1) % 3;
    startMelody(MEL_WINK, 2);
  } else if (currentMode == MODE_FOCUS) {
    focusPreset = (focusPreset + 1) % 3;
    resetFocusPreset();
    startMelody(MEL_WINK, 2);
  } else {
    handleSingleTap(now);
  }
}

void updateButton(unsigned long now) {
  bool down = (digitalRead(BTN_PIN) == LOW);

  if (down && !btnWasDown) {
    if (now - btnDownMs > 30) {
      btnWasDown = true;
      btnDownMs = now;
      btnLongHandled = false;
      if (currentMode == MODE_GAME && now >= modeBannerUntil) {
        triggerJump();
      }
    }
  } else if (down && btnWasDown) {
    if (!btnLongHandled && (now - btnDownMs >= 650)) {
      btnLongHandled = true;
      pendingSingleTap = false;
      switchMode(now);
    }
  } else if (!down && btnWasDown) {
    btnWasDown = false;
    if (!btnLongHandled && (now - btnDownMs >= 30)) {
      if (currentMode != MODE_GAME) {
        if (pendingSingleTap && (now - lastTapUpMs <= 250)) {
          pendingSingleTap = false;
          handleDoubleTap(now);
        } else {
          pendingSingleTap = true;
          lastTapUpMs = now;
        }
      }
    }
  }

  if (pendingSingleTap && (now - lastTapUpMs > 250)) {
    pendingSingleTap = false;
    handleSingleTap(now);
  }
}

// -------- PHONE WEB DASHBOARD (HTML + REST API) --------
const char INDEX_HTML[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html>
<head>
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>RoboPet Remote</title>
<style>
  *{box-sizing:border-box;font-family:system-ui,-apple-system,sans-serif}
  body{margin:0;padding:14px;background:#0f172a;color:#f8fafc;max-width:520px;margin:auto}
  h1{font-size:20px;margin:0 0 10px;display:flex;justify-content:space-between;align-items:center}
  .pill{font-size:12px;background:#1e293b;border:1px solid #334155;padding:4px 9px;border-radius:99px;color:#38bdf8}
  .card{background:#1e293b;border:1px solid #334155;border-radius:12px;padding:12px;margin-bottom:12px}
  .title{font-size:12px;text-transform:uppercase;letter-spacing:.06em;color:#94a3b8;margin:0 0 8px;font-weight:700}
  .grid{display:grid;grid-template-columns:repeat(2,1fr);gap:8px}
  .grid3{display:grid;grid-template-columns:repeat(3,1fr);gap:7px}
  button{background:#334155;color:#f8fafc;border:0;border-radius:8px;padding:10px 6px;font-size:13px;font-weight:600;cursor:pointer}
  button:active{transform:scale(.97);background:#0284c7}
  button.pri{background:#0284c7}
  button.acc{background:#db2777}
  button.grn{background:#059669}
  .stats{display:flex;justify-content:space-between;font-size:13px;color:#cbd5e1;margin-bottom:6px}
  .row{display:flex;gap:8px;align-items:center}
  input[type=text]{flex:1;padding:9px;border-radius:8px;border:1px solid #475569;background:#0f172a;color:#fff;font-size:14px}
  input[type=color]{width:52px;height:38px;border:0;background:none;cursor:pointer}
</style>
</head>
<body>
  <h1>RoboPet Control <span id="modeBadge" class="pill">Loading...</span></h1>

  <div class="card">
    <div class="stats">
      <span>LV <b id="lv">1</b> | Hearts <b id="hearts">0</b></span>
      <span>Clock <b id="clk">--:--:--</b></span>
    </div>
    <div class="stats">
      <span>IR: <b id="ir">-</b> | LDR: <b id="ldr">-</b></span>
      <span>Best: <b id="best">0</b></span>
    </div>
    <button class="grn" style="width:100%" onclick="syncTime()">Sync Phone Time to Clock</button>
  </div>

  <div class="card">
    <div class="title">Switch Mode</div>
    <div class="grid">
      <button class="pri" onclick="api('/api/mode?m=0')">1. Robo Pet</button>
      <button onclick="api('/api/mode?m=1')">2. IR Scanner</button>
      <button onclick="api('/api/mode?m=2')">3. LDR Light Lab</button>
      <button onclick="api('/api/mode?m=3')">4. Cyber Matrix</button>
      <button onclick="api('/api/mode?m=4')">5. Robo Dodger</button>
      <button onclick="api('/api/mode?m=5')">6. Robo Clock</button>
      <button onclick="api('/api/mode?m=6')">7. Focus Timer</button>
      <button onclick="api('/api/mode?m=7')">8. Sign &amp; Stats</button>
    </div>
  </div>

  <div class="card">
    <div class="title">Remote Pet Puppeteer</div>
    <div class="grid3">
      <button class="acc" onclick="api('/api/act?a=treat')">Treat</button>
      <button class="acc" onclick="api('/api/act?a=happy')">Pet ^ ^</button>
      <button class="acc" onclick="api('/api/act?a=party')">Party!</button>
      <button onclick="api('/api/act?a=swag')">Shades</button>
      <button onclick="api('/api/act?a=laser')">Lasers</button>
      <button onclick="api('/api/act?a=love')">Hearts</button>
      <button onclick="api('/api/act?a=droid')">Droid</button>
      <button onclick="api('/api/act?a=dizzy')">Woozy</button>
      <button onclick="api('/api/act?a=yawn')">Yawn</button>
    </div>
  </div>

  <div class="card">
    <div class="title">Chiptune Jukebox (Buzzer + Dance)</div>
    <div class="grid3">
      <button onclick="api('/api/tune?t=mario')">Mario</button>
      <button onclick="api('/api/tune?t=starwars')">Star Wars</button>
      <button onclick="api('/api/tune?t=tetris')">Tetris</button>
      <button onclick="api('/api/tune?t=nokia')">Nokia</button>
      <button onclick="api('/api/tune?t=level')">Level Up</button>
      <button onclick="api('/api/tune?t=stop')">Stop</button>
    </div>
  </div>

  <div class="card">
    <div class="title">RGB Light Studio</div>
    <div class="row" style="margin-bottom:8px">
      <input type="color" id="col" value="#00b4ff" onchange="setCol()">
      <button style="flex:1" onclick="setCol()">Set Solid Color</button>
      <button class="pri" onclick="api('/api/rgb?fx=auto')">Auto (Pet)</button>
    </div>
    <div class="grid3">
      <button onclick="api('/api/rgb?fx=rainbow')">Rainbow</button>
      <button onclick="api('/api/rgb?fx=breathe')">Breathe</button>
      <button onclick="api('/api/rgb?fx=police')">Police</button>
      <button onclick="api('/api/rgb?fx=candle')">Candle</button>
      <button onclick="api('/api/rgb?fx=off')">RGB Off</button>
    </div>
  </div>

  <div class="card">
    <div class="title">OLED Desk Signboard</div>
    <div class="row">
      <input type="text" id="msg" maxlength="28" placeholder="CODING - DND">
      <button class="pri" onclick="sendMsg()">Show</button>
    </div>
  </div>

<script>
function api(u){ fetch(u).then(()=>refresh()); }
function setCol(){
  let h = document.getElementById('col').value.substring(1);
  let r = parseInt(h.substr(0,2),16), g = parseInt(h.substr(2,2),16), b = parseInt(h.substr(4,2),16);
  api('/api/rgb?fx=solid&r='+r+'&g='+g+'&b='+b);
}
function sendMsg(){
  let m = encodeURIComponent(document.getElementById('msg').value || 'ROBO PET');
  api('/api/msg?t='+m);
}
function syncTime(){
  let d = new Date();
  api('/api/time?y='+d.getFullYear()+'&m='+d.getMonth()+'&d='+d.getDate()+'&hh='+d.getHours()+'&mm='+d.getMinutes()+'&ss='+d.getSeconds());
}
function refresh(){
  fetch('/api/state').then(r=>r.json()).then(s=>{
    document.getElementById('modeBadge').innerText = s.mode;
    document.getElementById('lv').innerText = s.lv;
    document.getElementById('hearts').innerText = s.love;
    document.getElementById('clk').innerText = s.time;
    document.getElementById('ir').innerText = s.ir ? 'DETECT' : 'CLEAR';
    document.getElementById('ldr').innerText = s.ldr ? 'DARK' : 'BRIGHT';
    document.getElementById('best').innerText = s.best;
  }).catch(()=>{});
}
setInterval(refresh, 1200);
refresh();
</script>
</body>
</html>
)rawliteral";

const char* modeName(AppMode m) {
  switch (m) {
    case MODE_PET:     return "1. Robo Pet";
    case MODE_SCANNER: return "2. IR Scanner";
    case MODE_LDRLAB:  return "3. LDR Light Lab";
    case MODE_MATRIX:  return "4. Cyber Matrix";
    case MODE_GAME:    return "5. Robo Dodger";
    case MODE_CLOCK:   return "6. Robo Clock";
    case MODE_FOCUS:   return "7. Focus Timer";
    case MODE_SIGN:    return "8. Sign & Stats";
    default:           return "RoboPet";
  }
}

void setupWebServer() {
  server.on("/", []() {
    server.send_P(200, "text/html", INDEX_HTML);
  });

  server.on("/api/state", []() {
    time_t tNow = time(nullptr);
    struct tm ti;
    localtime_r(&tNow, &ti);
    char tBuf[12];
    snprintf(tBuf, sizeof(tBuf), "%02d:%02d:%02d", ti.tm_hour, ti.tm_min, ti.tm_sec);
    int irDet = (digitalRead(IR_PIN) == IR_DETECTED) ? 1 : 0;
    int ldrDrk = (digitalRead(LDR_PIN) == LDR_DARK_STATE) ? 1 : 0;

    char json[220];
    snprintf(json, sizeof(json),
             "{\"mode\":\"%s\",\"lv\":%d,\"love\":%d,\"best\":%d,\"time\":\"%s\",\"ir\":%d,\"ldr\":%d}",
             modeName(currentMode), petLevel, loveCount, highScore, tBuf, irDet, ldrDrk);
    server.send(200, "application/json", json);
  });

  server.on("/api/mode", []() {
    if (server.hasArg("m")) {
      int m = constrain(server.arg("m").toInt(), 0, MODE_COUNT - 1);
      currentMode = (AppMode)m;
      modeBannerUntil = millis() + 900;
      curTrick = TRICK_NONE;
      isPurring = false;
      if (currentMode == MODE_GAME)    { isSleeping = false; resetGame(); }
      if (currentMode == MODE_SCANNER) { isSleeping = false; scanAlarmActive = false; }
      if (currentMode == MODE_LDRLAB)  { isSleeping = false; ldrInit = false; }
      startSweep(700, 1300, 4, 12);
    }
    server.send(200, "text/plain", "OK");
  });

  server.on("/api/act", []() {
    unsigned long now = millis();
    currentMode = MODE_PET;
    isSleeping = false;
    curTrick = TRICK_NONE;
    String a = server.arg("a");
    if (a == "treat") {
      grantLove(2); hunger = min(100.0f, hunger + 25.0f);
      heartPulseUntil = now + 450; treatStartMs = now; treatUntil = now + 1800;
      startMelody(MEL_TREAT, 4);
    } else if (a == "happy") {
      grantLove(1); heartPulseUntil = now + 450; happyUntil = now + 1900;
      startDroidChat(5);
    } else if (a == "party") {
      partyUntil = now + 2600; resetStars(); startMelody(MEL_PARTY, 6);
    } else if (a == "swag") {
      swagStartMs = now; swagUntil = now + 2800; startMelody(MEL_SWAG, 5);
    } else if (a == "laser") {
      curTrick = TRICK_LASER; trickStartMs = now; trickEndMs = now + 2300;
      startSweep(2200, 280, 12, 16);
    } else if (a == "love") {
      curTrick = TRICK_LOVE; trickStartMs = now; trickEndMs = now + 2500;
      startDroidChat(5);
    } else if (a == "droid") {
      curTrick = TRICK_DROID; trickStartMs = now; trickEndMs = now + 2300;
      startDroidChat(8);
    } else if (a == "dizzy") {
      curTrick = TRICK_DIZZY; trickStartMs = now; trickEndMs = now + 2400;
      startSweep(500, 1200, 8, 22);
    } else if (a == "yawn") {
      curTrick = TRICK_YAWN; trickStartMs = now; trickEndMs = now + 2400;
      startMelody(MEL_SLEEP, 3);
    }
    server.send(200, "text/plain", "OK");
  });

  server.on("/api/tune", []() {
    String t = server.arg("t");
    unsigned long now = millis();
    if (t == "stop") {
      stopSound();
      danceUntil = 0;
    } else {
      currentMode = MODE_PET;
      isSleeping = false;
      if (t == "mario")         { startMelody(MEL_MARIO, 11);    danceUntil = now + 2000; }
      else if (t == "starwars") { startMelody(MEL_IMPERIAL, 9);  danceUntil = now + 2800; }
      else if (t == "tetris")   { startMelody(MEL_TETRIS, 13);   danceUntil = now + 2500; }
      else if (t == "nokia")    { startMelody(MEL_NOKIA, 13);    danceUntil = now + 2800; }
      else if (t == "level")    { startMelody(MEL_LEVELUP, 5);   danceUntil = now + 1000; }
    }
    server.send(200, "text/plain", "OK");
  });

  server.on("/api/rgb", []() {
    String fx = server.arg("fx");
    if (fx == "auto")         rgbOverride = RGB_AUTO;
    else if (fx == "solid") {
      rgbOverride = RGB_SOLID;
      customR = constrain(server.arg("r").toInt(), 0, 255);
      customG = constrain(server.arg("g").toInt(), 0, 255);
      customB = constrain(server.arg("b").toInt(), 0, 255);
    }
    else if (fx == "rainbow") rgbOverride = RGB_RAINBOW;
    else if (fx == "breathe") rgbOverride = RGB_BREATHE;
    else if (fx == "police")  rgbOverride = RGB_POLICE;
    else if (fx == "candle")  rgbOverride = RGB_CANDLE;
    else if (fx == "off")     rgbOverride = RGB_OFF;
    server.send(200, "text/plain", "OK");
  });

  server.on("/api/msg", []() {
    if (server.hasArg("t")) {
      deskMsg = server.arg("t");
      deskMsg.trim();
      if (deskMsg.length() == 0) deskMsg = "ROBO PET";
      currentMode = MODE_SIGN;
      signSubMode = 0;
      startMelody(MEL_CHIME, 2);
    }
    server.send(200, "text/plain", "OK");
  });

  server.on("/api/time", []() {
    int y = server.arg("y").toInt();
    int m = server.arg("m").toInt();
    int d = server.arg("d").toInt();
    int hh = server.arg("hh").toInt();
    int mm = server.arg("mm").toInt();
    int ss = server.arg("ss").toInt();
    setClockFull(y, m, d, hh, mm, ss);
    currentMode = MODE_CLOCK;
    clockFlashUntil = millis() + 1200;
    startMelody(MEL_CHIME, 2);
    server.send(200, "text/plain", "OK");
  });

  // Captive portal redirect to dashboard
  server.onNotFound([]() {
    server.send_P(200, "text/html", INDEX_HTML);
  });

  server.begin();
}

void setup() {
  Serial.begin(115200);
  delay(200);
  Serial.println("\n=== ESP32 Animated Desk Pet ULTIMATE + WiFi Remote ===");

  pinMode(IR_PIN, INPUT);
  pinMode(LDR_PIN, INPUT);
  pinMode(BTN_PIN, INPUT_PULLUP);

  ledcAttach(BUZZER_PIN, 2000, 8);
  ledcWriteTone(BUZZER_PIN, 0);

  initClockFromCompileTime();

  if (strlen(WIFI_SSID) > 0) {
    WiFi.mode(WIFI_AP_STA);
    WiFi.begin(WIFI_SSID, WIFI_PASS);
    configTime(GMT_OFFSET_SEC, 0, "pool.ntp.org", "time.nist.gov");
  } else {
    WiFi.mode(WIFI_AP);
  }
  WiFi.softAP(AP_SSID, AP_PASS);
  dnsServer.start(53, "*", WiFi.softAPIP());
  setupWebServer();
  Serial.print("WiFi AP Ready: ");
  Serial.print(AP_SSID);
  Serial.print(" | IP: ");
  Serial.println(WiFi.softAPIP());

  prefs.begin("deskpet", false);
  loveCount = prefs.getInt("love", 0);
  highScore = prefs.getInt("best", 0);
  petLevel  = prefs.getInt("lvl", 1);
  petXP     = prefs.getInt("xp", 0);

  for (int c = 0; c < MATRIX_COLS; c++) {
    matrixY[c] = random(16, 60);
    matrixSpeed[c] = random(1, 4);
    matrixLen[c] = random(3, 7);
  }

  Wire.begin(21, 22);
  Wire.setClock(400000);
  uint8_t oledAddr = detectOledAddress();
  if (oledAddr != 0 && display.begin(SSD1306_SWITCHCAPVCC, oledAddr)) {
    oledReady = true;
    Serial.print("OLED READY at 0x");
    Serial.println(oledAddr, HEX);
  } else {
    Serial.println("WARNING: OLED not detected on SDA=D21, SCL=D22.");
  }

  setRGB(0, 180, 255);
  startMelody(MEL_WAKE, 3);
  renderBootIntro();
  lastStatTickMs = millis();
  lastSaveMs = millis();
}

void loop() {
  unsigned long now = millis();
  dnsServer.processNextRequest();
  server.handleClient();
  updateSound(now);
  updateButton(now);
  processSerialCommands();

  // 1. Slowly update Hunger & Energy every second
  if (now - lastStatTickMs >= 1000) {
    lastStatTickMs = now;
    if (isSleeping) {
      energy = min(100.0f, energy + 2.5f);
    } else {
      hunger = max(0.0f, hunger - 0.35f);
      energy = max(10.0f, energy - 0.15f);
    }
  }

  // 2. Check 3-pin LDR module
  bool darkNow = (digitalRead(LDR_PIN) == LDR_DARK_STATE);
  if (currentMode == MODE_LDRLAB) {
    if (!ldrInit) {
      ldrInit = true;
      ldrPrevDark = darkNow;
      ldrStateStartMs = now;
    } else if (darkNow != ldrPrevDark) {
      ldrLastDurMs = now - ldrStateStartMs;
      ldrStateStartMs = now;
      ldrFlips++;
      if (darkNow) {
        if (ldrLastDarkEdgeMs > 0 && (now - ldrLastDarkEdgeMs) >= 120 && (now - ldrLastDarkEdgeMs) <= 4000) {
          ldrBpm = (int)(60000UL / (now - ldrLastDarkEdgeMs));
        }
        ldrLastDarkEdgeMs = now;
        if (!ldrMute) {
          if (ldrSubMode == 2) startMelody(MEL_CHIME, 2);
          else startSweep(1100, 1450, 2, 10);
        }
      } else {
        if (!ldrMute) {
          if (ldrSubMode == 2) startSweep(1400, 900, 2, 12);
          else startSweep(1500, 1800, 2, 10);
        }
      }
      ldrPrevDark = darkNow;
    }
    if (ldrBpm > 0 && (now - ldrLastDarkEdgeMs > 4500)) ldrBpm = 0;
  }

  if (darkNow != lastDarkSample) {
    lastDarkSample = darkNow;
    darkChangeMs = now;
  }
  if (currentMode != MODE_GAME && currentMode != MODE_SCANNER &&
      currentMode != MODE_LDRLAB && currentMode != MODE_FOCUS &&
      now - darkChangeMs > 250) {
    if (!isSleeping && darkNow) {
      isSleeping = true;
      curTrick = TRICK_NONE;
      if (currentMode != MODE_CLOCK && currentMode != MODE_SIGN) startMelody(MEL_SLEEP, 3);
    } else if (isSleeping && !darkNow) {
      isSleeping = false;
      if (currentMode != MODE_CLOCK && currentMode != MODE_SIGN) {
        wakeUntil = now + 1100;
        startMelody(MEL_WAKE, 3);
      }
    }
  }

  // 3. Check IR Sensor
  bool irNow = (digitalRead(IR_PIN) == IR_DETECTED);
  if (irNow && !irWasActive) {
    irWasActive = true;
    irActiveSince = now;
    if (currentMode == MODE_GAME && now >= modeBannerUntil) {
      triggerJump();
    } else if (currentMode == MODE_SCANNER) {
      scanHits++;
      if (scanSubMode == 2) {
        scanAlarmActive = true;
        scanAlarmUntil = now + 4500;
        if (!scanMute) startSweep(750, 1850, 12, 22);
      } else if (!scanMute) {
        startSweep(950, 1750, 4, 14);
      }
    } else if (currentMode == MODE_LDRLAB) {
      if (ldrSubMode == 2) {
        ldrLampColor = (ldrLampColor + 1) % 4;
        startMelody(MEL_WINK, 2);
      } else {
        ldrMute = !ldrMute;
        if (!ldrMute) startMelody(MEL_WINK, 2);
      }
    } else if (currentMode == MODE_MATRIX) {
      shockActive = true;
      shockStartMs = now;
      startSweep(1500, 350, 10, 15);
    } else if (currentMode == MODE_CLOCK) {
      clockUse24H = !clockUse24H;
      clockFlashUntil = now + 1200;
      startMelody(MEL_CHIME, 2);
    } else if (currentMode == MODE_FOCUS) {
      focusRunning = !focusRunning;
      focusLastTickMs = now;
      startSweep(focusRunning ? 700 : 1100, focusRunning ? 1200 : 600, 3, 14);
    } else if (currentMode == MODE_PET && now - lastPetMs > 1600) {
      lastPetMs = now;
      grantLove(1);
      energy = min(100.0f, energy + 5.0f);
      heartPulseUntil = now + 450;
      curTrick = TRICK_NONE;
      if (loveCount % 5 == 0) {
        partyUntil = now + 2600;
        resetStars();
        startMelody(MEL_PARTY, 6);
      } else {
        happyUntil = now + 1900;
        startDroidChat(5);
      }
    }
  } else if (irNow && irWasActive) {
    if (currentMode == MODE_PET && !isSleeping && (now - irActiveSince > 900)) {
      if (!isPurring) isPurring = true;
      if (sndKind == SND_NONE) startSweep(140, 220, 6, 20);
    } else if (currentMode == MODE_SCANNER && scanSubMode == 2 && scanAlarmActive && !scanMute && sndKind == SND_NONE) {
      startSweep(750, 1850, 10, 20);
    }
  } else if (!irNow && irWasActive) {
    if (currentMode == MODE_SCANNER) scanLastDurMs = now - irActiveSince;
    irWasActive = false;
    isPurring = false;
  }

  saveProgressIfNeeded(now);

  // 4. Print live status every second
  if (now - lastPrintMs > 1000) {
    lastPrintMs = now;
    time_t tNow = time(nullptr);
    struct tm ti;
    localtime_r(&tNow, &ti);
    Serial.printf("OLED: %s | Time: %02d:%02d:%02d | LDR: %d | IR: %d | BTN: %d | Mode: %d | AP Clients: %d\n",
                  oledReady ? "OK" : "NOT_FOUND",
                  ti.tm_hour, ti.tm_min, ti.tm_sec,
                  digitalRead(LDR_PIN), digitalRead(IR_PIN),
                  digitalRead(BTN_PIN), (int)currentMode,
                  WiFi.softAPgetStationNum());
  }

  // 5. Render current frame
  if (oledReady) display.clearDisplay();

  if (now < modeBannerUntil) {
    renderModeBanner(now);
  } else if (currentMode == MODE_SCANNER) {
    renderScannerMode(now);
  } else if (currentMode == MODE_LDRLAB) {
    renderLdrLabMode(now);
  } else if (currentMode == MODE_MATRIX) {
    if (isSleeping) renderSleepScene(now);
    else renderMatrixMode(now);
  } else if (currentMode == MODE_GAME) {
    renderGameMode(now);
  } else if (currentMode == MODE_CLOCK) {
    renderClockMode(now);
  } else if (currentMode == MODE_FOCUS) {
    renderFocusMode(now);
  } else if (currentMode == MODE_SIGN) {
    renderSignAndStatsMode(now);
  } else {
    if (now < levelUpUntil) {
      renderLevelUpScene(now);
    } else if (now < danceUntil) {
      renderDanceScene(now);
    } else if (now < partyUntil) {
      renderPartyScene(now);
    } else if (now < swagUntil) {
      renderSwagScene(now);
    } else if (now < treatUntil) {
      renderTreatScene(now);
    } else if (isPurring) {
      renderPurrScene(now);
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
  }

  if (rgbOverride != RGB_AUTO) updateRgbOverride(now);

  if (oledReady) display.display();
  delay(16);
}

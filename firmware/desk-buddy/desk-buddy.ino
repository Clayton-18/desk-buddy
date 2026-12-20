// Desk Buddy for the Waveshare ESP32-C6-LCD-1.47.
// Two animated eyes that blink, look around, react to pokes, get tired, then fall asleep.
// It also shows what Claude Code on the Mac is doing: working (reading along, thinking dots),
// waiting for you (big eyes, a "?", little hops, amber light) and done (a happy bounce with sparkles).
//
// BOOT button: tap = poke, hold = next eye colour.
// USB serial at 115200: type "help" for commands. tools/claude_hook.py sends the Claude ones.

#include <Arduino.h>
#include <Arduino_GFX_Library.h>
#include <Adafruit_NeoPixel.h>
#include <Preferences.h>
#include <math.h>
#include "pins.h"
#include "buddy_types.h"

#define FW_VERSION "0.2.0"

static const int SCREEN_W = 320;  // landscape
static const int SCREEN_H = 172;

static Arduino_DataBus *bus =
    new Arduino_ESP32SPI(PIN_LCD_DC, PIN_LCD_CS, PIN_LCD_SCLK, PIN_LCD_MOSI, GFX_NOT_DEFINED);
static Arduino_GFX *panel = new Arduino_ST7789(bus, PIN_LCD_RST, 1 /* landscape */, true /* IPS */,
                                               LCD_NATIVE_W, LCD_NATIVE_H, LCD_COL_OFFSET, 0,
                                               LCD_COL_OFFSET, 0);
static Arduino_Canvas *gfx = new Arduino_Canvas(SCREEN_W, SCREEN_H, panel);  // draw off-screen, then flush
static Adafruit_NeoPixel led(1, PIN_RGB, NEO_GRB + NEO_KHZ800);
static Preferences prefs;

static inline uint16_t rgb565(int r, int g, int b) {
  r = constrain(r, 0, 255);
  g = constrain(g, 0, 255);
  b = constrain(b, 0, 255);
  return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3);
}

// ---------- settings ----------

static const EyeColor COLORS[] = {
    {"aqua", 64, 224, 255},  {"white", 235, 240, 245}, {"mint", 90, 255, 150},
    {"pink", 255, 110, 180}, {"amber", 255, 185, 50},  {"violet", 175, 120, 255},
};
static const int COLOR_COUNT = sizeof(COLORS) / sizeof(COLORS[0]);

static const int EYE_W = 74;
static const int EYE_H = 96;
static const int EYE_R = 22;     // corner radius
static const int EYE_GAP = 132;  // centre to centre

static const uint32_t TIRED_AFTER_MS = 90UL * 1000;   // no pokes for 90 s: droopy lids
static const uint32_t SLEEP_AFTER_MS = 240UL * 1000;  // 4 min: asleep
static const uint8_t BL_AWAKE = 128;                   // 50%: Waveshare warns about a heat spot above that
static const uint8_t BL_ASLEEP = 30;
static const uint32_t FRAME_MS = 33;  // ~30 fps

// Claude status. The Mac sends a state when it changes and repeats it every minute or so while
// active; if it goes quiet for this long (Mac asleep, cable pulled mid-task) the buddy lets go.
static const uint32_t WORKING_STALE_MS = 20UL * 60 * 1000;
static const uint32_t WAITING_STALE_MS = 90UL * 60 * 1000;
static const uint32_t CELEBRATE_MS = 3800;
static const uint32_t SPARKLE_MS = 700;

// ---------- state ----------

static const char *MOOD_NAMES[MOOD_COUNT] = {"neutral",   "happy",    "tired",   "angry",  "sad",
                                             "surprised", "sleeping", "focused", "waiting"};
static const char *CLAUDE_NAMES[CL_COUNT] = {"idle", "working", "waiting"};

static ClaudeState claude = CL_IDLE;
static int claudeSessions = 0;    // how many Claude sessions are busy (shown as x2, x3...)
static uint32_t claudeSeenAt = 0;  // last claude command from the Mac
static uint32_t workStart = 0;     // drives the reading animation
static uint32_t nextHopAt = 0;     // waiting: little hops so you notice
static uint32_t celebrateUntil = 0;

struct Sparkle {
  int16_t x, y;
  uint16_t col;
  uint32_t born;  // 0 = unused
};
static Sparkle sparkles[12];
static uint32_t nextSparkleAt = 0;

static int colorIndex = 0;
static Mood mood = NEUTRAL;
static uint32_t moodChangedAt = 0;
static uint32_t moodUntil = 0;  // 0 = not a temporary mood
static uint32_t lastInteraction = 0;
static uint32_t nextQuirkAt = 0;

static float lookX = 0, lookY = 0, targetX = 0, targetY = 0;
static uint32_t nextLookAt = 0;
static float bounceY = 0, bounceV = 0;

static uint32_t blinkStart = 0, nextBlinkAt = 0;
static bool doubleBlink = false;

static uint32_t pokeTimes[6] = {0};
static int pokeHead = 0;

static uint32_t ledOffAt = 0;
static uint32_t ledShown = 0;
static uint8_t backlightNow = 0;

static inline bool reached(uint32_t now, uint32_t at) { return (int32_t)(now - at) >= 0; }

// ---------- LED ----------

static void showLed(uint32_t c) {
  if (c == ledShown) return;
  ledShown = c;
  led.setPixelColor(0, c);
  led.show();
}

static void flashLed(uint8_t r, uint8_t g, uint8_t b, uint32_t ms = 350) {
  showLed(led.Color(r / 6, g / 6, b / 6));  // dim: it sits right next to you
  ledOffAt = (millis() + ms) | 1;
}

// Called once a frame. A flash wins; otherwise waiting = amber pulse, working = faint glow.
static void updateLed(uint32_t now) {
  if (ledOffAt) {
    if (!reached(now, ledOffAt)) return;
    ledOffAt = 0;
  }
  uint32_t want = 0;
  if (claude == CL_WAITING) {
    float b = 0.15f + 0.85f * (0.5f + 0.5f * sinf(now / 260.0f));
    want = led.Color((uint8_t)(50 * b), (uint8_t)(30 * b), (uint8_t)(4 * b));
  } else if (claude == CL_WORKING) {
    const EyeColor &c = COLORS[colorIndex];
    float b = 0.4f + 0.6f * (0.5f + 0.5f * sinf(now / 800.0f));
    want = led.Color((uint8_t)(c.r * b / 22), (uint8_t)(c.g * b / 22), (uint8_t)(c.b * b / 22));
  }
  showLed(want);
}

// ---------- mood ----------

static void setMood(Mood m, uint32_t forMs) {
  uint32_t now = millis();
  if (m != mood) {
    mood = m;
    moodChangedAt = now;
    Serial.printf("mood: %s\n", MOOD_NAMES[m]);
  }
  moodUntil = forMs ? (now + forMs) | 1 : 0;  // |1 so it is never 0
}

static Mood baseMood(uint32_t now) {
  if (claude == CL_WAITING) return ATTENTIVE;  // wakes it up, never dozes while you're needed
  if (claude == CL_WORKING) return FOCUSED;
  uint32_t idle = now - lastInteraction;
  if (idle >= SLEEP_AFTER_MS) return SLEEPING;
  if (idle >= TIRED_AFTER_MS) return TIRED;
  return NEUTRAL;
}

static void scheduleQuirk(uint32_t now) { nextQuirkAt = now + random(15000, 40000); }

static void updateMood(uint32_t now) {
  if (moodUntil) {
    if (reached(now, moodUntil)) {
      moodUntil = 0;
      setMood(baseMood(now), 0);
    }
    return;
  }
  Mood b = baseMood(now);
  if (b != mood) setMood(b, 0);

  // little bits of life while nobody is poking it
  if (mood == NEUTRAL && reached(now, nextQuirkAt)) {
    int r = random(100);
    if (r < 45) {
      setMood(HAPPY, 1200);
    } else if (r < 65) {
      setMood(SURPRISED, 600);
    } else {
      targetX = random(2) ? 44 : -44;  // a long glance to one side
      targetY = random(-10, 11);
      nextLookAt = now + 1400;
    }
    scheduleQuirk(now);
  }
}

static void poke() {
  uint32_t now = millis();
  bool wasAsleep = (mood == SLEEPING);
  lastInteraction = now;
  pokeTimes[pokeHead] = now;
  pokeHead = (pokeHead + 1) % 6;
  int recent = 0;
  for (uint32_t t : pokeTimes)
    if (t && now - t < 6000) recent++;

  bounceV = -7;
  if (wasAsleep) {
    setMood(SURPRISED, 1500);
    flashLed(255, 200, 60);
  } else if (recent >= 6) {
    setMood(ANGRY, 3000);  // six pokes in six seconds is too many
    flashLed(255, 30, 20, 600);
  } else {
    setMood(HAPPY, 2500);
    const EyeColor &c = COLORS[colorIndex];
    flashLed(c.r, c.g, c.b);
  }
  scheduleQuirk(now);
  Serial.printf("poke (%d in 6s)\n", recent);
}

static void setColor(int i) {
  colorIndex = ((i % COLOR_COUNT) + COLOR_COUNT) % COLOR_COUNT;
  prefs.putUChar("color", (uint8_t)colorIndex);
  const EyeColor &c = COLORS[colorIndex];
  flashLed(c.r, c.g, c.b, 500);
  Serial.printf("color: %s\n", c.name);
}

// ---------- Claude status ----------

static inline bool celebrating(uint32_t now) { return celebrateUntil && !reached(now, celebrateUntil); }

static void setClaude(ClaudeState s, int sessions) {
  uint32_t now = millis();
  claudeSeenAt = now;
  lastInteraction = now;  // Claude busy on the Mac counts as company: no dozing off
  claudeSessions = max(sessions, 0);
  if (s == claude) return;
  claude = s;
  Serial.printf("claude: %s (%d)\n", CLAUDE_NAMES[s], claudeSessions);

  if (s == CL_WORKING) workStart = now;
  if (s == CL_WAITING) {
    celebrateUntil = 0;
    moodUntil = 0;
    setMood(SURPRISED, 450);  // a little start, then the waiting face
    bounceV = -7;
    nextHopAt = now + 2500;
  } else if (!celebrating(now)) {
    moodUntil = 0;
    setMood(baseMood(now), 0);
  }
}

static void celebrate() {
  uint32_t now = millis();
  lastInteraction = now;
  celebrateUntil = (now + CELEBRATE_MS) | 1;
  nextSparkleAt = now;
  setMood(HAPPY, CELEBRATE_MS);
  bounceV = -9;
  flashLed(60, 255, 90, 900);
  scheduleQuirk(now);
  Serial.println(F("celebrate!"));
}

static void updateClaude(uint32_t now) {
  if (claude != CL_IDLE) {
    uint32_t stale = (claude == CL_WORKING) ? WORKING_STALE_MS : WAITING_STALE_MS;
    if (now - claudeSeenAt > stale) {
      Serial.println(F("claude: no word from the Mac, letting go"));
      setClaude(CL_IDLE, 0);
    }
  }
  if (claude == CL_WAITING && mood == ATTENTIVE && reached(now, nextHopAt)) {
    bounceV = -5;
    nextHopAt = now + 3200;
  }

  if (celebrateUntil && !celebrating(now)) celebrateUntil = 0;
  if (celebrating(now) && reached(now, nextSparkleAt)) {
    const EyeColor &c = COLORS[colorIndex];
    const uint16_t palette[3] = {rgb565(255, 255, 255), rgb565(255, 210, 80), rgb565(c.r, c.g, c.b)};
    for (Sparkle &sp : sparkles) {
      if (sp.born && now - sp.born < SPARKLE_MS) continue;
      sp.x = random(14, SCREEN_W - 14);
      sp.y = random(10, SCREEN_H - 10);
      sp.col = palette[random(3)];
      sp.born = now | 1;
      break;
    }
    nextSparkleAt = now + 110;
  }
}

// ---------- BOOT button ----------

static bool btnDown = false, btnLongFired = false;
static uint32_t btnDownAt = 0;

static void pollButton(uint32_t now) {
  bool down = digitalRead(PIN_BOOT) == LOW;
  if (down && !btnDown) {
    btnDown = true;
    btnLongFired = false;
    btnDownAt = now;
  } else if (down && btnDown && !btnLongFired && now - btnDownAt >= 700) {
    btnLongFired = true;
    lastInteraction = now;
    setColor(colorIndex + 1);
    setMood(HAPPY, 1200);
  } else if (!down && btnDown) {
    btnDown = false;
    if (!btnLongFired && now - btnDownAt > 30) poke();
  }
}

// ---------- motion ----------

static void scheduleBlink(uint32_t now) {
  nextBlinkAt = now + random(1800, 5500);
  doubleBlink = random(100) < 18;
}

static float openness(uint32_t now) {
  if (!blinkStart && reached(now, nextBlinkAt)) blinkStart = now;
  if (!blinkStart) return 1;
  const uint32_t CLOSE = 70, OPEN = 90;
  uint32_t t = now - blinkStart;
  if (t < CLOSE) return 1.0f - (float)t / CLOSE;
  if (t < CLOSE + OPEN) return (float)(t - CLOSE) / OPEN;
  blinkStart = 0;
  if (doubleBlink) {
    doubleBlink = false;
    nextBlinkAt = now + 120;
  } else {
    scheduleBlink(now);
  }
  return 1;
}

static void updateMotion(uint32_t now) {
  if (mood == SLEEPING) {
    targetX = 0;
    targetY = 10;
  } else if (mood == SAD) {
    targetY = 14;
  } else if (mood == FOCUSED) {
    // reading: sweep along a line, flick back to the start of the next, glance up to think
    uint32_t t = (now - workStart) % 9000;
    if (t < 7200) {
      targetX = -30 + 60 * (float)(t % 1800) / 1800.0f;
      targetY = -10 + (int)(t / 1800) * 7;
    } else {
      targetX = 26;
      targetY = -24;
    }
  } else if (mood == ATTENTIVE) {
    targetX = sinf(now / 1500.0f) * 6;  // looking right at you, swaying a touch
    targetY = -4;
  } else if (reached(now, nextLookAt)) {
    if (random(100) < 35) {
      targetX = 0;
      targetY = 0;
    } else {
      targetX = random(-38, 39);
      targetY = random(-22, 23);
    }
    nextLookAt = now + random(900, 3800);
  }
  lookX += (targetX - lookX) * 0.22f;
  lookY += (targetY - lookY) * 0.22f;

  // springy hop after a poke
  bounceV += -bounceY * 0.22f;
  bounceV *= 0.78f;
  bounceY += bounceV;
}

// ---------- drawing ----------

// side: -1 = left eye, +1 = right eye. k: 0..1, how far the mood shape has come in.
static void drawEye(int cx, int cy, int w, int h, int side, uint16_t col, uint16_t bg, float k) {
  int r = min(EYE_R, min(w, h) / 2);
  gfx->fillRoundRect(cx - w / 2, cy - h / 2, w, h, r, col);

  int top = cy - h / 2, bot = cy + h / 2;
  int L = cx - w / 2 - 2, R = cx + w / 2 + 2;
  int inner = side < 0 ? R : L;  // edge nearest the middle of the face
  int outer = side < 0 ? L : R;

  switch (mood) {
    case HAPPY:  // cheeks push up from below: ^ ^
      gfx->fillEllipse(cx, bot + (int)(h * 0.12f), (int)(w * 0.7f), (int)(h * 0.6f * k), bg);
      break;
    case TIRED:  // heavy flat lids
      gfx->fillRect(L, top - 2, R - L, (int)(h * 0.45f * k) + 2, bg);
      break;
    case FOCUSED:  // lids down a little: concentrating
      gfx->fillRect(L, top - 2, R - L, (int)(h * 0.24f * k) + 2, bg);
      break;
    case ANGRY:  // lids slope down toward the middle
      gfx->fillTriangle(outer, top - 2, inner, top - 2, inner, top + (int)(h * 0.5f * k), bg);
      break;
    case SAD:  // lids slope down toward the outside
      gfx->fillTriangle(inner, top - 2, outer, top - 2, outer, top + (int)(h * 0.42f * k), bg);
      break;
    default:
      break;
  }
}

static void drawSleeping(uint32_t now, int cx, int cy, const EyeColor &c) {
  uint16_t dim = rgb565(c.r / 3, c.g / 3, c.b / 3);
  for (int s = -1; s <= 1; s += 2)
    gfx->fillRoundRect(cx + s * EYE_GAP / 2 - EYE_W / 2, cy + 18, EYE_W, 8, 4, dim);

  for (int i = 0; i < 3; i++) {  // drifting z's
    float p = fmodf(now / 2600.0f + i / 3.0f, 1.0f);
    float fade = 1.0f - p;
    gfx->setTextColor(rgb565(c.r * fade / 2, c.g * fade / 2, c.b * fade / 2));
    gfx->setTextSize(1 + (int)(p * 3));
    gfx->setCursor(250 + (int)(p * 40), 64 - (int)(p * 50));
    gfx->print('z');
  }
}

// working: three dots under the eyes, pulsing one after another
static void drawThinkingDots(uint32_t now, const EyeColor &c) {
  for (int i = 0; i < 3; i++) {
    float b = 0.25f + 0.75f * max(0.0f, sinf(now / 260.0f - i * 0.9f));
    gfx->fillCircle(SCREEN_W / 2 + (i - 1) * 14, SCREEN_H - 11, 3, rgb565(c.r * b, c.g * b, c.b * b));
  }
}

// waiting: an amber "?" bobbing between the eyes
static void drawQuestion(uint32_t now, int cx, int cy) {
  gfx->setTextSize(3);  // 5x7 font x3 = 15x21
  gfx->setTextColor(rgb565(255, 185, 50));
  gfx->setCursor(cx - 7, cy - 12 + (int)(sinf(now / 300.0f) * 3));
  gfx->print('?');
}

// more than one Claude session busy: "x2" in the corner
static void drawSessionCount(const EyeColor &c) {
  if (claude == CL_IDLE || claudeSessions < 2) return;
  gfx->setTextSize(2);
  gfx->setTextColor(rgb565(c.r / 2, c.g / 2, c.b / 2));
  gfx->setCursor(SCREEN_W - (claudeSessions > 9 ? 44 : 32), 6);
  gfx->printf("x%d", claudeSessions);
}

static void drawSparkles(uint32_t now) {
  for (Sparkle &sp : sparkles) {
    if (!sp.born) continue;
    uint32_t age = now - sp.born;
    if (age >= SPARKLE_MS) {
      sp.born = 0;
      continue;
    }
    int len = 1 + (int)(sinf(PI * age / SPARKLE_MS) * 9);  // grows, then shrinks away
    gfx->drawFastHLine(sp.x - len, sp.y, 2 * len + 1, sp.col);
    gfx->drawFastVLine(sp.x, sp.y - len, 2 * len + 1, sp.col);
    if (len > 4) gfx->fillCircle(sp.x, sp.y, 1, sp.col);
  }
}

static void drawFrame(uint32_t now) {
  const EyeColor &c = COLORS[colorIndex];
  const uint16_t bg = 0x0000;
  const uint16_t col = rgb565(c.r, c.g, c.b);
  gfx->fillScreen(bg);

  int cx = SCREEN_W / 2 + (int)lookX;
  int cy = SCREEN_H / 2 + (int)(lookY + bounceY);

  if (mood == SLEEPING) {
    drawSleeping(now, cx, cy, c);
  } else {
    float k = min(1.0f, (now - moodChangedAt) / 160.0f);
    float breathe = sinf(now / 900.0f) * 2.0f;
    float scale = (mood == SURPRISED) ? 1.15f : (mood == ATTENTIVE) ? 1.1f : 1.0f;
    float o = max(openness(now), 0.07f);
    for (int s = -1; s <= 1; s += 2) {
      float persp = 1.0f + s * lookX / 400.0f;  // eye on the side it looks toward is a touch bigger
      int w = (int)(EYE_W * scale * persp);
      int h = (int)((EYE_H * scale + breathe) * persp * o);
      drawEye(cx + s * EYE_GAP / 2, cy, w, h, s, col, bg, k);
    }
    if (claude == CL_WORKING) drawThinkingDots(now, c);
    if (claude == CL_WAITING) drawQuestion(now, cx, cy);
  }
  drawSessionCount(c);
  drawSparkles(now);
  gfx->flush();
}

static void updateBacklight() {
  uint8_t want = (mood == SLEEPING) ? BL_ASLEEP : BL_AWAKE;
  if (want != backlightNow) {
    backlightNow = want;
    analogWrite(PIN_LCD_BL, want);
  }
}

// ---------- serial commands ----------

static void printStatus() {
  Serial.printf("desk-buddy v%s mood=%s color=%s claude=%s sessions=%d idle=%lus heap=%u\n", FW_VERSION,
                MOOD_NAMES[mood], COLORS[colorIndex].name, CLAUDE_NAMES[claude], claudeSessions,
                (unsigned long)((millis() - lastInteraction) / 1000), (unsigned)ESP.getFreeHeap());
}

static void handleCommand(String cmd) {
  cmd.trim();
  cmd.toLowerCase();
  if (!cmd.length()) return;
  uint32_t now = millis();

  if (cmd == "help") {
    Serial.println(F("commands: poke | mood <neutral|happy|tired|angry|sad|surprised|sleeping|focused|waiting> "
                     "[seconds] | color <name|next> | claude <idle|working|waiting|done> [sessions] | "
                     "celebrate | status | version"));
  } else if (cmd == "poke") {
    poke();
  } else if (cmd == "celebrate") {
    celebrate();
  } else if (cmd.startsWith("claude")) {
    String arg = cmd.substring(6);
    arg.trim();
    if (!arg.length()) {
      printStatus();
      return;
    }
    int sp = arg.indexOf(' ');
    String name = sp < 0 ? arg : arg.substring(0, sp);
    int n = sp < 0 ? -1 : arg.substring(sp + 1).toInt();
    if (name == "done") {  // finished: idle plus a celebration
      setClaude(CL_IDLE, max(n, 0));
      celebrate();
      return;
    }
    for (int i = 0; i < CL_COUNT; i++) {
      if (name == CLAUDE_NAMES[i]) {
        if (n < 0) n = (i == CL_IDLE) ? 0 : 1;
        setClaude((ClaudeState)i, n);
        return;
      }
    }
    Serial.printf("unknown claude state: %s\n", name.c_str());
  } else if (cmd.startsWith("mood ")) {
    String arg = cmd.substring(5);
    arg.trim();
    int sp = arg.indexOf(' ');
    String name = sp < 0 ? arg : arg.substring(0, sp);
    float secs = sp < 0 ? 5.0f : arg.substring(sp + 1).toFloat();
    for (int m = 0; m < MOOD_COUNT; m++) {
      if (name == MOOD_NAMES[m]) {
        lastInteraction = now;
        setMood((Mood)m, (uint32_t)(max(secs, 0.5f) * 1000));
        return;
      }
    }
    Serial.printf("unknown mood: %s\n", name.c_str());
  } else if (cmd.startsWith("color")) {
    String arg = cmd.substring(5);
    arg.trim();
    if (arg == "" || arg == "next") {
      setColor(colorIndex + 1);
      return;
    }
    for (int i = 0; i < COLOR_COUNT; i++) {
      if (arg == COLORS[i].name) {
        setColor(i);
        return;
      }
    }
    Serial.printf("unknown color: %s\n", arg.c_str());
  } else if (cmd == "status" || cmd == "version") {
    printStatus();
  } else {
    Serial.printf("unknown: %s (type help)\n", cmd.c_str());
  }
}

static String lineBuf;

static void pollSerial() {
  while (Serial.available()) {
    char ch = (char)Serial.read();
    if (ch == '\r') continue;
    if (ch == '\n') {
      handleCommand(lineBuf);
      lineBuf = "";
    } else if (lineBuf.length() < 80) {
      lineBuf += ch;
    }
  }
}

// ---------- main ----------

void setup() {
  Serial.begin(115200);
  pinMode(PIN_BOOT, INPUT_PULLUP);
  pinMode(PIN_LCD_BL, OUTPUT);
  analogWrite(PIN_LCD_BL, 0);

  if (!gfx->begin(40000000)) Serial.println(F("LCD init failed"));
  gfx->fillScreen(0x0000);
  gfx->flush();

  led.begin();
  led.clear();
  led.show();

  prefs.begin("deskbuddy", false);
  colorIndex = prefs.getUChar("color", 0) % COLOR_COUNT;

  uint32_t now = millis();
  lastInteraction = now;
  scheduleBlink(now);
  scheduleQuirk(now);
  nextLookAt = now + 1500;
  setMood(SURPRISED, 1200);  // wakes up with a little start
  updateBacklight();

  Serial.printf("desk-buddy v%s ready. type help\n", FW_VERSION);
}

void loop() {
  static uint32_t lastFrame = 0;
  uint32_t now = millis();
  pollButton(now);
  pollSerial();
  updateClaude(now);
  updateMood(now);
  if (now - lastFrame >= FRAME_MS) {
    lastFrame = now;
    updateMotion(now);
    updateLed(now);
    drawFrame(now);
  }
  updateBacklight();
  delay(1);
}

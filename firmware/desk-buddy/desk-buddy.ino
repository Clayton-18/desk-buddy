// Desk Buddy for the Waveshare ESP32-C6-LCD-1.47.
// Two animated eyes that blink, look around and react to pokes. Left alone they get bored and fidget to stay
// awake, then nod off bit by bit (jolting awake a few times) and fall asleep, breathing, with drifting z's.
// It also shows what Claude Code on the Mac is doing: working (reading along, thinking dots),
// waiting for you (big eyes, a "?", little hops, amber light) and done (a happy bounce with sparkles).
//
// BOOT button: tap = poke, hold = next eye colour.
// USB serial at 115200: type "help" for commands. tools/claude_hook.py sends the Claude ones.
// Wi-Fi (so it can run on a battery, away from the Mac): tools/wifi_setup.py stores the network and an
// access key on the board over USB. Then the same commands arrive over HTTP (POST /cmd, key needed) and new
// firmware can be sent over the air (POST /update). Nothing secret is in this file: it all lives in NVS.

#include <Arduino.h>
#include <Arduino_GFX_Library.h>
#include <Adafruit_NeoPixel.h>
#include <Preferences.h>
#include <WiFi.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <Update.h>
#include <StreamString.h>
#include <esp_ota_ops.h>
#include <math.h>
#include "pins.h"
#include "buddy_types.h"

#define FW_VERSION "0.4.0"
#define HOSTNAME "desk-buddy"  // desk-buddy.local on the network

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
static WebServer server(80);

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

// Alone (no pokes, no Claude activity): neutral, then bored and fidgety, then nodding off, then asleep.
static const uint32_t BORED_AFTER_MS = 45UL * 1000;
static const uint32_t DROWSY_AFTER_MS = 165UL * 1000;
static const uint32_t SLEEP_AFTER_MS = 300UL * 1000;  // 5 min
static const uint8_t BL_AWAKE = 128;                   // 50%: Waveshare warns about a heat spot above that
static const uint8_t BL_ASLEEP = 96;                   // dimmer, but you can still see it sleeping in daylight
static const uint32_t FRAME_MS = 33;  // ~30 fps

// Claude status. The Mac sends a state when it changes and repeats it every minute or so while
// active; if it goes quiet for this long (Mac asleep, cable pulled mid-task) the buddy lets go.
static const uint32_t WORKING_STALE_MS = 20UL * 60 * 1000;
static const uint32_t WAITING_STALE_MS = 90UL * 60 * 1000;
static const uint32_t CELEBRATE_MS = 3800;
static const uint32_t SPARKLE_MS = 700;

// ---------- state ----------

static const char *MOOD_NAMES[MOOD_COUNT] = {"neutral",  "happy",   "tired",   "angry", "sad",   "surprised",
                                             "sleeping", "focused", "waiting", "bored", "drowsy"};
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

// bored / drowsy / asleep
static Fidget fidget = FG_NONE;
static uint32_t fidgetStart = 0, fidgetLen = 0, nextFidgetAt = 0;
static int fidgetSide = 1, fidgetStep = 0;
static float squashX = 1, squashY = 1, lidExtra = 0, jitterX = 0;  // per-frame extras, set by updateMotion
static float openOverride = -1;                                     // >= 0 replaces the blink openness
static uint32_t nodStart = 0, nodLen = 0, joltUntil = 0;           // drowsy: nod off, jolt awake, again
static int joltSide = 1;
static float drowsyLid = 0;
static uint32_t nextTwitchAt = 0, twitchUntil = 0;                 // asleep: little dream twitches

static uint32_t pokeTimes[6] = {0};
static int pokeHead = 0;

static uint32_t ledOffAt = 0;
static uint32_t ledShown = 0;
static uint8_t backlightNow = 0;

// Wi-Fi
static String netKey;              // access key for /cmd and /update; set over USB only
static bool wifiUp = false;        // connected with an IP
static bool netStarted = false;    // web server + mDNS running (started on the first connect)
static uint32_t wifiDownSince = 0;
static volatile uint8_t wifiReason = 0;  // last disconnect reason, written by the Wi-Fi event task
static uint8_t wifiReasonShown = 0;
static bool otaAuthed = false;
static bool wifiWanted = false;    // a network is saved and Wi-Fi is switched on
static uint32_t restartAt = 0;     // "restart" command: reboot shortly, after the reply has gone out
static const uint32_t WIFI_ICON_AFTER_MS = 20000;  // offline this long: small amber dot in the corner

static inline bool reached(uint32_t now, uint32_t at) { return (int32_t)(now - at) >= 0; }
// Time since `then`, never negative: a command handled after `now` was read can stamp a later time,
// and plain now - then would wrap to ~49 days (asleep at once, Claude state dropped as stale).
static inline uint32_t since(uint32_t now, uint32_t then) { return (int32_t)(now - then) > 0 ? now - then : 0; }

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
    fidget = FG_NONE;
    if (m == BORED) nextFidgetAt = now + 700;
    if (m == DROWSY) nodStart = 0;
    if (m == SLEEPING) nextTwitchAt = now + random(12000, 30000);
    Serial.printf("mood: %s\n", MOOD_NAMES[m]);
  }
  moodUntil = forMs ? (now + forMs) | 1 : 0;  // |1 so it is never 0
}

static Mood baseMood(uint32_t now) {
  if (claude == CL_WAITING) return ATTENTIVE;  // wakes it up, never dozes while you're needed
  if (claude == CL_WORKING) return FOCUSED;
  uint32_t idle = since(now, lastInteraction);
  if (idle >= SLEEP_AFTER_MS) return SLEEPING;
  if (idle >= DROWSY_AFTER_MS) return DROWSY;
  if (idle >= BORED_AFTER_MS) return BORED;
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
  bool wasAsleep = (mood == SLEEPING || mood == DROWSY);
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
    if (since(now, claudeSeenAt) > stale) {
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
  const uint32_t CLOSE = (mood == DROWSY) ? 230 : 70, OPEN = (mood == DROWSY) ? 400 : 90;  // heavy, slow blinks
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

// ---------- bored, drowsy, asleep ----------

static void startFidget(uint32_t now) {
  // Early on it amuses itself; the longer it's bored, the more it fights sleep (yawns, rapid blinks, shakes).
  static const Fidget EARLY[] = {FG_ROLL, FG_DART, FG_HOP, FG_SQUISH, FG_SIGH, FG_TAP, FG_PEEK, FG_WIGGLE};
  static const Fidget LATE[] = {FG_YAWN, FG_BLINKS, FG_WIGGLE, FG_SIGH, FG_SQUISH, FG_HOP};
  static const uint16_t LEN[] = {0, 1500, 1300, 900, 700, 2000, 800, 1700, 2400, 2400, 700};  // by Fidget
  float b = min(1.0f, since(now, moodChangedAt) / (float)(DROWSY_AFTER_MS - BORED_AFTER_MS));
  static Fidget last = FG_NONE;
  Fidget f;
  do {
    f = (random(100) < (int)(b * 80)) ? LATE[random(6)] : EARLY[random(8)];
  } while (f == last);  // never the same one twice in a row
  fidget = last = f;
  fidgetLen = LEN[f];
  fidgetStart = now;
  fidgetSide = random(2) ? 1 : -1;
  fidgetStep = 0;
}

static void updateFidget(uint32_t now) {
  if (fidget == FG_NONE) {
    if (!reached(now, nextFidgetAt)) return;
    startFidget(now);
  }
  uint32_t t = since(now, fidgetStart);
  if (t >= fidgetLen) {
    fidget = FG_NONE;
    nextFidgetAt = now + random(1500, 4000);
    nextLookAt = now + random(300, 900);
    return;
  }
  float p = (float)t / fidgetLen;  // 0..1 through the fidget
  float bump = sinf(PI * p);       // 0 -> 1 -> 0
  switch (fidget) {
    case FG_ROLL: {  // eye roll: up and all the way round
      float a = p * 2 * PI * fidgetSide;
      targetX = 36 * sinf(a);
      targetY = -24 * cosf(a);
      lidExtra = 0.08f;
      break;
    }
    case FG_DART:  // quick looks side to side
      targetX = ((t / 220) % 2 ? 40 : -40) * fidgetSide;
      targetY = -4;
      break;
    case FG_HOP:  // two little hops
      if (fidgetStep == 0) {
        bounceV = -6;
        fidgetStep = 1;
      } else if (fidgetStep == 1 && t > 420) {
        bounceV = -6;
        fidgetStep = 2;
      }
      break;
    case FG_SQUISH:  // squash and stretch
      squashY = 1 - 0.32f * bump;
      squashX = 1 + 0.18f * bump;
      break;
    case FG_SIGH:  // lids drift down and the eyes sag, then back up
      lidExtra = 0.4f * bump;
      targetX = 0;
      targetY = 10 * bump;
      break;
    case FG_WIGGLE:  // a shake to wake itself up
      jitterX = 7 * sinf(t / 22.0f) * (1 - p);
      break;
    case FG_TAP:  // impatient little bounces, looking down at its feet
      if (t / 280 >= (uint32_t)fidgetStep) {
        bounceV = -2.6f;
        fidgetStep++;
      }
      targetX = 0;
      targetY = 8;
      break;
    case FG_PEEK:  // something over there? narrows its eyes at it
      targetX = 46 * fidgetSide;
      targetY = -14;
      if (p > 0.3f && p < 0.85f) lidExtra = 0.28f;
      break;
    case FG_YAWN: {  // eyes stretch tall, squeeze shut, open again
      if (p < 0.3f) {
        float q = p / 0.3f;
        squashY = 1 + 0.18f * q;
        squashX = 1 - 0.08f * q;
        targetY = -8 * q;
      } else if (p < 0.8f) {
        float q = min(1.0f, (p - 0.3f) / 0.5f * 3);
        squashY = 1.18f - 0.18f * q;
        squashX = 0.92f + 0.08f * q;
        lidExtra = 0.88f * q;
        targetY = 4;
      } else {
        lidExtra = 0.88f * (1 - (p - 0.8f) / 0.2f);
      }
      break;
    }
    case FG_BLINKS:  // three quick blinks to stay awake
      openOverride = 0.07f + 0.93f * fabsf(cosf(PI * t / 233.0f));
      break;
    default:
      break;
  }
}

// 0 when it starts nodding off, 1 when it falls asleep.
static float drowsiness(uint32_t now) {
  return min(1.0f, since(now, moodChangedAt) / (float)(SLEEP_AFTER_MS - DROWSY_AFTER_MS));
}

static void updateDrowsy(uint32_t now) {
  float d = drowsiness(now);
  float base = 0.22f + 0.45f * d;  // where the lids rest: heavier as it goes
  if (!nodStart) {
    nodStart = now;
    nodLen = random(3500, 6000) + (uint32_t)(d * 5000);
  }
  uint32_t t = since(now, nodStart);
  float sink = min(1.0f, (float)t / nodLen);
  sink *= sink;  // slow at first, then the lids drop
  drowsyLid = base + (0.96f - base) * sink;
  targetX = sinf(now / 2500.0f) * 10 * (1 - sink);
  targetY = 4 + 12 * sink;  // the eyes sink as it nods
  if (t >= nodLen) {
    if (d < 0.88f) {  // jolts awake... for now
      bounceV = -6;
      joltUntil = (now + 380) | 1;
      joltSide = random(2) ? 1 : -1;
      nodStart = now;
      nodLen = random(3500, 6000) + (uint32_t)(d * 6000);
    } else {
      drowsyLid = 0.96f;  // too sleepy now: stays shut until it's properly asleep
    }
  }
  if (joltUntil && !reached(now, joltUntil)) {  // wide-eyed for a moment, glancing around
    drowsyLid = base * 0.35f;
    targetX = 26 * joltSide;
    targetY = -6;
  }
}

static void updateMotion(uint32_t now) {
  squashX = squashY = 1;
  lidExtra = 0;
  jitterX = 0;
  openOverride = -1;

  if (mood == SLEEPING) {
    targetX = sinf(now / 7000.0f) * 8;  // shifts a little in its sleep
    targetY = 10;
    if (reached(now, nextTwitchAt)) {
      twitchUntil = now + 450;
      nextTwitchAt = now + random(15000, 40000);
    }
    if (!reached(now, twitchUntil)) jitterX = sinf(now / 28.0f) * 4;  // a dream
  } else if (mood == DROWSY) {
    updateDrowsy(now);
  } else if (mood == SAD) {
    targetY = 14;
  } else if (mood == FOCUSED) {
    // reading: sweep along a line, flick back to the start of the next, glance up to think
    uint32_t t = since(now, workStart) % 9000;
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
  } else {
    if (mood == BORED) updateFidget(now);
    if (fidget == FG_NONE && reached(now, nextLookAt)) {
      if (random(100) < 35) {
        targetX = 0;
        targetY = 0;
      } else {
        targetX = random(-38, 39);
        targetY = random(-22, 23);
      }
      nextLookAt = now + (mood == BORED ? random(600, 2000) : random(900, 3800));  // bored: restless
    }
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
// lid: 0..1 of the eye covered from the top (focused, bored, drowsy, tired, and fidgets like a yawn).
static void drawEye(int cx, int cy, int w, int h, int side, uint16_t col, uint16_t bg, float k, float lid) {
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
    case ANGRY:  // lids slope down toward the middle
      gfx->fillTriangle(outer, top - 2, inner, top - 2, inner, top + (int)(h * 0.5f * k), bg);
      break;
    case SAD:  // lids slope down toward the outside
      gfx->fillTriangle(inner, top - 2, outer, top - 2, outer, top + (int)(h * 0.42f * k), bg);
      break;
    default:
      break;
  }
  if (lid > 0.005f) gfx->fillRect(L, top - 2, R - L, (int)(h * min(lid, 0.97f)) + 2, bg);
}

static float lidAmount(float k) {
  switch (mood) {
    case TIRED: return 0.45f * k;
    case FOCUSED: return 0.24f * k;  // concentrating
    case BORED: return 0.18f * k + lidExtra;  // unimpressed
    case DROWSY: return drowsyLid;
    default: return lidExtra;
  }
}

// Closed eyes: soft curves that rise and fall with its breathing, plus drifting z's.
static void drawSleeping(uint32_t now, int cx, int cy, const EyeColor &c) {
  float br = 0.5f + 0.5f * sinf(now / 700.0f);  // one breath every ~4.4 s
  uint16_t lidCol = rgb565(c.r * 0.7f, c.g * 0.7f, c.b * 0.7f);
  const int r = 34;
  int dot = 3 + (int)(br * 1.5f);
  int bottom = cy + 14 - (int)(br * 4);
  for (int s = -1; s <= 1; s += 2) {
    int ex = cx + s * EYE_GAP / 2 + (int)jitterX;
    int ccy = bottom - r;  // circle centre above: its lower edge is the curve
    for (int a = 28; a <= 152; a += 4) {
      float rad = a * DEG_TO_RAD;
      gfx->fillCircle(ex + (int)(r * cosf(rad)), ccy + (int)(r * sinf(rad)), dot, lidCol);
    }
  }

  for (int i = 0; i < 3; i++) {  // drifting z's
    float p = fmodf(now / 2600.0f + i / 3.0f, 1.0f);
    float fade = 1.0f - p;
    gfx->setTextColor(rgb565(c.r * fade * 0.9f, c.g * fade * 0.9f, c.b * fade * 0.9f));
    gfx->setTextSize(2 + (int)(p * 2.5f));
    gfx->setCursor(240 + (int)(p * 44), 70 - (int)(p * 56));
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
    float k = min(1.0f, since(now, moodChangedAt) / 160.0f);
    float breathe = sinf(now / 900.0f) * 2.0f;
    bool jolt = joltUntil && !reached(now, joltUntil);
    float scale = (mood == SURPRISED) ? 1.15f : (mood == ATTENTIVE) ? 1.1f : jolt ? 1.08f : 1.0f;
    float o = max(openOverride >= 0 ? openOverride : openness(now), 0.07f);
    float lid = lidAmount(k);
    for (int s = -1; s <= 1; s += 2) {
      float persp = 1.0f + s * lookX / 400.0f;  // eye on the side it looks toward is a touch bigger
      int w = (int)(EYE_W * scale * persp * squashX);
      int h = (int)((EYE_H * scale + breathe) * persp * o * squashY);
      drawEye(cx + (int)jitterX + s * EYE_GAP / 2, cy, w, h, s, col, bg, k, lid);
    }
    if (claude == CL_WORKING) drawThinkingDots(now, c);
    if (claude == CL_WAITING) drawQuestion(now, cx, cy);
  }
  drawSessionCount(c);
  drawSparkles(now);
  if (wifiWanted && !wifiUp && since(now, wifiDownSince) > WIFI_ICON_AFTER_MS)
    gfx->fillCircle(8, 8, 3, rgb565(120, 80, 10));  // dim amber: no Wi-Fi, so no word from Claude
  gfx->flush();
}

static void updateBacklight(uint32_t now) {
  uint8_t want = BL_AWAKE;
  if (mood == SLEEPING) want = BL_ASLEEP;
  if (mood == DROWSY) want = BL_AWAKE - (uint8_t)((BL_AWAKE - BL_ASLEEP) * drowsiness(now));  // dims as it nods off
  if (want != backlightNow) {
    backlightNow = want;
    analogWrite(PIN_LCD_BL, want);
  }
}

// ---------- serial commands ----------

static const char *wifiWord() { return !wifiWanted ? "off" : wifiUp ? "on" : "joining"; }

static void printStatus(Print &out) {
  out.printf("desk-buddy v%s mood=%s color=%s claude=%s sessions=%d idle=%lus wifi=%s", FW_VERSION,
             MOOD_NAMES[mood], COLORS[colorIndex].name, CLAUDE_NAMES[claude], claudeSessions,
             (unsigned long)(since(millis(), lastInteraction) / 1000), wifiWord());
  if (wifiUp) out.printf(" ip=%s rssi=%d", WiFi.localIP().toString().c_str(), (int)WiFi.RSSI());
  const esp_partition_t *app = esp_ota_get_running_partition();
  out.printf(" heap=%u up=%lus app=%s\n", (unsigned)ESP.getFreeHeap(), (unsigned long)(millis() / 1000),
             app ? app->label : "?");
}

// ---------- Wi-Fi ----------

static void handleCommand(String raw, Print &out, bool fromNet);

static const char *reasonText(uint8_t r) {
  switch (r) {
    case WIFI_REASON_NO_AP_FOUND: return "network not found (it needs 2.4 GHz)";
    case WIFI_REASON_AUTH_FAIL:
    case WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT:
    case WIFI_REASON_HANDSHAKE_TIMEOUT: return "wrong password?";
    case WIFI_REASON_BEACON_TIMEOUT: return "signal lost";
    case WIFI_REASON_ASSOC_LEAVE: return "left";
    default: return "";
  }
}

static void startWifi() {
  String ssid = prefs.getString("ssid", "");
  wifiWanted = ssid.length() && prefs.getBool("wifi", true);
  wifiUp = false;
  wifiDownSince = millis();
  wifiReason = 0;
  wifiReasonShown = 0;
  if (WiFi.getMode() != WIFI_OFF) WiFi.disconnect(true);
  if (!wifiWanted) {
    WiFi.mode(WIFI_OFF);
    return;
  }
  String pass = prefs.getString("pass", "");
  WiFi.persistent(false);  // the network lives in our own settings, not a second copy in the Wi-Fi driver's
  WiFi.setHostname(HOSTNAME);
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(ssid.c_str(), pass.c_str());
  Serial.printf("wifi: joining %s\n", ssid.c_str());
}

static bool netAuth() {
  if (!netKey.length()) {
    server.send(403, "text/plain", "no access key on the board yet: run tools/wifi_setup.py over USB\n");
    return false;
  }
  if (!server.authenticate("buddy", netKey.c_str())) {
    server.requestAuthentication();
    return false;
  }
  return true;
}

static void drawUpdating(int pct) {
  gfx->fillScreen(0x0000);
  gfx->setTextSize(2);
  gfx->setTextColor(rgb565(200, 200, 200));
  gfx->setCursor(SCREEN_W / 2 - 54, SCREEN_H / 2 - 26);
  gfx->print("updating");
  gfx->drawRoundRect(40, SCREEN_H / 2 + 4, SCREEN_W - 80, 14, 6, rgb565(90, 90, 90));
  int w = (SCREEN_W - 84) * constrain(pct, 0, 100) / 100;
  if (w > 0) gfx->fillRoundRect(42, SCREEN_H / 2 + 6, w, 10, 4, rgb565(90, 255, 150));
  gfx->flush();
}

static void startServer() {
  server.on("/", HTTP_GET, [] { server.send(200, "text/plain", "desk-buddy v" FW_VERSION "\n"); });

  // POST c=<commands, one per line>: same commands as USB (no wifi/key changes). Replies with what they
  // printed plus the status line.
  server.on("/cmd", HTTP_POST, [] {
    if (!netAuth()) return;
    StreamString out;
    String body = server.arg("c");
    int start = 0;
    while (start < (int)body.length()) {
      int nl = body.indexOf('\n', start);
      if (nl < 0) nl = body.length();
      handleCommand(body.substring(start, nl), out, true);
      start = nl + 1;
    }
    printStatus(out);
    server.send(200, "text/plain", (const String &)out);
  });

  // Over-the-air update: multipart upload of desk-buddy.ino.bin (tools/flash.sh does this when no cable).
  server.on(
      "/update", HTTP_POST,
      [] {
        bool authed = otaAuthed;
        otaAuthed = false;  // every upload proves the key again
        if (!authed) {
          if (netAuth()) server.send(400, "text/plain", "no firmware received\n");
          return;
        }
        bool ok = !Update.hasError();
        server.sendHeader("Connection", "close");
        server.send(ok ? 200 : 500, "text/plain", ok ? "OK, restarting\n" : "update failed\n");
        if (ok) {
          Serial.println(F("update: done, restarting"));
          delay(400);
          ESP.restart();
        }
      },
      [] {
        HTTPUpload &up = server.upload();
        if (up.status == UPLOAD_FILE_START) {
          otaAuthed = netKey.length() && server.authenticate("buddy", netKey.c_str());
          if (!otaAuthed) return;
          Serial.printf("update: receiving %s\n", up.filename.c_str());
          drawUpdating(0);
          if (!Update.begin(UPDATE_SIZE_UNKNOWN, U_FLASH)) Update.printError(Serial);
        } else if (!otaAuthed) {
          return;
        } else if (up.status == UPLOAD_FILE_WRITE) {
          if (Update.write(up.buf, up.currentSize) != up.currentSize) Update.printError(Serial);
          static size_t lastDrawn = 0;
          if (up.totalSize - lastDrawn > 64 * 1024 || up.totalSize < lastDrawn) {
            lastDrawn = up.totalSize;
            drawUpdating(min(95, (int)(up.totalSize * 100 / 1300000)));  // size unknown here: a rough bar
          }
        } else if (up.status == UPLOAD_FILE_END) {
          if (Update.end(true)) {
            Serial.printf("update: %u bytes ok\n", (unsigned)up.totalSize);
            drawUpdating(100);
          } else {
            Update.printError(Serial);
          }
        } else if (up.status == UPLOAD_FILE_ABORTED) {
          Update.abort();
          Serial.println(F("update: aborted"));
        }
      });

  server.onNotFound([] { server.send(404, "text/plain", "not found\n"); });
  server.begin();
  if (MDNS.begin(HOSTNAME)) MDNS.addService("http", "tcp", 80);
  netStarted = true;
}

static void updateWifi(uint32_t now) {
  bool up = wifiWanted && WiFi.status() == WL_CONNECTED;
  if (up != wifiUp) {
    wifiUp = up;
    if (up) {
      wifiReasonShown = 0;
      Serial.printf("wifi: connected to %s ip=%s rssi=%d (http://%s.local)\n", WiFi.SSID().c_str(),
                    WiFi.localIP().toString().c_str(), (int)WiFi.RSSI(), HOSTNAME);
      if (!netStarted) startServer();
    } else {
      wifiDownSince = now;
      Serial.println(F("wifi: disconnected"));
    }
  }
  uint8_t r = wifiReason;
  if (!up && wifiWanted && r && r != wifiReasonShown) {
    wifiReasonShown = r;
    Serial.printf("wifi: can't connect, reason %u %s\n", r, reasonText(r));
  }
  if (netStarted) server.handleClient();
}

// Wi-Fi settings, USB only. Names and passwords keep their case; nothing echoes the password or key.
//   wifi                  show the connection
//   wifi ssid <name>      save the network name
//   wifi pass <password>  save the password and connect
//   wifi on | off | forget
//   key <secret>          access key the Mac must send with Wi-Fi commands and updates
static void wifiCommand(String rest, Print &out) {
  rest.trim();
  int sp = rest.indexOf(' ');
  String word = sp < 0 ? rest : rest.substring(0, sp);
  String val = sp < 0 ? String() : rest.substring(sp + 1);
  word.toLowerCase();
  if (word == "") {
    String ssid = prefs.getString("ssid", "");
    out.printf("wifi: %s, network %s, key %s\n", wifiWord(), ssid.length() ? ssid.c_str() : "(none)",
               netKey.length() ? "set" : "not set");
    if (wifiUp) out.printf("wifi: ip=%s rssi=%d http://%s.local\n", WiFi.localIP().toString().c_str(),
                           (int)WiFi.RSSI(), HOSTNAME);
  } else if (word == "ssid" && val.length()) {
    prefs.putString("ssid", val);
    out.printf("wifi: network name saved (%s)\n", val.c_str());
  } else if (word == "pass") {
    prefs.putString("pass", val);
    prefs.putBool("wifi", true);
    out.println(F("wifi: password saved"));
    startWifi();
  } else if (word == "on" || word == "off") {
    prefs.putBool("wifi", word == "on");
    startWifi();
    out.printf("wifi: %s\n", wifiWord());
  } else if (word == "forget") {
    prefs.remove("ssid");
    prefs.remove("pass");
    startWifi();
    out.println(F("wifi: network forgotten"));
  } else {
    out.println(F("wifi: try wifi | wifi ssid <name> | wifi pass <password> | wifi on | wifi off | wifi forget"));
  }
}

static void handleCommand(String raw, Print &out, bool fromNet) {
  raw.trim();
  String cmd = raw;
  cmd.toLowerCase();
  if (!cmd.length()) return;
  uint32_t now = millis();

  if (cmd == "wifi" || cmd.startsWith("wifi ") || cmd == "key" || cmd.startsWith("key ")) {
    if (fromNet) {
      out.println(F("wifi and key settings only over USB"));
    } else if (cmd.startsWith("key")) {
      String val = raw.substring(3);
      val.trim();
      if (val.length()) {
        if (val.length() < 12) {
          out.println(F("key: too short (12+ characters)"));
          return;
        }
        netKey = val;
        prefs.putString("key", val);
      }
      out.printf("key: %s\n", netKey.length() ? "set" : "not set");
    } else {
      wifiCommand(raw.substring(4), out);
    }
  } else if (cmd == "help") {
    out.println(F("commands: poke | mood <neutral|happy|tired|angry|sad|surprised|sleeping|focused|waiting|bored|drowsy> "
                  "[seconds] | color <name|next> | claude <idle|working|waiting|done> [sessions] | "
                  "celebrate | status | version | restart | wifi (USB only: wifi ssid/pass/on/off/forget, key)"));
  } else if (cmd == "poke") {
    poke();
  } else if (cmd == "celebrate") {
    celebrate();
  } else if (cmd.startsWith("claude")) {
    String arg = cmd.substring(6);
    arg.trim();
    if (!arg.length()) {
      printStatus(out);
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
    out.printf("unknown claude state: %s\n", name.c_str());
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
    out.printf("unknown mood: %s\n", name.c_str());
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
    out.printf("unknown color: %s\n", arg.c_str());
  } else if (cmd == "restart") {
    out.println(F("restarting"));
    restartAt = (millis() + 600) | 1;
  } else if (cmd == "status" || cmd == "version") {
    if (!fromNet) printStatus(out);  // over Wi-Fi the status line is always added to the reply
  } else {
    out.printf("unknown: %s (type help)\n", cmd.c_str());
  }
}

static String lineBuf;

static void pollSerial() {
  while (Serial.available()) {
    char ch = (char)Serial.read();
    if (ch == '\r') continue;
    if (ch == '\n') {
      handleCommand(lineBuf, Serial, false);
      lineBuf = "";
    } else if (lineBuf.length() < 120) {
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
  netKey = prefs.getString("key", "");
  WiFi.onEvent([](arduino_event_id_t, arduino_event_info_t info) { wifiReason = info.wifi_sta_disconnected.reason; },
               ARDUINO_EVENT_WIFI_STA_DISCONNECTED);
  startWifi();

  uint32_t now = millis();
  lastInteraction = now;
  scheduleBlink(now);
  scheduleQuirk(now);
  nextLookAt = now + 1500;
  setMood(SURPRISED, 1200);  // wakes up with a little start
  updateBacklight(now);

  Serial.printf("desk-buddy v%s ready. type help\n", FW_VERSION);
}

void loop() {
  static uint32_t lastFrame = 0;
  pollButton(millis());
  pollSerial();
  updateWifi(millis());
  uint32_t now = millis();  // read after the inputs: handling a Wi-Fi request can take a few hundred ms
  if (restartAt && reached(now, restartAt)) ESP.restart();
  updateClaude(now);
  updateMood(now);
  if (now - lastFrame >= FRAME_MS) {
    lastFrame = now;
    updateMotion(now);
    updateLed(now);
    drawFrame(now);
  }
  updateBacklight(millis());
  delay(1);
}

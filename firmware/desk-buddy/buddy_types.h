#pragma once
#include <stdint.h>

// Lives in a header because the Arduino builder puts function prototypes above
// anything declared in the .ino, so these types must exist before that.

struct EyeColor {
  const char *name;
  uint8_t r, g, b;
};

enum Mood {
  NEUTRAL,
  HAPPY,
  TIRED,
  ANGRY,
  SAD,
  SURPRISED,
  SLEEPING,
  FOCUSED,    // Claude is working: reading along, thinking dots
  ATTENTIVE,  // Claude is waiting for you: big eyes, a "?", little hops
  BORED,      // alone a while: half-lidded, fidgets to stay awake
  DROWSY,     // nodding off: lids sink, jolts awake, sinks again, slower each time
  MOOD_COUNT
};

// Little things it does while bored.
enum Fidget { FG_NONE, FG_ROLL, FG_DART, FG_HOP, FG_SQUISH, FG_SIGH, FG_WIGGLE, FG_TAP, FG_PEEK, FG_YAWN, FG_BLINKS };

// What Claude Code on the Mac is doing, sent over USB by tools/claude_hook.py.
enum ClaudeState { CL_IDLE, CL_WORKING, CL_WAITING, CL_COUNT };

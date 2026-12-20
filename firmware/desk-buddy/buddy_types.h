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
  MOOD_COUNT
};

// What Claude Code on the Mac is doing, sent over USB by tools/claude_hook.py.
enum ClaudeState { CL_IDLE, CL_WORKING, CL_WAITING, CL_COUNT };

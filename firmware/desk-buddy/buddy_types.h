#pragma once
// Types live here, not in the .ino: the Arduino build adds function prototypes near the top of the
// .ino, above any types declared in it, so a type used in a function signature must come from a header.
#include <stdint.h>

struct EyeColor {
  const char *name;
  uint8_t r, g, b;
};

enum Mood { NEUTRAL, HAPPY, TIRED, ANGRY, SAD, SURPRISED, SLEEPING, MOOD_COUNT };

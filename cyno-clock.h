#ifndef CYNO_CLOCK_H
#define CYNO_CLOCK_H

#include <stdint.h>

// All timer callbacks run on the sketch loop, never on the Ticker task.
class CynoClock {
  static const uint32_t week = 604800;
  static const uint32_t catchUpLimit = 60;
  uint32_t lastMs = 0;
  uint32_t replay = 0;
  bool started = false;
  void (*onSkip)(uint32_t, uint32_t);

  void advance(uint32_t elapsed, void (*tick)()) {
    // Do not replay a long backlog of relay commands after a clock correction.
    if (elapsed > catchUpLimit) {
      if (onSkip) onSkip(seconds, elapsed - 1);
      seconds = (seconds + elapsed - 1) % week;
      replay = replay >= elapsed ? replay - elapsed + 1 : 0;
      elapsed = 1;
    }
    while (elapsed--) {
      seconds = (seconds + 1) % week;
      if (replay) --replay;
      else tick();
    }
  }

public:
  explicit CynoClock(void (*skip)(uint32_t, uint32_t) = nullptr) : onSkip(skip) {}

  uint32_t seconds = 0;

  // Reads between calls to handle() must not consume pending timer ticks.
  uint32_t read(uint32_t ms) const {
    return started ? (seconds + (ms - lastMs) / 1000) % week : 0;
  }

  void poll(uint32_t ms, void (*tick)()) {
    if (!started) return;
    const uint32_t elapsed = (ms - lastMs) / 1000;
    lastMs += elapsed * 1000;
    advance(elapsed, tick);
  }

  bool sync(const char *payload, uint32_t ms, void (*tick)()) {
    if (!payload || !*payload) return false;
    uint32_t target = 0;
    for (unsigned i = 0; payload[i]; ++i) {
      if (i >= 6 || payload[i] < '0' || payload[i] > '9') return false;
      target = target * 10 + (payload[i] - '0');
    }
    if (target >= week) return false;
    if (!started) {
      started = true;
      seconds = target;
    } else {
      poll(ms, tick);
      // The wire format carries no week number. Use the nearest occurrence.
      const uint32_t forward = (target + week - seconds) % week;
      if (forward <= week / 2) {
        advance(forward, tick);
      } else {
        // Suppress all seconds already processed, even across repeated rewinds.
        replay += week - forward;
        seconds = target;
      }
    }
    lastMs = ms;
    return true;
  }
};

#endif

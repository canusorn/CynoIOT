// Host test: compile with a C++11 compiler and run the resulting executable.
#include "../cyno-clock.h"
#include <assert.h>

static CynoClock clockUnderTest;
static unsigned triggers;
static uint32_t skippedFrom, skippedCount;
static void skipped(uint32_t from, uint32_t count) {
  skippedFrom = from;
  skippedCount = count;
}
static void tick() {
  if (clockUnderTest.seconds == 64800 || clockUnderTest.seconds == 0) ++triggers;
}

int main() {
  CynoClock &c = clockUnderTest;
  c.poll(9000, tick);
  assert(!triggers);
  assert(c.sync("64799", 9000, tick));
  assert(c.sync("64802", 9001, tick));
  assert(triggers == 1);
  assert(c.sync("64798", 9100, tick));
  c.poll(11100, tick);
  assert(c.seconds == 64800 && triggers == 1);
  assert(c.sync("64799", 11100, tick));
  assert(c.sync("64803", 11100, tick));
  assert(c.seconds == 64803 && triggers == 1);

  c = CynoClock();
  assert(c.sync("604799", 0xffffff00U, tick));
  c.poll(744, tick); // millis rollover and Sunday
  assert(c.seconds == 0 && triggers == 2);
  c.poll(1744, tick);
  assert(c.seconds == 1 && triggers == 2);
  assert(!c.sync("", 1744, tick));
  assert(!c.sync("-1", 1744, tick));
  assert(!c.sync("abc", 1744, tick));
  assert(!c.sync("604800", 1744, tick));
  assert(!c.sync("42949672960", 1744, tick));
  assert(c.seconds == 1);
  assert(c.sync("604799", 1744, tick));
  assert(c.sync("0", 1744, tick));
  assert(triggers == 2);
  c.poll(3744, tick);
  assert(c.seconds == 2 && triggers == 2);
  assert(c.sync("65000", 3744, tick));
  assert(triggers == 2); // no backlog on large jumps

  c = CynoClock();
  assert(c.sync("64799", 0, tick));
  c.poll(3100, tick);
  assert(triggers == 3 && c.seconds == 64802);
  c.poll(3999, tick);
  assert(c.seconds == 64802);
  c.poll(4000, tick);
  assert(c.seconds == 64803);
  c = CynoClock(skipped);
  assert(c.sync("604790", 0, tick));
  assert(c.read(10000) == 0 && c.seconds == 604790);
  c.poll(60000, tick);
  assert(!skippedCount && c.seconds == 50 && triggers == 4);
  c.poll(121000, tick);
  assert(skippedFrom == 50 && skippedCount == 60 && c.seconds == 111);
  assert(c.sync("172800", 121000, tick));
  assert(skippedFrom == 111 && skippedCount == 172688 && c.seconds == 172800);
}

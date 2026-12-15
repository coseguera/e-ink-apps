#include "power.h"

#include <Arduino.h>
#include <BoardConfig.h>

#include "screen.h"

namespace {
bool poweredOff = false;
int64_t autoOffMinutes = DEFAULT_AUTOOFF_MINUTES;
unsigned long lastPress = 0;
}  // namespace

void powerOff() {
  drawOffMarker();
  refresh();
  display.deepSleep();
  Serial.flush();
  // Releasing the latch cuts battery power. On USB the chip keeps running.
  digitalWrite(BoardConfig::ACTIVE.power.latch0, LOW);
  delay(100);
  poweredOff = true;
}

bool isPoweredOff() { return poweredOff; }

void setAutoOff(int64_t minutes) { autoOffMinutes = minutes; }

void notePress() { lastPress = millis(); }

bool autoOffDue() { return autoOffMinutes > 0 && millis() - lastPress >= (uint64_t)autoOffMinutes * 60000; }

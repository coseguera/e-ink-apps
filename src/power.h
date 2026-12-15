#pragma once

#include <cstdint>

constexpr int64_t DEFAULT_AUTOOFF_MINUTES = 5;

// Marks the screen OFF and cuts the battery. E-ink keeps the image.
// On USB the chip keeps running, and isPoweredOff() becomes true.
void powerOff();
bool isPoweredOff();

// Auto-off: power off after this many minutes without a button press. 0 means never.
void setAutoOff(int64_t minutes);
void notePress();
bool autoOffDue();

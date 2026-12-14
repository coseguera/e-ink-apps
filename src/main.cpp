#include <Adafruit_GFX.h>
#include <Arduino.h>
#include <BoardConfig.h>
#include <EInkDisplay.h>
#include <Fonts/FreeSansBold24pt7b.h>
#include <InputManager.h>
#include <Preferences.h>

// Pin arguments are ignored; the SDK takes pins from the X4 board profile.
EInkDisplay display(8, 10, 21, 4, 5, 6);

// Lets Adafruit GFX draw text straight into the display's framebuffer
// (landscape 800x480, 1 bit per pixel, bit set = white).
class Canvas : public Adafruit_GFX {
 public:
  Canvas() : Adafruit_GFX(800, 480) {}
  void drawPixel(int16_t x, int16_t y, uint16_t color) override {
    if (x < 0 || y < 0 || x >= width() || y >= height()) return;
    uint8_t& byte = display.getFrameBuffer()[y * display.getDisplayWidthBytes() + x / 8];
    const uint8_t mask = 0x80 >> (x % 8);
    if (color) byte &= ~mask; else byte |= mask;
  }
};

Canvas gfx;
InputManager input;

void setup() {
  BoardConfig::holdPowerRails();
  Serial.begin(115200);

  // Count power-ons in flash so each boot shows a different number.
  Preferences prefs;
  prefs.begin("hello");
  const uint32_t boots = prefs.getUInt("boots", 0) + 1;
  prefs.putUInt("boots", boots);
  prefs.end();

  display.begin();
  display.clearScreen();
  gfx.setFont(&FreeSansBold24pt7b);
  gfx.setTextColor(1);
  gfx.setCursor(300, 255);
  gfx.printf("hello #%lu", (unsigned long)boots);
  display.displayBuffer(EInkDisplay::FULL_REFRESH);
  Serial.printf("hello #%lu drawn\n", (unsigned long)boots);

  input.begin();
}

void showButton(uint8_t button) {
  const char* name = InputManager::getButtonName(button);
  display.clearScreen();
  gfx.setCursor(300, 255);
  gfx.print(name);
  display.displayBuffer(EInkDisplay::FAST_REFRESH);
  Serial.printf("button: %s\n", name);
}

void powerOff() {
  // E-ink keeps the image without power, so the last name stays on screen.
  // Releasing the latch cuts battery power; on USB the chip stays powered.
  display.deepSleep();
  Serial.flush();
  digitalWrite(BoardConfig::ACTIVE.power.latch0, LOW);
}

void loop() {
  input.update();
  for (uint8_t button = 0; button <= InputManager::BTN_POWER; button++) {
    if (input.wasPressed(button)) showButton(button);
  }
  if (input.wasPressed(InputManager::BTN_POWER)) powerOff();
}

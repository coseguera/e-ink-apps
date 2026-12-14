#include <Adafruit_GFX.h>
#include <Arduino.h>
#include <BoardConfig.h>
#include <EInkDisplay.h>
#include <Fonts/FreeSansBold24pt7b.h>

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

void setup() {
  BoardConfig::holdPowerRails();
  Serial.begin(115200);

  display.begin();
  display.clearScreen();
  gfx.setFont(&FreeSansBold24pt7b);
  gfx.setTextColor(1);
  gfx.setCursor(330, 255);
  gfx.print("hello");
  display.displayBuffer(EInkDisplay::FULL_REFRESH);
  Serial.println("hello drawn");
}

void loop() {}

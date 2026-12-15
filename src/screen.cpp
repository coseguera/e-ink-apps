#include "screen.h"

#include <Fonts/FreeSans18pt7b.h>
#include <Fonts/FreeSansBold24pt7b.h>

// Pin arguments are ignored; the SDK takes pins from the X4 board profile.
EInkDisplay display(8, 10, 21, 4, 5, 6);

namespace {

// Lets Adafruit GFX draw straight into the display's framebuffer
// (landscape 800x480, 1 bit per pixel, bit set = white), turning portrait coordinates into the panel's.
class Canvas : public Adafruit_GFX {
 public:
  Canvas() : Adafruit_GFX(800, 480) {}
  void drawPixel(int16_t x, int16_t y, uint16_t color) override {
    if (x < 0 || y < 0 || x >= width() || y >= height()) return;
    if (getRotation() == PORTRAIT) {
      const int16_t panelX = y;
      y = HEIGHT - 1 - x;
      x = panelX;
    }
    uint8_t& byte = display.getFrameBuffer()[y * display.getDisplayWidthBytes() + x / 8];
    const uint8_t mask = 0x80 >> (x % 8);
    if (color) byte &= ~mask; else byte |= mask;
  }
};

Canvas canvas;

}  // namespace

Adafruit_GFX& gfx = canvas;

void screenBegin() {
  display.begin();
  gfx.setRotation(PORTRAIT);
  gfx.setTextColor(1);
  gfx.setTextWrap(false);
}

void refresh(EInkDisplay::RefreshMode mode) { display.displayBuffer(mode); }

void drawError(const char* title, const char* message) {
  Serial.printf("%s: %s\n", title, message);
  display.clearScreen();
  gfx.setFont(&FreeSansBold24pt7b);
  gfx.setCursor(40, 200);
  gfx.print(title);
  gfx.setFont(&FreeSans18pt7b);
  gfx.setCursor(40, 280);
  // Lua error messages can be longer than one line.
  gfx.setTextWrap(true);
  gfx.print(message);
  gfx.setTextWrap(false);
}

void drawOffMarker() {
  // The top rows of the panel are under the bezel in portrait, so the text starts lower.
  gfx.fillRect(gfx.width() - 44, 0, 44, 32, 1);
  gfx.setFont(nullptr);
  gfx.setTextSize(2);
  gfx.setTextColor(0);
  gfx.setCursor(gfx.width() - 40, 12);
  gfx.print("OFF");
  gfx.setTextSize(1);
  gfx.setTextColor(1);
}

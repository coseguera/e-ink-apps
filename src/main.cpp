#include <Adafruit_GFX.h>
#include <Arduino.h>
#include <BoardConfig.h>
#include <EInkDisplay.h>
#include <Fonts/FreeSansBold24pt7b.h>
#include <InputManager.h>
#include <driver/usb_serial_jtag.h>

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

const char* lastButton = "-";
bool shownUsbPower = false;
bool shownUsbData = false;

// The board's USB-detect pin: sees 5 V from any USB cable, even a plain charger.
bool usbPower() {
  const bool high = digitalRead(BoardConfig::ACTIVE.usbDetect) == HIGH;
  return high == BoardConfig::ACTIVE.usbDetectActiveHigh;
}

// True only while a computer is actively talking to the chip over USB.
bool usbData() { return usb_serial_jtag_is_connected(); }

void draw(EInkDisplay::RefreshMode mode) {
  shownUsbPower = usbPower();
  shownUsbData = usbData();
  display.clearScreen();
  gfx.setCursor(150, 170);
  gfx.printf("button: %s", lastButton);
  gfx.setCursor(150, 255);
  gfx.printf("USB power: %s", shownUsbPower ? "yes" : "no");
  gfx.setCursor(150, 340);
  gfx.printf("USB data: %s", shownUsbData ? "yes" : "no");
  display.displayBuffer(mode);
  Serial.printf("button: %s, USB power: %d, USB data: %d\n", lastButton, shownUsbPower, shownUsbData);
}

void setup() {
  BoardConfig::holdPowerRails();
  Serial.begin(115200);
  pinMode(BoardConfig::ACTIVE.usbDetect, INPUT);

  display.begin();
  gfx.setFont(&FreeSansBold24pt7b);
  gfx.setTextColor(1);
  draw(EInkDisplay::FULL_REFRESH);

  input.begin();
}

void powerOff() {
  // E-ink keeps the image without power, so the last screen stays visible.
  // Releasing the latch cuts battery power; on USB the chip stays powered.
  display.deepSleep();
  Serial.flush();
  digitalWrite(BoardConfig::ACTIVE.power.latch0, LOW);
}

void loop() {
  input.update();
  for (uint8_t button = 0; button <= InputManager::BTN_POWER; button++) {
    if (input.wasPressed(button)) {
      lastButton = InputManager::getButtonName(button);
      draw(EInkDisplay::FAST_REFRESH);
    }
  }
  if (input.wasPressed(InputManager::BTN_POWER)) powerOff();

  if (usbPower() != shownUsbPower || usbData() != shownUsbData) draw(EInkDisplay::FAST_REFRESH);
}

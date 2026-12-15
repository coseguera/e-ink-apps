#include <Adafruit_GFX.h>
#include <Arduino.h>
#include <BoardConfig.h>
#include <EInkDisplay.h>
#include <Fonts/FreeSansBold24pt7b.h>
#include <InputManager.h>
#include <PowerManager.h>
#include <esp_sleep.h>

constexpr uint64_t SLEEP_SECONDS = 60;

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

// RTC memory survives deep sleep, but not a power-off.
RTC_DATA_ATTR uint32_t wakes = 0;

// What is on screen, so it can be redrawn after a wake (RAM is lost in deep sleep).
struct Screen {
  char reason[32];
  uint32_t wakes;
  char refresh[16];
  bool usb;
};
RTC_DATA_ATTR Screen shown = {};

void render(const Screen& screen) {
  display.clearScreen();
  gfx.setCursor(150, 140);
  gfx.printf("woke: %s", screen.reason);
  gfx.setCursor(150, 215);
  gfx.printf("wakes: %lu", (unsigned long)screen.wakes);
  gfx.setCursor(150, 290);
  gfx.printf("refresh: %s", screen.refresh);
  gfx.setCursor(150, 365);
  gfx.printf("USB: %s", screen.usb ? "yes, stay awake" : "no, sleep 60 s");
}

constexpr uint64_t LADDER_PINS = (1ULL << InputManager::BUTTON_ADC_PIN_1) | (1ULL << InputManager::BUTTON_ADC_PIN_2);

// The board's USB-detect pin: sees 5 V from any USB cable, even a plain charger.
bool usbPower() {
  const bool high = digitalRead(BoardConfig::ACTIVE.usbDetect) == HIGH;
  return high == BoardConfig::ACTIVE.usbDetectActiveHigh;
}

void powerOff() {
  // E-ink keeps the image without power, so the last screen stays visible.
  // Releasing the latch cuts battery power; on USB the chip stays powered.
  display.deepSleep();
  Serial.flush();
  digitalWrite(BoardConfig::ACTIVE.power.latch0, LOW);
}

void sleep() {
  Serial.printf("sleeping %llu s\n", SLEEP_SECONDS);
  Serial.flush();
  display.deepSleep();
  // Keep the battery switch on while asleep, or the X4 turns itself off.
  gpio_hold_en(static_cast<gpio_num_t>(BoardConfig::ACTIVE.power.latch0));
  esp_sleep_enable_timer_wakeup(SLEEP_SECONDS * 1000000);
  freeink::PowerManager::waitForPowerButtonRelease();
  freeink::PowerManager::armPowerButtonWakeup();
  // The button reader leaves the ladder pins in analog mode, which disables
  // their digital input: asleep they would read LOW and wake at once.
  pinMode(InputManager::BUTTON_ADC_PIN_1, INPUT);
  pinMode(InputManager::BUTTON_ADC_PIN_2, INPUT);
  // A ladder pin only reads LOW for the button that pulls it close to 0 V.
  freeink::PowerManager::armWakeOnPins(LADDER_PINS, /*wakeLow=*/true);
  freeink::PowerManager::deepSleep();
}

void setup() {
  BoardConfig::holdPowerRails();
  Serial.begin(115200);
  pinMode(BoardConfig::ACTIVE.usbDetect, INPUT);

  const esp_sleep_wakeup_cause_t cause = esp_sleep_get_wakeup_cause();
  const uint64_t wakePins = cause == ESP_SLEEP_WAKEUP_GPIO ? esp_sleep_get_gpio_wakeup_status() : 0;

  // Power pressed while asleep: switch off. The screen is already asleep and
  // still shows the last image, so only the battery needs cutting.
  if (wakePins & (1ULL << BoardConfig::ACTIVE.input.power)) {
    digitalWrite(BoardConfig::ACTIVE.power.latch0, LOW);
    while (true) delay(1000);
  }

  char reason[32] = "power-on";
  if (cause == ESP_SLEEP_WAKEUP_TIMER) strcpy(reason, "timer");
  if (cause == ESP_SLEEP_WAKEUP_GPIO) {
    strcpy(reason, "GPIO");
    for (int pin = 0; pin < 6; pin++) {
      if (wakePins & (1ULL << pin)) snprintf(reason + strlen(reason), sizeof(reason) - strlen(reason), " %d", pin);
    }
  }
  if (cause != ESP_SLEEP_WAKEUP_UNDEFINED) wakes++;

  // Experiment: try a different refresh on each wake to see which looks right.
  // "fast+old" first tells the screen what it is showing, since that is lost
  // when the chip restarts, so the fast refresh knows which pixels to change.
  const char* refreshNames[] = {"full", "fast", "fast+old", "half"};
  const EInkDisplay::RefreshMode refreshModes[] = {EInkDisplay::FULL_REFRESH, EInkDisplay::FAST_REFRESH,
                                                   EInkDisplay::FAST_REFRESH, EInkDisplay::HALF_REFRESH};
  const uint8_t test = cause == ESP_SLEEP_WAKEUP_UNDEFINED ? 0 : wakes % 4;

  display.begin();
  gfx.setFont(&FreeSansBold24pt7b);
  gfx.setTextColor(1);
  if (test == 2) {
    render(shown);
    display.cleanupGrayscaleBuffers(display.getFrameBuffer());
  }

  Screen next = {};
  strcpy(next.reason, reason);
  next.wakes = wakes;
  strcpy(next.refresh, refreshNames[test]);
  next.usb = usbPower();
  render(next);
  display.displayBuffer(refreshModes[test]);
  shown = next;
  Serial.printf("woke: %s, wakes: %lu, refresh: %s\n", reason, (unsigned long)wakes, refreshNames[test]);

  input.begin();
}

void loop() {
  input.update();
  if (input.wasPressed(InputManager::BTN_POWER)) powerOff();
  if (!usbPower()) sleep();
}

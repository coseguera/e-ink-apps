#include <Adafruit_GFX.h>
#include <Arduino.h>
#include <BoardConfig.h>
#include <EInkDisplay.h>
#include <Fonts/FreeSans18pt7b.h>
#include <Fonts/FreeSansBold18pt7b.h>
#include <Fonts/FreeSansBold24pt7b.h>
#include <InputManager.h>
#include <PowerManager.h>
#include <esp_sleep.h>

#include "configs.h"

// Without this, luaconf.h misses LLONG_MAX in C++ and stops the build.
#include <climits>

extern "C" {
#include <lauxlib.h>
#include <lua.h>
#include <lualib.h>
}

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

void drawProblem(LoadProblem problem) {
  const char* title = "";
  const char* hint = "";
  switch (problem) {
    case LoadProblem::NoCard:
      title = "No SD card";
      hint = "Insert a card with an /apps folder";
      break;
    case LoadProblem::NoAppsFolder:
      title = "No /apps folder";
      hint = "Create /apps on the SD card";
      break;
    case LoadProblem::NoJsonFiles:
      title = "No apps found";
      hint = "Add .json files to /apps";
      break;
    case LoadProblem::None:
      break;
  }
  gfx.setFont(&FreeSansBold24pt7b);
  gfx.setCursor(40, 200);
  gfx.print(title);
  gfx.setFont(&FreeSans18pt7b);
  gfx.setCursor(40, 280);
  gfx.print(hint);
  Serial.printf("%s: %s\n", title, hint);
}

void drawList(const LoadResult& result) {
  constexpr int16_t LINE_HEIGHT = 42;
  int16_t y = 60;
  // Lines past the bottom of the screen are only in the serial log.
  auto line = [&y](const String& text) {
    Serial.println(text);
    if (y > 470) return;
    gfx.setCursor(40, y);
    gfx.print(text);
    y += LINE_HEIGHT;
  };
  gfx.setFont(&FreeSansBold18pt7b);
  line(String("Apps: ") + result.configs.size());
  gfx.setFont(&FreeSans18pt7b);
  for (const AppConfig& config : result.configs) line(config.name + " (" + config.kind + ")");
  for (const SkippedFile& skipped : result.skipped) line("skipped: " + skipped.file + " (" + skipped.reason + ")");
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
  Serial.printf("woke: %s, wakes: %lu\n", reason, (unsigned long)wakes);
  Serial.printf("heap at boot: free %lu, min free %lu\n", (unsigned long)ESP.getFreeHeap(),
                (unsigned long)ESP.getMinFreeHeap());
  lua_State* lua = luaL_newstate();
  Serial.printf("heap after luaL_newstate: free %lu\n", (unsigned long)ESP.getFreeHeap());
  luaL_openlibs(lua);
  Serial.printf("heap after luaL_openlibs: free %lu, lua uses %d KB\n", (unsigned long)ESP.getFreeHeap(),
                lua_gc(lua, LUA_GCCOUNT, 0));
  lua_close(lua);
  Serial.printf("heap after lua_close: free %lu\n", (unsigned long)ESP.getFreeHeap());

  // The SD card shares the display's SPI bus; the SDK expects it set up first.
  const LoadResult result = loadConfigs();

  display.begin();
  display.clearScreen();
  gfx.setTextColor(1);
  gfx.setTextWrap(false);
  if (result.problem != LoadProblem::None) {
    drawProblem(result.problem);
  } else {
    drawList(result);
  }
  // The SDK turns the first refresh after a restart into HALF anyway (one blink).
  display.displayBuffer(cause == ESP_SLEEP_WAKEUP_UNDEFINED ? EInkDisplay::FULL_REFRESH : EInkDisplay::HALF_REFRESH);

  input.begin();
}

void loop() {
  input.update();
  if (input.wasPressed(InputManager::BTN_POWER)) powerOff();
  if (!usbPower()) sleep();
}

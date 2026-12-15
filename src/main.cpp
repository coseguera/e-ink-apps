#include <Adafruit_GFX.h>
#include <Arduino.h>
#include <BoardConfig.h>
#include <EInkDisplay.h>
#include <Fonts/FreeSans18pt7b.h>
#include <Fonts/FreeSansBold18pt7b.h>
#include <Fonts/FreeSansBold24pt7b.h>
#include <InputManager.h>
#include <PowerManager.h>
#include <SDCardManager.h>
#include <esp_sleep.h>

// Without this, luaconf.h misses LLONG_MAX in C++ and stops the build.
#include <climits>

extern "C" {
#include <lauxlib.h>
#include <lua.h>
#include <lualib.h>
}

constexpr uint64_t SLEEP_SECONDS = 60;
constexpr const char* SCRIPT_PATH = "/apps/hello/main.lua";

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

lua_State* lua = nullptr;

void logHeap(const char* stage) {
  Serial.printf("heap %s: free %lu, min free %lu", stage, (unsigned long)ESP.getFreeHeap(),
                (unsigned long)ESP.getMinFreeHeap());
  if (lua) Serial.printf(", lua %d bytes", lua_gc(lua, LUA_GCCOUNT, 0) * 1024 + lua_gc(lua, LUA_GCCOUNTB, 0));
  Serial.printf(", stack left %u", uxTaskGetStackHighWaterMark(nullptr));
  Serial.println();
}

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

// Lua: text(x, y, s) draws s with its baseline at y.
int luaText(lua_State* L) {
  const int x = luaL_checkinteger(L, 1);
  const int y = luaL_checkinteger(L, 2);
  const char* text = luaL_checkstring(L, 3);
  gfx.setCursor(x, y);
  gfx.print(text);
  return 0;
}

// Starts Lua and runs the script's top level. On failure, draws the error and leaves lua null.
void startLua(const String& source) {
  logHeap("before Lua");
  lua = luaL_newstate();
  logHeap("after luaL_newstate");
  luaL_openlibs(lua);
  logHeap("after luaL_openlibs");
  lua_register(lua, "text", luaText);
  if (luaL_loadbuffer(lua, source.c_str(), source.length(), "@main.lua") != LUA_OK ||
      lua_pcall(lua, 0, 0, 0) != LUA_OK) {
    drawError("Script error", lua_tostring(lua, -1));
    lua_close(lua);
    lua = nullptr;
  }
}

// Clears the screen and calls the script's global function, if it defines one.
// The caller refreshes the screen afterwards.
void callScript(const char* function, const char* arg = nullptr) {
  display.clearScreen();
  gfx.setFont(&FreeSans18pt7b);
  lua_getglobal(lua, function);
  if (!lua_isfunction(lua, -1)) {
    lua_pop(lua, 1);
    return;
  }
  int args = 0;
  if (arg) {
    lua_pushstring(lua, arg);
    args = 1;
  }
  if (lua_pcall(lua, args, 0, 0) != LUA_OK) {
    drawError("Script error", lua_tostring(lua, -1));
    lua_pop(lua, 1);
  }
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
  logHeap("at boot");

  // The SD card shares the display's SPI bus; the SDK expects it set up first.
  const bool card = SdMan.begin();
  const String source = card ? SdMan.readFile(SCRIPT_PATH) : String();

  display.begin();
  gfx.setTextColor(1);
  gfx.setTextWrap(false);
  if (!card) {
    drawError("No SD card", "Insert a card with /apps/hello/main.lua");
  } else if (source.isEmpty()) {
    drawError("No script", "Add /apps/hello/main.lua to the SD card");
  } else {
    startLua(source);
    logHeap("after running main.lua");
  }
  if (lua) {
    callScript("start");
    logHeap("after start()");
  }
  // The SDK turns the first refresh after a restart into HALF anyway (one blink).
  display.displayBuffer(cause == ESP_SLEEP_WAKEUP_UNDEFINED ? EInkDisplay::FULL_REFRESH : EInkDisplay::HALF_REFRESH);

  input.begin();
}

// Power stays with the runtime; the other buttons go to the script's button(name).
struct AppButton {
  uint8_t index;
  const char* name;
};
constexpr AppButton APP_BUTTONS[] = {
    {InputManager::BTN_BACK, "back"}, {InputManager::BTN_CONFIRM, "confirm"}, {InputManager::BTN_LEFT, "left"},
    {InputManager::BTN_RIGHT, "right"}, {InputManager::BTN_UP, "up"},       {InputManager::BTN_DOWN, "down"},
};

void loop() {
  input.update();
  if (input.wasPressed(InputManager::BTN_POWER)) powerOff();
  if (lua) {
    for (const AppButton& button : APP_BUTTONS) {
      if (!input.wasPressed(button.index)) continue;
      callScript("button", button.name);
      display.displayBuffer(EInkDisplay::FAST_REFRESH);
      logHeap("after button()");
      const uint32_t gcStart = micros();
      lua_gc(lua, LUA_GCCOLLECT);
      Serial.printf("full GC took %lu us\n", (unsigned long)(micros() - gcStart));
      logHeap("after full GC");
    }
  }
  if (!usbPower()) sleep();
}

#include <Adafruit_GFX.h>
#include <Arduino.h>
#include <BoardConfig.h>
#include <EInkDisplay.h>
#include <Fonts/FreeSans18pt7b.h>
#include <Fonts/FreeSansBold18pt7b.h>
#include <Fonts/FreeSansBold24pt7b.h>
#include <InputManager.h>
#include <SDCardManager.h>

// Without this, luaconf.h misses LLONG_MAX in C++ and stops the build.
#include <climits>

extern "C" {
#include <lauxlib.h>
#include <lua.h>
#include <lualib.h>
}

constexpr const char* APPS_DIR = "/apps";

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

void powerOff() {
  // E-ink keeps the image without power, so the last screen stays visible.
  // Releasing the latch cuts battery power; on USB the chip stays powered.
  display.deepSleep();
  Serial.flush();
  digitalWrite(BoardConfig::ACTIVE.power.latch0, LOW);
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

String currentApp;
// Set by the draw functions, so the runtime only refreshes when the screen changed.
bool drawn = false;

// Lua: clear() makes the whole screen white.
int luaClear(lua_State* L) {
  display.clearScreen();
  drawn = true;
  return 0;
}

// Lua: text(x, y, s) draws s with its baseline at y.
int luaText(lua_State* L) {
  const int x = luaL_checkinteger(L, 1);
  const int y = luaL_checkinteger(L, 2);
  const char* text = luaL_checkstring(L, 3);
  gfx.setCursor(x, y);
  gfx.print(text);
  drawn = true;
  return 0;
}

void closeApp() {
  if (!lua) return;
  lua_close(lua);
  lua = nullptr;
}

// Shows a Lua error and stops the app. It stays on the error screen until another app opens.
void scriptError() {
  drawError("Script error", lua_tostring(lua, -1));
  closeApp();
}

String scriptPath(const String& app) { return String(APPS_DIR) + "/" + app + "/main.lua"; }

// Calls the script's global function, if it defines one.
void callScript(const char* function, const char* arg = nullptr) {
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
  if (lua_pcall(lua, args, 0, 0) != LUA_OK) scriptError();
}

// Starts the app from scratch on a blank screen. The caller refreshes the screen.
void openApp(const String& app) {
  closeApp();
  currentApp = app;
  display.clearScreen();
  const String path = scriptPath(app);
  const String source = SdMan.readFile(path.c_str());
  if (source.isEmpty()) {
    drawError("No script", path.c_str());
    return;
  }
  lua = luaL_newstate();
  luaL_openlibs(lua);
  lua_register(lua, "clear", luaClear);
  lua_register(lua, "text", luaText);
  if (luaL_loadbuffer(lua, source.c_str(), source.length(), "@main.lua") != LUA_OK ||
      lua_pcall(lua, 0, 0, 0) != LUA_OK) {
    scriptError();
    return;
  }
  callScript("start");
  logHeap("after start()");
}

void setup() {
  BoardConfig::holdPowerRails();
  Serial.begin(115200);
  logHeap("at boot");

  // The SD card shares the display's SPI bus; the SDK expects it set up first.
  const bool card = SdMan.begin();

  display.begin();
  gfx.setTextColor(1);
  gfx.setTextWrap(false);
  if (card) {
    openApp("hello");
  } else {
    drawError("No SD card", "Insert a card with apps in /apps");
  }
  display.displayBuffer(EInkDisplay::FULL_REFRESH);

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
  for (const AppButton& button : APP_BUTTONS) {
    if (!lua || !input.wasPressed(button.index)) continue;
    drawn = false;
    callScript("button", button.name);
    // An error draws its own screen and stops the app.
    if (drawn || !lua) display.displayBuffer(EInkDisplay::FAST_REFRESH);
    logHeap("after button()");
  }
}

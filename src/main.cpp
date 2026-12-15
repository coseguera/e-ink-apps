#include <Adafruit_GFX.h>
#include <Arduino.h>
#include <BoardConfig.h>
#include <EInkDisplay.h>
#include <Fonts/FreeSans18pt7b.h>
#include <Fonts/FreeSansBold18pt7b.h>
#include <Fonts/FreeSansBold24pt7b.h>
#include <InputManager.h>
#include <SDCardManager.h>

#include <algorithm>
#include <vector>

// Without this, luaconf.h misses LLONG_MAX in C++ and stops the build.
#include <climits>

extern "C" {
#include <lauxlib.h>
#include <lua.h>
#include <lualib.h>
}

constexpr const char* APPS_DIR = "/apps";
constexpr const char* LAST_APP_PATH = "/last-app.txt";
// Holding Back this long leaves any app.
constexpr unsigned long LONG_PRESS_MS = 3000;
// Minutes without a button press before powering off. Apps can change it with autooff().
constexpr int64_t DEFAULT_AUTOOFF_MINUTES = 5;
// Rows that fit on the launcher screen. Scrolling is #23.
constexpr int LAUNCHER_ROWS = 9;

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

// Set when Power couldn't cut the power because USB keeps the chip running.
bool poweredOff = false;

// Draws a small "OFF" in the top-right corner, which is kept for the runtime.
void drawOffMarker() {
  gfx.fillRect(800 - 44, 0, 44, 24, 1);
  gfx.setFont(nullptr);
  gfx.setTextSize(2);
  gfx.setTextColor(0);
  gfx.setCursor(800 - 40, 4);
  gfx.print("OFF");
}

void powerOff() {
  // E-ink keeps the image without power, so the last screen stays visible.
  drawOffMarker();
  display.displayBuffer(EInkDisplay::FAST_REFRESH);
  display.deepSleep();
  Serial.flush();
  // Releasing the latch cuts battery power. On USB the chip keeps running.
  digitalWrite(BoardConfig::ACTIVE.power.latch0, LOW);
  delay(100);
  poweredOff = true;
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
bool inLauncher = false;
// Set by quit(); the runtime opens the launcher once the app's callback returns.
bool quitRequested = false;
int64_t autoOffMinutes = DEFAULT_AUTOOFF_MINUTES;
unsigned long lastPress = 0;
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

// Lua: quit() leaves the app for the launcher.
int luaQuit(lua_State* L) {
  quitRequested = true;
  return 0;
}

// Lua: autooff(minutes) powers off after that many minutes without a button press; 0 means never.
int luaAutoOff(lua_State* L) {
  const lua_Integer minutes = luaL_checkinteger(L, 1);
  luaL_argcheck(L, minutes >= 0, 1, "must be 0 or more");
  autoOffMinutes = minutes;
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

void refresh() { display.displayBuffer(EInkDisplay::FAST_REFRESH); }

// App folders that have a main.lua, A to Z.
std::vector<String> listApps() {
  std::vector<String> apps;
  FsFile dir = SdMan.open(APPS_DIR);
  if (!dir || !dir.isDirectory()) return apps;
  char name[64];
  for (FsFile entry = dir.openNextFile(); entry; entry = dir.openNextFile()) {
    // Skips hidden folders, like the ones macOS adds to the card.
    if (entry.isDirectory() && entry.getName(name, sizeof(name)) && name[0] != '.' &&
        SdMan.exists(scriptPath(name).c_str())) {
      apps.emplace_back(name);
    }
    entry.close();
  }
  dir.close();
  std::sort(apps.begin(), apps.end(), [](const String& a, const String& b) { return strcasecmp(a.c_str(), b.c_str()) < 0; });
  return apps;
}

std::vector<String> apps;
int selected = 0;

void drawLauncher() {
  display.clearScreen();
  gfx.setFont(&FreeSansBold18pt7b);
  gfx.setCursor(40, 60);
  gfx.print("Apps");
  gfx.setFont(&FreeSans18pt7b);
  if (apps.empty()) {
    gfx.setCursor(40, 120);
    gfx.print("No apps in /apps on the SD card");
    return;
  }
  for (int i = 0; i < (int)apps.size() && i < LAUNCHER_ROWS; i++) {
    const int y = 120 + i * 40;
    if (i == selected) {
      gfx.setCursor(40, y);
      gfx.print(">");
    }
    gfx.setCursor(80, y);
    gfx.print(apps[i]);
  }
}

// Stops the current app and lists the apps, with the cursor on the current one.
void openLauncher() {
  closeApp();
  inLauncher = true;
  autoOffMinutes = DEFAULT_AUTOOFF_MINUTES;
  apps = listApps();
  selected = 0;
  for (int i = 0; i < (int)apps.size() && i < LAUNCHER_ROWS; i++) {
    if (apps[i] == currentApp) selected = i;
  }
  drawLauncher();
}

// Starts the app from scratch on a blank screen. The caller refreshes the screen.
void openApp(const String& app) {
  closeApp();
  inLauncher = false;
  quitRequested = false;
  autoOffMinutes = DEFAULT_AUTOOFF_MINUTES;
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
  lua_register(lua, "quit", luaQuit);
  lua_register(lua, "autooff", luaAutoOff);
  if (luaL_loadbuffer(lua, source.c_str(), source.length(), "@main.lua") != LUA_OK ||
      lua_pcall(lua, 0, 0, 0) != LUA_OK) {
    scriptError();
    return;
  }
  callScript("start");
  logHeap("after start()");
  if (lua && quitRequested) openLauncher();
}

void launcherButton(const char* name) {
  const int rows = std::min((int)apps.size(), LAUNCHER_ROWS);
  if (strcmp(name, "up") == 0 && selected > 0) {
    selected--;
  } else if (strcmp(name, "down") == 0 && selected + 1 < rows) {
    selected++;
  } else if (strcmp(name, "confirm") == 0 && rows > 0) {
    SdMan.writeFile(LAST_APP_PATH, apps[selected]);
    openApp(apps[selected]);
    refresh();
    return;
  } else if (strcmp(name, "back") == 0 && !currentApp.isEmpty()) {
    openApp(currentApp);
    refresh();
    return;
  } else {
    return;
  }
  drawLauncher();
  refresh();
}

bool hasButtonFunction() {
  lua_getglobal(lua, "button");
  const bool found = lua_isfunction(lua, -1);
  lua_pop(lua, 1);
  return found;
}

void appButton(const char* name) {
  // An app on its error screen, or without button(), can't leave by itself.
  if (!lua || !hasButtonFunction()) {
    if (strcmp(name, "back") == 0) {
      openLauncher();
      refresh();
    }
    return;
  }
  drawn = false;
  quitRequested = false;
  callScript("button", name);
  logHeap("after button()");
  if (lua && quitRequested) {
    openLauncher();
    refresh();
  } else if (drawn || !lua) {
    // An error draws its own screen and stops the app.
    refresh();
  }
}

void press(const char* name) {
  if (inLauncher) {
    launcherButton(name);
  } else {
    appButton(name);
  }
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
    String last = SdMan.readFile(LAST_APP_PATH);
    // Allows a newline at the end, in case the file was edited by hand.
    last.trim();
    if (!last.isEmpty() && SdMan.exists(scriptPath(last).c_str())) {
      openApp(last);
    } else {
      openLauncher();
    }
  } else {
    drawError("No SD card", "Insert a card with apps in /apps");
  }
  display.displayBuffer(EInkDisplay::FULL_REFRESH);

  input.begin();
  lastPress = millis();
}

// Power stays with the runtime; the other buttons go to the script's button(name).
// Back is handled on its own, in loop().
struct AppButton {
  uint8_t index;
  const char* name;
};
constexpr AppButton APP_BUTTONS[] = {
    {InputManager::BTN_CONFIRM, "confirm"}, {InputManager::BTN_LEFT, "left"}, {InputManager::BTN_RIGHT, "right"},
    {InputManager::BTN_UP, "up"},           {InputManager::BTN_DOWN, "down"},
};

// Back was held long enough to open the launcher, so its release isn't a press.
bool backHeld = false;

void loop() {
  input.update();
  if (poweredOff) {
    // Still on USB: only Power does anything, and it starts the device again.
    if (input.wasPressed(InputManager::BTN_POWER)) ESP.restart();
    return;
  }
  if (input.wasPressed(InputManager::BTN_POWER) ||
      (autoOffMinutes > 0 && millis() - lastPress >= (uint64_t)autoOffMinutes * 60000)) {
    powerOff();
    return;
  }
  if (input.wasAnyPressed()) lastPress = millis();
  // A short Back is sent when it's released, so it can be told apart from a long one.
  if (input.isPressed(InputManager::BTN_BACK) && !backHeld && input.getHeldTime() >= LONG_PRESS_MS) {
    backHeld = true;
    if (!inLauncher) {
      openLauncher();
      refresh();
    }
  }
  if (input.wasReleased(InputManager::BTN_BACK)) {
    if (!backHeld) press("back");
    backHeld = false;
  }
  for (const AppButton& button : APP_BUTTONS) {
    if (input.wasPressed(button.index)) press(button.name);
  }
  // Lets the CPU idle between button checks.
  delay(10);
}

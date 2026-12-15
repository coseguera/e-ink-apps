#include "app.h"

#include <Fonts/FreeSans18pt7b.h>
#include <SDCardManager.h>

#include "power.h"
#include "screen.h"

// Without this, luaconf.h misses LLONG_MAX in C++ and stops the build.
#include <climits>

extern "C" {
#include <lauxlib.h>
#include <lua.h>
#include <lualib.h>
}

namespace {

lua_State* lua = nullptr;
// Set by the draw functions, so the screen is only refreshed when it changed.
bool drawn = false;
// Set by quit(); acted on once the app's function returns.
bool quitRequested = false;
// Set by poweroff(); acted on once the app's function returns.
bool powerOffRequested = false;
// The app's timer: timer() is called every timerPeriod ms (0 means off).
// timerLast moves on by whole periods, so the ticks don't drift.
unsigned long timerPeriod = 0;
unsigned long timerLast = 0;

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

// Lua: rect(x, y, w, h) draws a filled black rectangle.
int luaRect(lua_State* L) {
  const int x = luaL_checkinteger(L, 1);
  const int y = luaL_checkinteger(L, 2);
  const int w = luaL_checkinteger(L, 3);
  const int h = luaL_checkinteger(L, 4);
  gfx.fillRect(x, y, w, h, 1);
  drawn = true;
  return 0;
}

// Lua: orientation(name) draws what comes next in "portrait" (480x800) or "landscape" (800x480).
int luaOrientation(lua_State* L) {
  static const char* const names[] = {"portrait", "landscape", nullptr};
  gfx.setRotation(luaL_checkoption(L, 1, nullptr, names) == 0 ? PORTRAIT : LANDSCAPE);
  return 0;
}

// Lua: quit() leaves the app for the launcher.
int luaQuit(lua_State* L) {
  quitRequested = true;
  return 0;
}

// Lua: poweroff() turns the device off, as if Power was pressed.
int luaPowerOff(lua_State* L) {
  powerOffRequested = true;
  return 0;
}

// Lua: autooff(minutes) powers off after that many minutes without a button press; 0 means never.
int luaAutoOff(lua_State* L) {
  const lua_Integer minutes = luaL_checkinteger(L, 1);
  luaL_argcheck(L, minutes >= 0, 1, "must be 0 or more");
  setAutoOff(minutes);
  return 0;
}

// Lua: settimer(seconds) calls the app's timer() every that many seconds; 0 stops it.
int luaSetTimer(lua_State* L) {
  const lua_Integer seconds = luaL_checkinteger(L, 1);
  // A day at most, so the period fits in millis().
  luaL_argcheck(L, seconds >= 0 && seconds <= 86400, 1, "must be 0 to 86400");
  timerPeriod = seconds * 1000;
  timerLast = millis();
  return 0;
}

// Shows the Lua error on the stack and stops the app. It stays on the error screen.
void scriptError() {
  drawError("Script error", lua_tostring(lua, -1));
  drawn = true;
  appClose();
}

bool hasFunction(const char* name) {
  lua_getglobal(lua, name);
  const bool found = lua_isfunction(lua, -1);
  lua_pop(lua, 1);
  return found;
}

// Calls the script's global function, if it defines one, and says what happened.
AppResult call(const char* function, const char* arg = nullptr) {
  drawn = false;
  quitRequested = false;
  powerOffRequested = false;
  if (hasFunction(function)) {
    gfx.setFont(&FreeSans18pt7b);
    lua_getglobal(lua, function);
    int args = 0;
    if (arg) {
      lua_pushstring(lua, arg);
      args = 1;
    }
    if (lua_pcall(lua, args, 0, 0) != LUA_OK) scriptError();
  }
  if (lua && powerOffRequested) return AppResult::PowerOff;
  if (lua && quitRequested) return AppResult::Quit;
  return drawn ? AppResult::Drawn : AppResult::Unchanged;
}

}  // namespace

String appScriptPath(const String& name) { return "/apps/" + name + "/main.lua"; }

bool appExists(const String& name) { return !name.isEmpty() && SdMan.exists(appScriptPath(name).c_str()); }

AppResult appOpen(const String& name) {
  appClose();
  gfx.setRotation(PORTRAIT);
  display.clearScreen();
  const String path = appScriptPath(name);
  const String source = SdMan.readFile(path.c_str());
  if (source.isEmpty()) {
    drawError("No script", path.c_str());
    return AppResult::Drawn;
  }
  lua = luaL_newstate();
  luaL_openlibs(lua);
  lua_register(lua, "clear", luaClear);
  lua_register(lua, "text", luaText);
  lua_register(lua, "rect", luaRect);
  lua_register(lua, "orientation", luaOrientation);
  lua_register(lua, "quit", luaQuit);
  lua_register(lua, "poweroff", luaPowerOff);
  lua_register(lua, "autooff", luaAutoOff);
  lua_register(lua, "settimer", luaSetTimer);
  if (luaL_loadbuffer(lua, source.c_str(), source.length(), "@main.lua") != LUA_OK ||
      lua_pcall(lua, 0, 0, 0) != LUA_OK) {
    scriptError();
    return AppResult::Drawn;
  }
  const AppResult result = call("start");
  logHeap("after start()");
  // The screen was cleared for the app, so it needs a refresh even if start() drew nothing.
  return result == AppResult::Quit ? result : AppResult::Drawn;
}

void appClose() {
  timerPeriod = 0;
  if (!lua) return;
  lua_close(lua);
  lua = nullptr;
}

AppResult appButton(const char* name) {
  // An app on its error screen, or without button(), can't leave or power off by itself.
  if (!lua || !hasFunction("button")) {
    if (strcmp(name, "back") == 0) return AppResult::Quit;
    if (strcmp(name, "power") == 0) return AppResult::PowerOff;
    return AppResult::Unchanged;
  }
  const AppResult result = call("button", name);
  logHeap("after button()");
  return result;
}

AppResult appTimer() {
  if (!lua || timerPeriod == 0 || millis() - timerLast < timerPeriod) return AppResult::Unchanged;
  timerLast += timerPeriod;
  const AppResult result = call("timer");
  logHeap("after timer()");
  return result;
}

void logHeap(const char* stage) {
  Serial.printf("heap %s: free %lu, min free %lu", stage, (unsigned long)ESP.getFreeHeap(),
                (unsigned long)ESP.getMinFreeHeap());
  if (lua) Serial.printf(", lua %d bytes", lua_gc(lua, LUA_GCCOUNT, 0) * 1024 + lua_gc(lua, LUA_GCCOUNTB, 0));
  Serial.printf(", stack left %u", uxTaskGetStackHighWaterMark(nullptr));
  Serial.println();
}

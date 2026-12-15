#include <Arduino.h>
#include <BoardConfig.h>
#include <InputManager.h>
#include <SDCardManager.h>

#include "app.h"
#include "launcher.h"
#include "power.h"
#include "screen.h"

constexpr const char* LAST_APP_PATH = "/last-app.txt";
// Holding Back this long leaves any app, and holding Power this long powers off.
constexpr unsigned long LONG_PRESS_MS = 3000;

InputManager input;

// The app on screen, or the one the launcher returns to.
String currentApp;
bool inLauncher = false;
// Back was held long enough to open the launcher, so its release isn't a press.
bool backHeld = false;
// The same for Power. Also set at boot if Power is still held from switching the device on.
bool powerHeld = false;

// The caller refreshes the screen after these two.

void showLauncher() {
  appClose();
  inLauncher = true;
  setAutoOff(DEFAULT_AUTOOFF_MINUTES);
  launcherOpen(currentApp);
}

void showApp(const String& name) {
  inLauncher = false;
  currentApp = name;
  setAutoOff(DEFAULT_AUTOOFF_MINUTES);
  if (appOpen(name) == AppResult::Quit) showLauncher();
}

// After the app was called: refreshes the screen if it changed, opens the launcher if the app quit,
// or powers off.
void afterApp(AppResult result) {
  if (result == AppResult::Unchanged) return;
  if (result == AppResult::PowerOff) {
    powerOff();
    return;
  }
  if (result == AppResult::Quit) showLauncher();
  refresh();
}

// Sends a button to the launcher or the app, and refreshes the screen if it changed.
void press(const char* name) {
  // An earlier button in the same loop() may have powered off.
  if (isPoweredOff()) return;
  if (inLauncher && strcmp(name, "power") == 0) {
    powerOff();
    return;
  }
  if (!inLauncher) {
    afterApp(appButton(name));
    return;
  }
  String app;
  const LauncherResult result = launcherButton(name, app);
  if (result == LauncherResult::Unchanged) return;
  if (result == LauncherResult::Open) {
    if (app != currentApp) SdMan.writeFile(LAST_APP_PATH, app);
    showApp(app);
  }
  refresh();
}

// A short Back is sent when it's released, so it can be told apart from a long one,
// which opens the launcher from any app.
void handleBack() {
  if (input.isPressed(InputManager::BTN_BACK) && !backHeld && input.getHeldTime() >= LONG_PRESS_MS) {
    backHeld = true;
    if (!inLauncher) {
      showLauncher();
      refresh();
    }
  }
  if (input.wasReleased(InputManager::BTN_BACK)) {
    if (!backHeld) press("back");
    backHeld = false;
  }
}

// Power works the same way: a short one goes to the app, and a long one powers off from any app.
void handlePower() {
  if (input.isPressed(InputManager::BTN_POWER) && !powerHeld && input.getPowerButtonHeldTime() >= LONG_PRESS_MS) {
    powerHeld = true;
    powerOff();
    return;
  }
  if (input.wasReleased(InputManager::BTN_POWER)) {
    if (!powerHeld) press("power");
    powerHeld = false;
  }
}

void setup() {
  BoardConfig::holdPowerRails();
  Serial.begin(115200);
  logHeap("at boot");

  // The SD card shares the display's SPI bus; the SDK expects it set up first.
  const bool card = SdMan.begin();
  screenBegin();
  if (card) {
    String last = SdMan.readFile(LAST_APP_PATH);
    // Allows a newline at the end, in case the file was edited by hand.
    last.trim();
    if (appExists(last)) {
      showApp(last);
    } else {
      showLauncher();
    }
  } else {
    drawError("No SD card", "Insert a card with apps in /apps");
  }
  refresh(EInkDisplay::FULL_REFRESH);

  input.begin();
  powerHeld = input.isPowerButtonPhysicallyPressed();
  notePress();
}

// Back and Power are handled in handleBack() and handlePower().
struct Button {
  uint8_t index;
  const char* name;
};
constexpr Button BUTTONS[] = {
    {InputManager::BTN_CONFIRM, "confirm"}, {InputManager::BTN_LEFT, "left"}, {InputManager::BTN_RIGHT, "right"},
    {InputManager::BTN_UP, "up"},           {InputManager::BTN_DOWN, "down"},
};

void loop() {
  input.update();
  if (isPoweredOff()) {
    // Still on USB: only Power does anything, and it starts the device again.
    if (input.wasPressed(InputManager::BTN_POWER)) ESP.restart();
    return;
  }
  if (autoOffDue()) {
    powerOff();
    return;
  }
  if (input.wasAnyPressed()) notePress();
  handlePower();
  if (isPoweredOff()) return;
  handleBack();
  for (const Button& button : BUTTONS) {
    if (input.wasPressed(button.index)) press(button.name);
  }
  // Timer ticks aren't button presses, so they don't hold off auto-off.
  if (!inLauncher && !isPoweredOff()) afterApp(appTimer());
  // Lets the CPU idle between button checks.
  delay(10);
}

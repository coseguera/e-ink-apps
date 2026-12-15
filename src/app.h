#pragma once

#include <WString.h>

// Runs one Lua app at a time, from /apps/<name>/main.lua.
// Apps only draw into the framebuffer; the caller refreshes the screen.

String appScriptPath(const String& name);
bool appExists(const String& name);

enum class AppResult {
  Unchanged,
  Drawn,
  // The app called quit(), or it can't handle Back (error screen, no button()).
  Quit,
  // The app called poweroff().
  PowerOff,
};

// Starts the app from scratch on a blank screen, in portrait. Script errors are drawn on the screen.
// poweroff() in start() is ignored.
AppResult appOpen(const String& name);
void appClose();
// Sends a button to the app's button(name).
AppResult appButton(const char* name);
// Calls the app's timer() if the timer set with settimer() is due.
AppResult appTimer();

void logHeap(const char* stage);

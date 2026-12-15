#pragma once

#include <WString.h>

// The app list, drawn by the runtime. It only draws into the framebuffer; the caller refreshes the screen.

// Lists the apps, with the cursor on `current` (the app Back returns to; empty if none).
void launcherOpen(const String& current);

enum class LauncherResult {
  Unchanged,
  Drawn,
  // Open the app in `app`: the one picked with Confirm, or the current one on Back.
  Open,
};

LauncherResult launcherButton(const char* name, String& app);

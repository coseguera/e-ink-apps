#include "launcher.h"

#include <Fonts/FreeSans18pt7b.h>
#include <Fonts/FreeSansBold18pt7b.h>
#include <SDCardManager.h>

#include <algorithm>
#include <vector>

#include "app.h"
#include "screen.h"

namespace {

// Rows that fit on the screen. Scrolling is #23.
constexpr int ROWS = 17;

std::vector<String> apps;
String current;
int selected = 0;

// App folders that have a main.lua, A to Z.
std::vector<String> listApps() {
  std::vector<String> names;
  FsFile dir = SdMan.open("/apps");
  if (!dir || !dir.isDirectory()) return names;
  char name[64];
  for (FsFile entry = dir.openNextFile(); entry; entry = dir.openNextFile()) {
    // Skips hidden folders, like the ones macOS adds to the card.
    if (entry.isDirectory() && entry.getName(name, sizeof(name)) && name[0] != '.' && appExists(name)) {
      names.emplace_back(name);
    }
    entry.close();
  }
  dir.close();
  std::sort(names.begin(), names.end(),
            [](const String& a, const String& b) { return strcasecmp(a.c_str(), b.c_str()) < 0; });
  return names;
}

int rows() { return std::min((int)apps.size(), ROWS); }

void draw() {
  display.clearScreen();
  gfx.setFont(&FreeSansBold18pt7b);
  gfx.setCursor(40, 60);
  gfx.print("Apps");
  gfx.setFont(&FreeSans18pt7b);
  if (apps.empty()) {
    gfx.setCursor(40, 120);
    gfx.print("No apps in /apps");
    gfx.setCursor(40, 160);
    gfx.print("on the SD card");
    return;
  }
  for (int i = 0; i < rows(); i++) {
    const int y = 120 + i * 40;
    if (i == selected) {
      gfx.setCursor(40, y);
      gfx.print(">");
    }
    gfx.setCursor(80, y);
    gfx.print(apps[i]);
  }
}

}  // namespace

void launcherOpen(const String& currentApp) {
  gfx.setRotation(PORTRAIT);
  current = currentApp;
  apps = listApps();
  selected = 0;
  for (int i = 0; i < rows(); i++) {
    if (apps[i] == current) selected = i;
  }
  draw();
}

LauncherResult launcherButton(const char* name, String& app) {
  if (strcmp(name, "up") == 0 && selected > 0) {
    selected--;
  } else if (strcmp(name, "down") == 0 && selected + 1 < rows()) {
    selected++;
  } else if (strcmp(name, "confirm") == 0 && rows() > 0) {
    app = apps[selected];
    return LauncherResult::Open;
  } else if (strcmp(name, "back") == 0 && !current.isEmpty()) {
    app = current;
    return LauncherResult::Open;
  } else {
    return LauncherResult::Unchanged;
  }
  draw();
  return LauncherResult::Drawn;
}

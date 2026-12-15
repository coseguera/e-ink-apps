#pragma once

#include <Arduino.h>
#include <ArduinoJson.h>

#include <vector>

// One app instance, loaded from /apps/<file>.json on the SD card.
struct AppConfig {
  String kind;
  String name;  // falls back to the file name without .json
  String file;
  JsonDocument json;  // the whole file, so each kind can read its own fields
};

struct SkippedFile {
  String file;
  String reason;
};

enum class LoadProblem { None, NoCard, NoAppsFolder, NoJsonFiles };

struct LoadResult {
  LoadProblem problem = LoadProblem::None;
  std::vector<AppConfig> configs;
  std::vector<SkippedFile> skipped;
};

LoadResult loadConfigs();

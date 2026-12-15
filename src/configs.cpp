#include "configs.h"

#include <SDCardManager.h>

#include <algorithm>

LoadResult loadConfigs() {
  LoadResult result;
  if (!SdMan.begin()) {
    result.problem = LoadProblem::NoCard;
    return result;
  }
  // listFiles() returns an empty list for a missing folder too, so check first.
  if (!SdMan.exists("/apps")) {
    result.problem = LoadProblem::NoAppsFolder;
    return result;
  }

  std::vector<String> files;
  for (const String& file : SdMan.listFiles("/apps")) {
    String lower = file;
    lower.toLowerCase();
    // macOS leaves "._name.json" files on the card; they aren't real configs.
    if (lower.endsWith(".json") && !file.startsWith("._")) files.push_back(file);
  }
  if (files.empty()) {
    result.problem = LoadProblem::NoJsonFiles;
    return result;
  }
  std::sort(files.begin(), files.end());

  for (const String& file : files) {
    const String text = SdMan.readFile(("/apps/" + file).c_str());
    if (text.isEmpty()) {
      result.skipped.push_back({file, "can't read"});
      continue;
    }
    AppConfig config;
    config.file = file;
    if (deserializeJson(config.json, text) || !config.json.is<JsonObject>()) {
      result.skipped.push_back({file, "invalid JSON"});
      continue;
    }
    config.kind = config.json["kind"] | "";
    if (config.kind.isEmpty()) {
      result.skipped.push_back({file, "no kind"});
      continue;
    }
    config.name = config.json["name"] | file.substring(0, file.length() - 5);
    result.configs.push_back(std::move(config));
  }
  return result;
}

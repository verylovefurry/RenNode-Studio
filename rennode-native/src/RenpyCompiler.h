#pragma once
#include <map>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "Json.h"

// Port of rennode-studio/shared/renpyCompiler.ts: node graph (normalized project JSON) → Ren'Py scripts.
// Output must stay byte-identical to the TypeScript compiler (tests/golden).

struct CompiledScriptFile {
  std::string scriptId;
  std::string fileName;
  std::string content;
};

struct FontPatch {
  std::optional<std::string> textFont, nameFont, interfaceFont;
};

struct CompiledRenpyBundle {
  std::vector<CompiledScriptFile> scriptFiles;
  std::string charactersRpy;
  std::string transformsRpy;
  std::optional<std::string> uiPresetsRpy;  // empty when the project does not use the studio's screens
  std::string pluginsRpy;
  FontPatch fontPatch;
  std::vector<std::pair<std::string, std::string>> varNameMap;  // insertion order, like a JS Map
};

// Deterministic identifier assignment shared by the compiler and the parser.
struct IdentMaps {
  std::unordered_map<std::string, std::string> charCode;   // character id → Character variable
  std::unordered_map<std::string, std::string> spriteTag;  // sprite id → image attribute
  std::unordered_map<std::string, std::string> bgTag;      // background id → image name
  std::vector<std::pair<std::string, std::string>> varIdent;  // variable name → Ren'Py identifier (ordered)
  const std::string* var(const std::string& name) const;
};

std::string ToSafeIdent(const std::string& raw, const std::string& prefix = "id", std::unordered_set<std::string>* used = nullptr);
std::string ToGameAssetPath(const std::string& relPath);
std::string AsciiAssetName(const std::string& rel);
std::string SanitizeImageTag(const std::string& raw);
std::string CompileDialogueTextToRenpy(const std::string& rawText, const std::vector<std::pair<std::string, std::string>>* varNameMap);
std::vector<std::pair<std::string, std::string>> ScriptEntryLabels(const Json& scripts);
IdentMaps BuildIdentMaps(const Json& project);

CompiledRenpyBundle CompileProjectToRenpy(const Json& project);

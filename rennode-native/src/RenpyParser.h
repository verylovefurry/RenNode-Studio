#pragma once
#include <functional>
#include <optional>
#include <string>
#include <unordered_set>
#include <vector>

#include "Json.h"

// Port of rennode-studio/shared/renpyParser.ts: Ren'Py script → node graph. Output (nodes, edges,
// preamble, …) must match the TypeScript parser exactly (tests/golden/parser).

struct SpriteRef {
  std::string characterId, spriteId;
};

struct ParseResolvers {
  std::function<std::optional<std::string>(const std::string& ident)> speaker;
  std::function<std::optional<SpriteRef>(const std::vector<std::string>& words)> sprite;
  std::function<std::optional<std::string>(const std::string& tag)> characterByTag;
  std::function<std::optional<std::string>(const std::vector<std::string>& words)> background;
  std::function<std::optional<std::string>(const std::string& path, const std::string& channel)> audio;
  std::function<std::optional<std::string>(const std::string& path)> video;
  std::function<std::optional<std::string>(const std::string& ident)> variableName;
};

struct ParseOptions {
  std::string scriptId;
  std::string idPrefix;
  ParseResolvers* resolvers = nullptr;
  std::optional<double> originY;
};

struct ParsedScript {
  std::string preamble, epilogue;
  Json nodes = Json::Array();
  Json edges = Json::Array();
  std::vector<std::string> warnings, labels;
  int codeNodeCount = 0;
  Json toJson() const;  // same shape as the TypeScript ParsedScript
};

ParsedScript ParseRenpyScript(const std::string& source, const ParseOptions& opts);

// Resolvers backed by a project's characters/backgrounds/audio; unknown speakers become external characters.
struct ProjectResolvers {
  ParseResolvers resolvers;
  Json newCharacters = Json::Array();
};
// The returned object owns the lookup tables the resolvers capture; keep it alive while parsing.
std::shared_ptr<ProjectResolvers> CreateProjectResolvers(const Json& project, const std::string& idPrefix);

std::string StripStudioGeneratedLines(const std::string& source, const std::unordered_set<std::string>& studioVarIdents);
std::optional<std::string> RenpyBodyToStudioText(const std::string& body, const std::function<std::optional<std::string>(const std::string&)>& variableName);

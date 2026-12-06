#pragma once
#include <string>

#include "Json.h"

// Port of rennode-studio/shared/projectDefaults.ts (factories and normalizeProject). Key order of every
// object matches the TypeScript literals, so a normalized project serializes byte-identically.

Json CreateDefaultFontSettings();
Json CreateDefaultUiLayout();
Json CreateDefaultQuickButtons(double centerX = 0.5, double bottomY = 0.995);
Json CreateDefaultQuickStyle();
Json CreateDefaultNavButtons();
Json CreateDefaultFileSlots();
Json CreateDefaultGameMenu(const std::string& id);
Json CreateDefaultGameMenus();
Json CreateDefaultTitleScreen(const std::string& gameTitle);
Json CreateDefaultTitleScreen();  // default title ("새 비주얼 노벨", translated)
Json CreateDefaultGuiPreset();
Json CreateStarGuiPreset();
Json CreateDefaultScriptFile();
Json CreateScriptStartNode(const std::string& scriptId, const std::string& title);
// `updatedAt` is the ISO time to stamp (the TypeScript version uses the current time).
Json CreateBlankProject(const std::string& id, const std::string& name, const std::string& updatedAt, const std::string& sdkPath = "");

// Brings a project loaded from disk up to the current schema; returns whether anything changed.
bool NormalizeProject(Json& project);

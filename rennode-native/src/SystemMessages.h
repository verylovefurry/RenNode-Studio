#pragma once
#include <string>
#include <vector>

#include "Json.h"

// Built-in Ren'Py confirmation prompts (layout.* in 00layout.rpy) and confirm screen Yes/No labels.
// Automatically localized to RenNode Studio's active UI language (`ko`, `en`, `ja`, `zh-Hans`, `zh-Hant`),
// and individually customizable per project under `project["settings"]["systemMessages"]`.

struct SystemMessageDef {
  const char* key;         // JSON key in settings.systemMessages
  const char* layoutAttr;  // Ren'Py `layout.<ATTR>` name, or nullptr for Yes/No buttons
  const char* labelKo;     // Korean UI label (tx key)
  const char* originalEn;  // Exact Ren'Py default English string (with \n escaped for display)
  const char* rawEn;       // Exact Ren'Py default English string (real newline)
  const char* defKo;
  const char* defEn;
  const char* defJa;
  const char* defZhHans;
  const char* defZhHant;
};

const std::vector<SystemMessageDef>& AllSystemMessageDefs();

// Default localized string for `key` in `lang` ("ko" | "en" | "ja" | "zh-Hans" | "zh-Hant").
std::string DefaultSystemMessage(const std::string& key, const std::string& lang);

// Returns the project's custom override if non-empty, otherwise DefaultSystemMessage(key, lang).
std::string ResolveSystemMessage(const Json& project, const std::string& key, const std::string& lang);

// Generates `game/rennode_system_messages.rpy` overriding Ren'Py's `layout.*` prompts and Yes/No buttons.
std::string CompileSystemMessagesRpy(const Json& project, const std::string& lang);

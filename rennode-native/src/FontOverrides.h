#pragma once
#include <string>
#include <utility>
#include <vector>

#include "Json.h"

// Individual font choices on top of the project font roles (shared/fontOverrides.ts): warned about
// before a role change that would not reach them, and cleared when the new role should apply everywhere.
// Roles: "global", "dialogue", "name", "ui", "title".

struct FontOverrideGroup {
  std::wstring label;
  int count = 0;
};

// Places with their own font that a change of `role` would not reach.
std::vector<FontOverrideGroup> FontOverrides(const Json& project, const std::string& role);
// Removes those individual fonts so they inherit the role again.
void ClearFontOverrides(Json& project, const std::string& role);
// Sets a role ("" = inherit), optionally clearing the overrides first.
void SetFontRole(Json& project, const std::string& role, const std::string& ref, bool clearOverrides);
// Every place using a project font (roles, characters, text nodes, preset elements).
int FontUsageCount(const Json& project, const std::string& fontId);
// Drops a project font and every reference to it.
void DeleteProjectFont(Json& project, const std::string& fontId);

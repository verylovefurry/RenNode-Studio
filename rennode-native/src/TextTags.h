#pragma once
#include <string>
#include <vector>

// Text-effect (@) and window/progress (#) tag suggestions of the dialogue editor
// (rennode-studio/shared/textTags.ts TEXT_EFFECT_SUGGESTIONS / WINDOW_TAG_SUGGESTIONS).
struct TagSuggestion {
  std::wstring keyword, label, description, insertText, category;
  int cursorOffset = 0;  // from the end of the inserted text
};

// '@' → text effects; '#' → project variables first, then window tags. Filtered by the typed query
// (keyword, label, description or category containing it, case-insensitive).
std::vector<TagSuggestion> TagSuggestions(wchar_t trigger, const std::vector<std::string>& variableNames, const std::wstring& query);

// Finds an @ or # being typed just before the caret: (?:^|\s)([@#])([^\s@#{}[\]]*)$ on text[0, caret).
bool DetectTagTrigger(const std::wstring& text, int caret, wchar_t& trigger, int& start, std::wstring& query);

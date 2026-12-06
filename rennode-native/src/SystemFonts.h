#pragma once
#include <functional>
#include <string>
#include <vector>

#include "Dialogs.h"
#include "Json.h"

// Native Windows OpenType/TrueType system font scanner + project importer + searchable picker modal
// (port of core/systemFonts.ts, core/studioService.ts addSystemFont, and src/components/FontSettings.tsx).

struct SystemFontFace {
  std::string key;              // filePath#faceIndex
  std::string family;           // English/typographic family name
  std::string localizedFamily;  // Korean localized family if available, else family
  std::string style;            // Regular, Bold, Light, ...
  std::wstring filePath;        // full path on disk
  int faceIndex = 0;
};

// Scans %WINDIR%\Fonts and %LOCALAPPDATA%\Microsoft\Windows\Fonts once per session.
const std::vector<SystemFontFace>& ListSystemFonts();

// Copies the selected system font into <projectDir>/assets/fonts/ and adds an entry to project["fonts"]
// (or returns the existing entry id if already imported).
bool AddSystemFontToProject(const std::wstring& projectDir,
                            Json& project,
                            const SystemFontFace& face,
                            std::string& outFontId,
                            std::wstring& error);

// Searchable modal dialog showing installed system fonts, each previewed in its own typeface.
class FontPickerDialog : public ModalDialog {
 public:
  FontPickerDialog() { prefix_ = "sfp:"; }
  void open(const std::wstring& title, std::function<void(const SystemFontFace&)> onPicked);
  bool wheel(float x, float y, float delta) override;
  bool key(UINT vk) override;

 private:
  float panelWidth() const override { return 520.0f; }
  std::wstring title() const override { return title_; }
  Glyph titleGlyph() const override { return Glyph::Type; }
  void paintBody() override;

  std::wstring title_;
  std::wstring query_;
  std::function<void(const SystemFontFace&)> onPicked_;
  float listScroll_ = 0.0f;
  float listH_ = 0.0f;
  RectF listRect_;
};

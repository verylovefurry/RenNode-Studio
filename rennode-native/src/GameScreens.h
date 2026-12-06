#pragma once
#include <functional>
#include <string>
#include <vector>

#include "Gfx.h"
#include "GuiModel.h"
#include "Json.h"

// Draws the Ren'Py screens of a GUI preset (port of components/stage/GameScreens.tsx). Coordinates are
// game pixels (0..W, 0..H of the project resolution); the caller sets the Gfx transform that maps them
// onto the stage. In edit mode every movable element is recorded so the editor can select and drag it.

using AssetPathFn = std::function<std::wstring(const std::string&)>;

// CSS colour ("#fff", "#rrggbb", "#rrggbbaa", "rgb()/rgba()", a few names) as 0xAARRGGBB.
uint32_t CssColor(const std::string& s, uint32_t fallback);

struct ScreenFonts {
  FontSpec dialogue, name, ui, title;
};
// Font of the first set reference (`builtin:` and unknown fonts fall back to Malgun Gothic like the CSS stack).
FontSpec FontFor(const Json& project, const AssetPathFn& asset, std::initializer_list<const Json*> refs);
ScreenFonts PreviewFonts(const Json& project, const AssetPathFn& asset, const Json* speaker);
// The character used for preview samples: the first with a sprite, else the first.
const Json* SampleCharacter(const Json& project);

enum class Resize { None, Width, Both, Aspect };

struct ScreenItem {
  std::string id;
  std::wstring label;
  RectF rect;   // element box (game pixels)
  RectF frame;  // the box positions are fractions of: the screen, or one save slot
  float ax = 0, ay = 0;  // anchor inside the element
  Resize resize = Resize::None;
  GuiBox box;
  bool hidden = false;
  bool outlineHint = false;  // drawn with a faint dashed outline while not selected (content areas)
};

struct SayContent {
  std::wstring speaker;  // empty: no name box
  uint32_t speakerColor = 0;  // 0: the preset's name colour
  std::wstring dialogue;
  std::vector<RichSpan> dialogueSpans;
  bool showDialogue = true;  // false hides the text window
  bool showAdvance = false;  // pulsing next-line indicator in playtest
  std::vector<std::wstring> choices;
  int hoveredChoice = -1;
  bool quickMenu = true;
};

class ScreenPainter {
 public:
  ScreenPainter(Gfx& g, const Json& project, AssetPathFn asset);
  float W = 1280, H = 720;
  bool edit = true;
  float cssPx = 1;  // game pixels per CSS pixel on screen (text shadows, fixed paddings)
  std::vector<ScreenItem> items;
  // Interactive hit rectangles (in game pixels) recorded when edit == false for StageView playtest.
  struct CustomButtonHit {
    RectF rect;
    std::string action;
    std::string arg;
  };
  std::vector<std::pair<RectF, int>> choiceHits;
  std::vector<std::pair<RectF, std::string>> titleHits;
  std::vector<CustomButtonHit> customButtonHits;
  std::string hoveredTitleAction;
  float mouseGameX = -10000.0f, mouseGameY = -10000.0f;

  void title(const Json& preset, const ScreenFonts& fonts);
  void say(const Json& preset, const ScreenFonts& fonts, const SayContent& content);
  void gameMenu(const Json& preset, const ScreenFonts& fonts, const std::string& screen, const std::function<void()>& backdrop);
  void plugin(const Json& preset, const std::string& screen);
  // The editor's scene behind the say screen: first background, sample sprite.
  void sceneBackdrop(const Json* character);

 private:
  struct Place {
    RectF rect;
    bool visible;  // false: hidden and not editing, so nothing is drawn
  };
  // Positions an element and records it; content size is used where the box gives none.
  Place movable(const std::string& id, const std::wstring& label, const GuiBox& box, const RectF& frame, float ax, float ay, Resize resize, bool hidden,
                float contentW, float contentH, bool outlineHint = false);
  void beginHidden(bool hidden);
  void endHidden(bool hidden);
  void layers(const Json& list, const FontSpec& uiFont, const RectF& frame);
  void button(const Json& b, const Json& style, const FontSpec& font, bool hiddenByScreen);
  void gameMenuContent(const Json& gm, const std::string& screen, const ScreenFonts& fonts, const RectF& area);
  void slotParts(const Json& gm, const RectF& slot, bool editable);
  ID2D1Bitmap* image(const std::string& rel, UINT maxDim = 1600);
  void label(const std::wstring& s, float x, float y, const RichText& st, uint32_t color, bool shadow = false);
  RichText rt(const FontSpec& f, float size, float lineHeight, bool bold = false) const;

  Gfx& g_;
  const Json& project_;
  AssetPathFn asset_;
};

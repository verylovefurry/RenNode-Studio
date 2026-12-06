#pragma once
#include <windows.h>

#include <functional>
#include <map>
#include <string>

#include "Form.h"
#include "Media.h"
#include "Project.h"

// Asset manager tab (rennode-studio/src/components/AssetManagerView.tsx): characters and sprites,
// backgrounds, other images, sound/voice and video cutscenes. Files are copied into the project's
// assets folder; non-English file names get the export warning; a selected file can be renamed.
class AssetView : public Form {
 public:
  struct Host {
    Gfx* gfx = nullptr;
    TextEditor* editor = nullptr;
    Popup* popup = nullptr;
    ProjectDoc* doc = nullptr;
    AudioEngine* audio = nullptr;
    HWND owner = nullptr;
    std::function<void()> invalidate;
    std::function<void()> changed;  // project data edited: schedule a save
    std::function<bool()> saveNow;
    std::function<void(const std::wstring&)> toast;
    std::function<void()> pathsChanged;  // file paths were rewritten across the project
    std::function<void(const std::wstring& title, std::function<void(const std::string& fontId)>)> pickSystemFont;
  };

  void attach(const Host& host) {
    bind(host.gfx, host.editor, host.popup, host.invalidate);
    h_ = host;
  }
  void projectChanged();
  void stopMedia();
  bool needsUiTick() const { return videoPlayer_.isPlaying(); }
  void paint(const RectF& bounds, float mouseX, float mouseY);
  void syncEditor() { Form::syncEditor("asset:"); }
  bool mouseDown(float x, float y);
  bool mouseMove(float x, float y) { return formMouseMove(x, y); }
  bool mouseUp(float, float) { return formMouseUp(); }
  bool wheel(float x, float y, float delta);

 private:
  enum Sub { Characters, Backgrounds, Images, Audio, Video, SubCount };

  // ---- data
  Json& project() { return h_.doc->json(); }
  Json& array(const char* key);
  Json* findById(const char* arrayKey, const std::string& id);
  void touched();  // mark dirty, schedule save, repaint
  bool importFile(const std::string& kind, const std::wstring& source, std::string& rel);
  std::vector<std::wstring> pickImages(bool multiple);
  void rename(const std::string& path, const std::wstring& name);
  void removeById(const char* arrayKey, const std::string& id, bool prune);

  // ---- painting
  void paintTabs(const RectF& bar);
  void paintCharacters(const RectF& area);
  void paintBackgrounds(const RectF& area);
  void paintImages(const RectF& area);
  void paintAudio(const RectF& area);
  void paintVideo(const RectF& area);
  RectF panel(float h, uint32_t border = 0);  // rounded card across the column; returns the padded inside
  void fileBar(const std::vector<std::string>& paths);
  void warnFrame(const RectF& card, const RectF& badgeAt, const std::string& path, float tipY);
  void warnBadge(float x, float y, float size);
  void beginScroll(const RectF& area);
  void endScroll(const RectF& area);
  std::string key(const std::string& k) const { return "asset:" + k; }

  Host h_;
  RectF bounds_;
  Sub sub_ = Characters;
  float scroll_[SubCount] = {}, contentH_[SubCount] = {};
  float listScroll_ = 0, listH_ = 0;
  std::string selPath_;         // file selected for renaming
  std::wstring renameDraft_;    // its name being edited (without extension)
  std::string selectedChar_;
  std::wstring newOutfit_, newPose_, newExpression_, outfitFilter_;
  std::wstring bgFolder_, bgTags_;
  std::string audioCat_ = "all";
  std::wstring audioFolder_, audioSearch_;
  std::string uploadAudioCat_ = "bgm";
  std::wstring uploadAudioFolder_, uploadAudioTags_;
  bool defaultsSet_ = false;
  // hover note for a non-English file name, drawn last
  RectF tipRect_;
  bool tipShown_ = false;
  std::wstring tabTip_;
  RectF tabTipAnchor_;
  VideoPlayer videoPlayer_;
  std::string activeVideoId_;
};

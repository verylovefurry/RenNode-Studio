#pragma once
#include <windows.h>

#include <functional>
#include <string>
#include <vector>

#include "Account.h"
#include "App.h"
#include "Form.h"
#include "Project.h"
#include "Sdk.h"
#include "SdkInstaller.h"
#include "Importer.h"
#include "Theme.h"
#include "Updater.h"

// Modal dialogs drawn over the window with a dimmed backdrop; they take every click and key while open.
struct DialogHost {
  Gfx* gfx = nullptr;
  TextEditor* editor = nullptr;
  Popup* popup = nullptr;
  ProjectDoc* doc = nullptr;
  const AppPaths* paths = nullptr;
  AccountState* account = nullptr;
  HWND window = nullptr;
  std::function<void()> invalidate;
  std::function<void()> changed;  // project data edited: schedule a save
  std::function<bool()> saveNow;
  std::function<void(const std::wstring&)> toast;
};

class ModalDialog : public Form {
 public:
  void attach(const DialogHost& host) {
    bind(host.gfx, host.editor, host.popup, host.invalidate);
    h_ = host;
  }
  bool isOpen() const { return open_; }
  virtual void show();
  void close();
  bool busy() const { return busy_; }  // a background job is running (spinner animates)
  void paint(float viewW, float viewH, float mouseX, float mouseY);
  bool mouseDown(float x, float y);
  bool mouseMove(float x, float y) { return formMouseMove(x, y); }
  bool mouseUp(float, float) { return formMouseUp(); }
  virtual bool wheel(float x, float y, float delta);
  virtual bool key(UINT vk);
  void syncEditor() { Form::syncEditor(prefix_); }

 protected:
  virtual float panelWidth() const = 0;
  virtual std::wstring title() const = 0;
  virtual Glyph titleGlyph() const = 0;
  virtual uint32_t titleGlyphColor() const { return theme::accent; }
  virtual std::wstring subtitle() const { return L""; }
  virtual void paintBody() = 0;  // lays out from y_ in col_
  void spinner(float cx, float cy, float r, uint32_t color);

  DialogHost h_;
  std::string prefix_ = "dlg:";
  bool open_ = false, busy_ = false;
  RectF panel_, body_;
  float scroll_ = 0, contentH_ = 0;
};

// Asset files the project names, checked right before an export.
struct ExportAssetCheck {
  std::vector<std::string> downloaded;  // fetched from the cloud project just now
  std::vector<std::string> missing;     // named by the project but still not on this computer
};

class ExportDialog : public ModalDialog {
 public:
  ExportDialog() { prefix_ = "exp:"; }
  void show() override;
  std::function<void()> openSettings;
  // Called on the UI thread when an export starts; the returned job runs on the worker thread first.
  std::function<std::function<ExportAssetCheck()>()> prepareAssets;
  std::function<void(const std::vector<std::string>&)> assetsDownloaded;  // UI thread, after the job

 private:
  float panelWidth() const override { return 768; }  // max-w-3xl
  std::wstring title() const override;
  Glyph titleGlyph() const override { return Glyph::Package; }
  std::wstring subtitle() const override;
  void paintBody() override;
  void start(const std::string& action);
  void setting(const char* key, const std::wstring& value);

  RenpySdkInfo sdk_;
  std::vector<std::string> platforms_{"win"};
  std::string action_;  // running action
  std::vector<std::wstring> logs_;
  std::wstring lastOutputDir_;
  float logScroll_ = 0, logContentH_ = 0;
  RectF logBox_;
};

class SettingsDialog : public ModalDialog {
 public:
  SettingsDialog() { prefix_ = "set:"; }
  void show() override;
  std::function<void()> sdkChanged;
  std::function<void()> restartForLanguage;  // saves and restarts the app
  std::function<void()> checkForUpdates;     // manual check against GitHub Releases

 private:
  float panelWidth() const override { return 576; }  // max-w-xl
  std::wstring title() const override;
  Glyph titleGlyph() const override { return Glyph::Gear; }
  void paintBody() override;
  // Runs an install job on a worker thread; progress and the result come back on the UI thread.
  void run(std::function<std::function<void()>(const InstallProgressFn&)> task);
  std::wstring progressLabel() const;
  double progressRatio() const;

  RenpySdkInfo sdk_;
  std::vector<RenpyRelease> releases_;
  bool releasesLoaded_ = false, releasesLoading_ = false;
  std::wstring releaseError_;
  std::string tag_;
  SdkInstallProgress progress_;
  bool hasProgress_ = false;
  bool licensesOpen_ = false;
  std::wstring licensesText_;
  bool licensesLoaded_ = false;
};

// New project: blank, the studio tutorial, or an existing Ren'Py project folder (App.tsx new project modal).
class NewProjectDialog : public ModalDialog {
 public:
  NewProjectDialog() { prefix_ = "new:"; }
  void show() override;
  bool key(UINT vk) override;
  // Called on the UI thread once the project exists on disk; `notice` asks for the import result window.
  std::function<void(ImportReport report, const std::wstring& message, bool notice)> created;
  // An import refused or failed: shown in the result window like the Electron app.
  std::function<void(const std::wstring& title, const std::wstring& message)> failed;

 private:
  enum class Template { Blank, Tutorial, Import };
  float panelWidth() const override { return 448; }  // max-w-md
  std::wstring title() const override;
  Glyph titleGlyph() const override { return Glyph::Plus; }
  void paintBody() override;
  void create();

  std::wstring name_;
  Template template_ = Template::Blank;
};

// A project font role is changing while some places have their own font: change those too, or keep them.
class FontChangeDialog : public ModalDialog {
 public:
  FontChangeDialog() { prefix_ = "fnt:"; }
  void open(const std::wstring& roleLabel, const std::vector<std::pair<std::wstring, int>>& groups, std::function<void(bool clearOverrides)> apply);
  bool key(UINT vk) override;

 private:
  float panelWidth() const override { return 448; }  // max-w-md
  std::wstring title() const override;
  Glyph titleGlyph() const override { return Glyph::Warning; }
  uint32_t titleGlyphColor() const override { return theme::accent2; }
  void paintBody() override;

  std::wstring role_;
  std::vector<std::pair<std::wstring, int>> groups_;
  std::function<void(bool)> apply_;
};

// The import result (or why it could not be done): summary and the warnings to check.
class NoticeDialog : public ModalDialog {
 public:
  NoticeDialog() { prefix_ = "ntc:"; }
  void open(const std::wstring& title, const std::wstring& summary, const std::vector<std::wstring>& warnings, bool ok);
  bool wheel(float x, float y, float delta) override;
  bool key(UINT vk) override;

 private:
  float panelWidth() const override { return 512; }  // max-w-lg
  std::wstring title() const override { return title_; }
  Glyph titleGlyph() const override { return ok_ ? Glyph::CheckCircle : Glyph::Warning; }
  uint32_t titleGlyphColor() const override { return ok_ ? theme::accent : theme::accent2; }
  void paintBody() override;

  std::wstring title_, summary_;
  std::vector<std::wstring> warnings_;
  bool ok_ = true;
  RectF listBox_;
  float listScroll_ = 0, listContentH_ = 0;
};

// Prompted on startup (or manual check) when a newer GitHub release is available.
// Lets the user choose: Update now, Ask again next time, or Keep this version (disables future auto-prompts).
class UpdateDialog : public ModalDialog {
 public:
  UpdateDialog() { prefix_ = "upd:"; }
  void open(const UpdateReleaseInfo& info);
  bool wheel(float x, float y, float delta) override;
  bool key(UINT vk) override;
  // Invoked after the installer finishes downloading so MainWindow can save & exit cleanly.
  std::function<void(const std::wstring& installerPath)> launchAndExit;

 private:
  float panelWidth() const override { return 520; }
  std::wstring title() const override;
  std::wstring subtitle() const override;
  Glyph titleGlyph() const override { return Glyph::Download; }
  uint32_t titleGlyphColor() const override { return theme::accent; }
  void paintBody() override;
  void startDownload();

  UpdateReleaseInfo info_;
  std::wstring error_;
  uint64_t dlReceived_ = 0;
  uint64_t dlTotal_ = 0;
  float notesScroll_ = 0;
  RectF notesBox_;
};

// Ctrl+F global project search modal: filter by category (All / Node Type / Character / BG / Media / Variable-Label)
// + live keyword query, showing matching nodes across all chapters and jumping directly to any clicked result.
class SearchDialog : public ModalDialog {
 public:
  SearchDialog() { prefix_ = "srch:"; }
  void open();
  bool wheel(float x, float y, float delta) override;
  bool key(UINT vk) override;
  std::function<void(const std::string& nodeId)> onJumpToNode;

 private:
  enum class Category { All, NodeType, Character, Bg, Media, VarLabel };
  struct Match {
    std::string nodeId;
    std::string scriptId;
    std::wstring scriptTitle;
    uint32_t scriptColor = 0;
    std::wstring typeLabel;
    std::wstring headline;
    std::wstring snippet;
  };
  float panelWidth() const override { return 620; }
  std::wstring title() const override;
  std::wstring subtitle() const override;
  Glyph titleGlyph() const override { return Glyph::Search; }
  uint32_t titleGlyphColor() const override { return theme::accent; }
  void paintBody() override;
  std::vector<Match> runSearch() const;

  Category cat_ = Category::All;
  std::string filterValue_;  // node type, character id, bg id, audio/video id, or variable/label name
  std::wstring query_;
  bool wantFocus_ = false;
  int selectedIdx_ = 0;
  float listScroll_ = 0;
  RectF listBox_;
};

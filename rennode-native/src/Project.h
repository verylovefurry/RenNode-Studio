#pragma once
#include <string>
#include <vector>

#include "Json.h"

// An open project: its JSON (same file format as the Electron app), saving and node-graph undo history.
class ProjectDoc {
 public:
  bool open(const std::wstring& projectsRoot, const std::wstring& id);
  bool isOpen() const { return open_; }
  const std::wstring& id() const { return id_; }
  const std::wstring& dir() const { return dir_; }  // project folder
  // Absolute path of a project-relative file ("assets/characters/a.png").
  std::wstring assetPath(const std::string& rel) const;
  Json& json() { return json_; }
  const Json& json() const { return json_; }

  // Writes project.json (updatedAt = now). Returns false when the file could not be written.
  bool save();
  void markDirty() { dirty_ = true; }
  void clearDirty() { dirty_ = false; }
  bool dirty() const { return dirty_; }

  // Graph history (nodes, edges, scripts). Edits sharing a coalesce key within a short window merge.
  void pushHistory(const std::string& coalesceKey = "");
  void breakMerge() { lastKey_.clear(); }
  bool undo();
  bool redo();
  bool canUndo() const { return !undo_.empty(); }
  bool canRedo() const { return !redo_.empty(); }

  // GUI editor history (uiPresets, animations), separate from the graph's but sharing its merge window.
  void pushGuiHistory(const std::string& coalesceKey = "");
  bool guiUndo();
  bool guiRedo();
  bool canGuiUndo() const { return !guiUndo_.empty(); }
  bool canGuiRedo() const { return !guiRedo_.empty(); }

  Json* nodes() { return json_.find("nodes"); }
  Json* edges() { return json_.find("edges"); }

 private:
  struct Snap {
    Json nodes, edges, scripts;
  };
  Snap snap() const;
  void restore(const Snap& s);
  struct GuiSnap {
    Json uiPresets, animations;
  };
  bool shouldRecord(const std::string& coalesceKey);
  void restoreGui(const GuiSnap& s);

  bool open_ = false;
  bool dirty_ = false;
  std::wstring dir_, id_;
  Json json_;
  std::vector<Snap> undo_, redo_;
  std::vector<GuiSnap> guiUndo_, guiRedo_;
  std::string lastKey_;
  unsigned long long lastAt_ = 0;
};

// project.json in `dir`, written through a temp file.
bool WriteProjectFile(const std::wstring& dir, const Json& project);

std::string NowIso();        // 2026-12-02T08:44:00.000Z
std::string Base36Now();     // Date.now().toString(36)
std::string RandomBase36(int chars);

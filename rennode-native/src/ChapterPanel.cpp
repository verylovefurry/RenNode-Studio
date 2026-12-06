#include "ChapterPanel.h"

#include <algorithm>

#include "App.h"
#include "AssetFiles.h"
#include "Importer.h"
#include "ProjectDefaults.h"
#include "Theme.h"
#include "Utf.h"

namespace {
constexpr float kRowH = 46, kHeadH = 42;
std::wstring W(const std::string& s) { return Widen(s); }
bool ParseHexRgb(const std::string& hex, uint32_t& outRgb) {
  if (hex.size() < 7 || hex[0] != '#') return false;
  unsigned r = 0, g = 0, b = 0;
  if (sscanf_s(hex.c_str() + 1, "%02x%02x%02x", &r, &g, &b) != 3) return false;
  outRgb = (r << 16) | (g << 8) | b;
  return true;
}
std::wstring TrimW(const std::wstring& s) {
  size_t a = s.find_first_not_of(L" \t\r\n　");
  if (a == std::wstring::npos) return L"";
  return s.substr(a, s.find_last_not_of(L" \t\r\n　") - a + 1);
}
bool EndsWithRpy(const std::wstring& s) {
  if (s.size() < 4) return false;
  std::wstring tail = s.substr(s.size() - 4);
  for (wchar_t& c : tail) c = static_cast<wchar_t>(towlower(c));
  return tail == L".rpy";
}
}  // namespace

void ChapterPanel::projectChanged() {
  edit_ = {};
  scroll_ = 0;
}

size_t ChapterPanel::nodeCount(const std::string& scriptId) const {
  size_t n = 0;
  for (const Json& node : h_.doc->json()["nodes"].items())
    if (node["scriptId"].str() == scriptId && node["type"].str() != "memo") ++n;
  return n;
}

float ChapterPanel::editorHeight() const {
  // padding 8 · title 30 · 6 · file 30 · 6 · [error] · buttons 26 · padding 8
  float h = 8 + 30 + 6 + 30 + 6 + 26 + 8;
  if (!edit_.error.empty()) h += 6 + 18.0f * std::max(1, gfx_->countLines(edit_.error, list_.w - 34, {12.0f}, 18));
  return h;
}

float ChapterPanel::contentHeight() const {
  if (!h_.doc || !h_.doc->isOpen()) return 0;
  float h = h_.doc->json()["scripts"].size() * kRowH + 8;
  if (edit_.open) h += editorHeight() + 2 - (edit_.id.empty() ? 0 : kRowH);
  return h;
}

void ChapterPanel::startCreate() {
  // story001.rpy, story002.rpy … numbered after the chapters already there
  wchar_t num[16];
  swprintf_s(num, L"%03zu", h_.doc->json()["scripts"].size());
  edit_ = {true, "", L"", std::wstring(L"story") + num + L".rpy", L""};
  if (invalidate_) invalidate_();
}

void ChapterPanel::startEdit(const std::string& id) {
  for (const Json& s : h_.doc->json()["scripts"].items())
    if (s["id"].str() == id) edit_ = {true, id, W(s["title"].str()), W(s["fileName"].str()), L""};
  if (invalidate_) invalidate_();
}

void ChapterPanel::submit() {
  if (!edit_.open) return;
  editor_->end();
  std::wstring fileName = TrimW(edit_.fileName);
  if (!EndsWithRpy(fileName)) fileName += L".rpy";
  std::wstring title = TrimW(edit_.title);
  Json& project = h_.doc->json();
  Json* scripts = project.find("scripts");
  if (!scripts) {
    project.set("scripts", Json::Array());
    scripts = project.find("scripts");
  }
  Json others = Json::Array();
  for (const Json& s : scripts->items())
    if (edit_.id.empty() || s["id"].str() != edit_.id) others.push(s);
  std::string err = ValidateScriptFileName(Narrow(fileName), others, project["rawFiles"]);
  if (!err.empty()) {
    edit_.error = W(err);
    if (invalidate_) invalidate_();
    return;
  }
  std::string file = Narrow(TrimW(fileName));
  if (edit_.id.empty()) {
    h_.doc->pushHistory();
    std::string id = "script_" + Base36Now();
    std::string t = title.empty() ? file : Narrow(title);
    Json start = CreateScriptStartNode(id, t);
    Json s = Json::Object();
    s.set("id", Json::String(id));
    s.set("fileName", Json::String(file));
    s.set("title", Json::String(t));
    scripts->push(s);
    h_.doc->nodes()->push(start);
    edit_ = {};
    h_.graph->setScript(id);
    h_.graph->selectOnly(start["id"].str());
  } else {
    for (Json& s : scripts->items())
      if (s["id"].str() == edit_.id) {
        s.set("fileName", Json::String(file));
        s.set("title", Json::String(title.empty() ? file : Narrow(title)));
      }
    edit_ = {};
  }
  h_.doc->markDirty();
  if (h_.changed) h_.changed();
  if (invalidate_) invalidate_();
}

void ChapterPanel::confirmDelete(const std::string& id) {
  Json& project = h_.doc->json();
  Json* scripts = project.find("scripts");
  if (!scripts || scripts->size() <= 1) return;
  std::wstring title, file;
  for (const Json& s : scripts->items())
    if (s["id"].str() == id) {
      title = W(s["title"].str());
      file = W(s["fileName"].str());
    }
  std::wstring msg = tx("'{0}' ({1}) 챕터를 삭제할까요?\n이 챕터의 노드 {2}개도 함께 삭제됩니다. 삭제 직후에는 실행 취소(Ctrl+Z)로 되돌릴 수 있습니다.",
                        {title, file, std::to_wstring(nodeCount(id))});
  if (MessageBoxW(h_.owner, msg.c_str(), tx("챕터 삭제").c_str(), MB_OKCANCEL | MB_ICONWARNING | MB_DEFBUTTON2) != IDOK) return;
  h_.doc->pushHistory();
  std::vector<std::string> removed;
  Json nodes = Json::Array();
  for (const Json& n : project["nodes"].items()) {
    if (n["scriptId"].str() == id) removed.push_back(n["id"].str());
    else nodes.push(n);
  }
  auto gone = [&](const std::string& nid) { return std::find(removed.begin(), removed.end(), nid) != removed.end(); };
  Json edges = Json::Array();
  for (const Json& e : project["edges"].items())
    if (!gone(e["source"].str()) && !gone(e["target"].str())) edges.push(e);
  Json kept = Json::Array();
  for (const Json& s : scripts->items())
    if (s["id"].str() != id) kept.push(s);
  project.set("nodes", nodes);
  project.set("edges", edges);
  project.set("scripts", kept);
  if (edit_.open && edit_.id == id) edit_ = {};
  if (h_.graph->scriptId() == id) h_.graph->setScript(kept[size_t(0)]["id"].str());
  else h_.graph->documentReplaced();
  h_.doc->markDirty();
  if (h_.changed) h_.changed();
  if (invalidate_) invalidate_();
}

// Enter adds or saves the chapter, Escape closes the editor row (the form's submit and cancel).
void ChapterPanel::wireKeys() {
  TextEditor::Spec& spec = fields_.back().spec;
  spec.onKey = [this](UINT vk) {
    if (vk == VK_ESCAPE) escPending_ = true;
    return false;
  };
  spec.onCommit = [this](const std::wstring&, bool enter) {
    if (enter) {
      submit();
    } else if (escPending_) {
      escPending_ = false;
      edit_ = {};
      if (invalidate_) invalidate_();
    }
  };
}

void ChapterPanel::paintEditor(const RectF& box) {
  Gfx& g = *gfx_;
  g.fillRound(box, 6, theme::paper3);
  g.strokeRound({box.x + 0.5f, box.y + 0.5f, box.w - 1, box.h - 1}, 6, theme::ruleStrong);
  float x = box.x + 8, w = box.w - 16, y = box.y + 8;
  textInput("chap:title", {x, y, w, 30}, edit_.title, [this](const std::wstring& s) {
    edit_.title = s;
    edit_.error.clear();
  }, false, nullptr, tx("챕터 이름 (예: 프롤로그)"));
  wireKeys();
  y += 36;
  textInput("chap:file", {x, y, w, 30}, edit_.fileName, [this](const std::wstring& s) {
    edit_.fileName = s;
    edit_.error.clear();
  }, true, nullptr, L"prologue.rpy");
  wireKeys();
  y += 36;
  if (!edit_.error.empty()) {
    int lines = std::max(1, g.countLines(edit_.error, w, {12.0f}, 18));
    g.textBlock(edit_.error, {x, y, w, lines * 18.0f}, {12.0f}, theme::rose, 18, lines);
    y += lines * 18.0f + 6;
  }
  TextStyle bs{12.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD};
  std::wstring ok = edit_.id.empty() ? tx("추가") : tx("저장"), cancel = tx("취소");
  float ow = g.measure(ok, bs) + 18, cw = g.measure(cancel, {12.5f, DWRITE_FONT_WEIGHT_MEDIUM}) + 18;
  RectF okBox{box.right() - 8 - ow, y, ow, 26};
  button(okBox, ok, Btn::Primary, false, [this] { submit(); }, Glyph::File, false, 12.5f);
  button({okBox.x - 4 - cw, y, cw, 26}, cancel, Btn::Ghost, false, [this] {
    editor_->end();
    edit_ = {};
    if (invalidate_) invalidate_();
  }, Glyph::File, false, 12.5f);
}

void ChapterPanel::paint(const RectF& head, const RectF& list, float mouseX, float mouseY) {
  Gfx& g = *gfx_;
  beginForm(mouseX, mouseY);
  area_ = {head.x, head.y, head.w, head.h + list.h};
  list_ = list;
  rows_.clear();
  const Json& scripts = h_.doc->json()["scripts"];

  // ---- title row with the import and add buttons
  clip_ = head;
  g.text(tx("챕터 스크립트"), {head.x + 14, head.y, head.w - 90, head.h}, {13.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, theme::ink);
  RectF add{head.right() - 10 - 26, head.y + (head.h - 26) / 2, 26, 26};
  RectF imp{add.x - 2 - 26, add.y, 26, 26};
  iconButton(imp, Glyph::Upload, theme::ink2, true, [this] {
    editor_->end();
    if (h_.importRpy) h_.importRpy();
  });
  iconButton(add, Glyph::Plus, theme::ink2, true, [this] { startCreate(); });

  // ---- rows
  float contentH = contentHeight();
  scroll_ = std::clamp(scroll_, 0.0f, std::max(0.0f, contentH - list.h));
  clip_ = list;
  g.pushClip(list);
  float y = list.y - scroll_;
  const float rx = list.x + 8, rw = list.w - 16;
  for (const Json& s : scripts.items()) {
    std::string id = s["id"].str();
    if (edit_.open && edit_.id == id) {
      float eh = editorHeight();
      paintEditor({rx, y, rw, eh});
      y += eh + 2;
      continue;
    }
    RectF row{rx, y, rw, kRowH - 2};
    y += kRowH;
    rows_.push_back({row, id});
    if (row.bottom() < list.y || row.y > list.bottom()) continue;
    bool active = id == h_.graph->scriptId();
    bool hover = row.contains(mouseX, mouseY) && list.contains(mouseX, mouseY);
    uint32_t customRgb = 0;
    bool hasColor = ParseHexRgb(s["color"].str(), customRgb);
    if (hasColor) {
      uint32_t fill = active ? (0x3A000000u | customRgb) : hover ? (0x28000000u | customRgb) : (0x16000000u | customRgb);
      g.fillRound(row, 6, fill);
      g.fillRound({row.x + 2, row.y + 7, 3, row.h - 14}, 1.5f, 0xFF000000u | customRgb);
    } else {
      if (active) g.fillRound(row, 6, theme::accentSoft);
      else if (hover) g.fillRound(row, 6, theme::paper3);
    }
    addHit(row, [this, id] {
      editor_->end();
      if (h_.graph->scriptId() != id) h_.graph->setScript(id);
    });
    uint32_t iconCol = hasColor ? (0xFF000000u | customRgb) : (active ? theme::accent : theme::muted);
    DrawGlyph(g, Glyph::File, row.x + 15, row.y + 14, 14, iconCol);
    std::string title = s["title"].str(), file = s["fileName"].str();
    // pencil and bin show on the open chapter and on hover
    bool showTools = hover || active;
    float tools = showTools ? (scripts.size() > 1 ? 52.0f : 26.0f) : 0.0f;
    g.text(W(title.empty() ? file : title), {row.x + 30, row.y + 4, row.w - 38 - tools, 20}, {13.5f, DWRITE_FONT_WEIGHT_MEDIUM}, theme::ink);
    std::wstring countText = std::to_wstring(nodeCount(id));
    float cw = g.measure(countText, {12.0f}) + 2;
    g.text(W(file), {row.x + 30, row.y + 23, row.w - 44 - cw - tools, 18}, {12.0f, DWRITE_FONT_WEIGHT_NORMAL, true}, theme::muted);
    g.text(countText, {row.right() - 8 - cw - tools, row.y + 23, cw, 18}, {12.0f}, theme::muted, TextAlign::Trailing);
    if (showTools) {
      float bx = row.right() - 4;
      if (scripts.size() > 1) {
        bx -= 24;
        iconButton({bx, row.y + (row.h - 24) / 2, 24, 24}, Glyph::Trash, theme::rose, true, [this, id] { confirmDelete(id); });
        bx -= 2;
      }
      bx -= 24;
      iconButton({bx, row.y + (row.h - 24) / 2, 24, 24}, Glyph::Pencil, theme::muted, true, [this, id] { startEdit(id); });
    }
  }
  if (edit_.open && edit_.id.empty()) {
    float eh = editorHeight();
    paintEditor({rx, y, rw, eh});
    y += eh + 2;
  }
  g.popClip();
  if (contentH > list.h) {
    float th = std::max(24.0f, list.h * list.h / contentH);
    float ty = list.y + (list.h - th) * (scroll_ / (contentH - list.h));
    g.fillRound({list.right() - 5, ty + 2, 3, th - 4}, 1.5f, theme::ruleStrong);
  }
}

bool ChapterPanel::mouseDown(float x, float y, bool dblclk) {
  if (!area_.contains(x, y)) return false;
  if (dblclk && list_.contains(x, y))
    for (const Row& r : rows_)
      if (r.rect.contains(x, y)) {
        startEdit(r.id);
        return true;
      }
  formMouseDown(x, y);
  return true;
}

bool ChapterPanel::rightClick(float x, float y) {
  if (!list_.contains(x, y) || !popup_ || !h_.doc || !h_.doc->isOpen()) return false;
  std::string hitId;
  for (const Row& r : rows_) {
    if (r.rect.contains(x, y)) {
      hitId = r.id;
      break;
    }
  }
  if (hitId.empty()) return false;
  editor_->end();

  Json* scripts = h_.doc->json().find("scripts");
  if (!scripts || !scripts->isArray()) return false;
  std::string curColor;
  for (const Json& s : scripts->items())
    if (s["id"].str() == hitId) curColor = s["color"].str();
  bool canDelete = scripts->size() > 1;

  std::vector<PopupItem> items;
  std::vector<std::function<void()>> acts;

  items.push_back({tx("스크립트 색상 변경..."), curColor.empty() ? L"" : W(curColor), false});
  acts.push_back([this, hitId, curColor] {
    std::string picked;
    if (!PickColor(h_.owner, curColor.empty() ? "#87c8a7" : curColor, picked)) return;
    h_.doc->pushHistory();
    if (Json* scs = h_.doc->json().find("scripts"); scs && scs->isArray()) {
      for (Json& s : scs->items())
        if (s["id"].str() == hitId) s.set("color", Json::String(picked));
    }
    h_.doc->markDirty();
    if (h_.changed) h_.changed();
    if (invalidate_) invalidate_();
  });

  if (!curColor.empty()) {
    items.push_back({tx("기본 색상으로 되돌리기"), L"", false});
    acts.push_back([this, hitId] {
      h_.doc->pushHistory();
      if (Json* scs = h_.doc->json().find("scripts"); scs && scs->isArray()) {
        for (Json& s : scs->items())
          if (s["id"].str() == hitId) s.erase("color");
      }
      h_.doc->markDirty();
      if (h_.changed) h_.changed();
      if (invalidate_) invalidate_();
    });
  }

  items.push_back({tx("이름 / 파일명 편집"), L"", false});
  acts.push_back([this, hitId] { startEdit(hitId); });

  if (canDelete) {
    items.push_back({tx("스크립트 삭제"), L"", false});
    acts.push_back([this, hitId] { confirmDelete(hitId); });
  }

  popup_->open({x, y, 1, 1}, items, [acts](int idx) {
    if (idx >= 0 && idx < static_cast<int>(acts.size()) && acts[static_cast<size_t>(idx)]) acts[static_cast<size_t>(idx)]();
  }, 210.0f);
  return true;
}

bool ChapterPanel::wheel(float x, float y, float delta) {
  if (!list_.contains(x, y)) return false;
  scroll_ = std::max(0.0f, scroll_ - delta * 0.5f);
  return true;
}

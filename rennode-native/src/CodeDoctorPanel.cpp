#include "CodeDoctorPanel.h"

#include <algorithm>
#include <unordered_set>

#include "App.h"
#include "Icons.h"
#include "Theme.h"
#include "Utf.h"

namespace {

std::wstring KindLabel(DoctorKind k) {
  switch (k) {
    case DoctorKind::Syntax: return tx("문법");
    case DoctorKind::Typo: return tx("오타");
    case DoctorKind::Name: return tx("이름 오타");
    case DoctorKind::Structure: return tx("구성");
  }
  return L"";
}

uint32_t SeverityColor(DoctorSeverity s) {
  switch (s) {
    case DoctorSeverity::Error: return theme::rose;
    case DoctorSeverity::Warning: return theme::accent2;
    case DoctorSeverity::Info: return theme::sky;
  }
  return theme::muted;
}

int SeverityOrder(DoctorSeverity s) {
  switch (s) {
    case DoctorSeverity::Error: return 0;
    case DoctorSeverity::Warning: return 1;
    case DoctorSeverity::Info: return 2;
  }
  return 3;
}

}  // namespace

void CodeDoctorPanel::projectChanged() {
  open_ = false;
  tab_ = Tab::Active;
  chapterOnly_ = false;
  scroll_ = 0.0f;
  refresh();
}

void CodeDoctorPanel::refresh() {
  if (!h_.doc || !h_.doc->isOpen()) {
    issues_.clear();
    return;
  }
  issues_ = AnalyzeProject(h_.doc->json());
  std::stable_sort(issues_.begin(), issues_.end(), [](const DoctorIssue& a, const DoctorIssue& b) {
    return SeverityOrder(a.severity) < SeverityOrder(b.severity);
  });
}

void CodeDoctorPanel::setOpen(bool on) {
  open_ = on;
  if (open_) {
    refresh();
    scroll_ = 0.0f;
  }
  if (h_.invalidate) h_.invalidate();
}

int CodeDoctorPanel::activeCount() const {
  if (!h_.doc || !h_.doc->isOpen()) return 0;
  std::unordered_set<std::string> skip;
  const Json& doc = h_.doc->json()["doctor"];
  for (const Json& x : doc["ignored"].items()) skip.insert(x.str());
  for (const Json& x : doc["deferred"].items()) skip.insert(x.str());
  int n = 0;
  for (const auto& i : issues_)
    if (!skip.count(i.id)) ++n;
  return n;
}

bool CodeDoctorPanel::hasActiveErrors() const {
  if (!h_.doc || !h_.doc->isOpen()) return false;
  std::unordered_set<std::string> skip;
  const Json& doc = h_.doc->json()["doctor"];
  for (const Json& x : doc["ignored"].items()) skip.insert(x.str());
  for (const Json& x : doc["deferred"].items()) skip.insert(x.str());
  for (const auto& i : issues_)
    if (!skip.count(i.id) && i.severity == DoctorSeverity::Error) return true;
  return false;
}

std::wstring CodeDoctorPanel::scriptTitle(const std::string& scriptId) const {
  if (!h_.doc || !h_.doc->isOpen()) return L"";
  for (const Json& s : h_.doc->json()["scripts"].items())
    if (s["id"].str() == scriptId) return Widen(s["title"].str().empty() ? s["fileName"].str() : s["title"].str());
  return L"";
}

std::wstring CodeDoctorPanel::nodeLabel(const std::string& nodeId) const {
  if (!h_.doc || !h_.doc->isOpen()) return Widen(nodeId);
  const Json& p = h_.doc->json();
  for (const Json& n : p["nodes"].items()) {
    if (n["id"].str() != nodeId) continue;
    const Json& d = n["data"];
    if (!d["title"].str().empty()) return Widen(d["title"].str());
    if (!d["labelName"].str().empty()) return Widen(d["labelName"].str());
    std::string line = !d["text"].str().empty() ? d["text"].str() : d["promptText"].str();
    std::wstring wline = Widen(line);
    for (wchar_t& c : wline)
      if (c == L'\n' || c == L'\r' || c == L'\t') c = L' ';
    size_t a = wline.find_first_not_of(L' ');
    if (a != std::wstring::npos) {
      wline = wline.substr(a);
      if (wline.size() > 24) wline = wline.substr(0, 24) + L"…";
      std::string spId = d["speakerId"].str();
      if (!spId.empty()) {
        for (const Json& c : p["characters"].items())
          if (c["id"].str() == spId) return Widen(c["displayName"].str()) + L": " + wline;
      }
      return wline;
    }
    return Widen(n["type"].str());
  }
  return Widen(nodeId);
}

void CodeDoctorPanel::applyFix(const DoctorIssue& issue) {
  if (!h_.doc || !h_.doc->isOpen() || !issue.hasFix) return;
  Json* nodes = h_.doc->nodes();
  if (!nodes || !nodes->isArray()) return;
  for (Json& n : nodes->items()) {
    if (n["id"].str() != issue.nodeId) continue;
    Json* d = n.find("data");
    if (!d || !d->isObject()) break;
    Json testCopy = *d;
    if (!ApplyDoctorFix(testCopy, issue.fix)) {
      if (h_.toast) h_.toast(tx("노드 내용이 바뀌어 이 수정안을 적용할 수 없습니다. 다시 검사한 결과를 확인하세요."));
      refresh();
      if (h_.invalidate) h_.invalidate();
      return;
    }
    h_.doc->pushHistory("");
    *d = std::move(testCopy);
    h_.doc->markDirty();
    if (h_.graph) h_.graph->nodeDataChanged(issue.nodeId);
    if (h_.changed) h_.changed();
    refresh();
    if (h_.toast) h_.toast(tx("수정했습니다. 실행 취소(Ctrl+Z)로 되돌릴 수 있습니다."));
    if (h_.invalidate) h_.invalidate();
    return;
  }
}

void CodeDoctorPanel::setDecision(const std::string& issueId, const std::string& decision) {
  if (!h_.doc || !h_.doc->isOpen()) return;
  SetDoctorDecision(h_.doc->json(), issueId, decision);
  h_.doc->markDirty();
  if (h_.changed) h_.changed();
  if (h_.invalidate) h_.invalidate();
}

void CodeDoctorPanel::paint(const RectF& graphBounds, float mouseX, float mouseY) {
  if (!open_ || !h_.gfx || !h_.doc || !h_.doc->isOpen()) return;
  hits_.clear();
  Gfx& g = *h_.gfx;

  float pw = std::min(400.0f, std::max(260.0f, graphBounds.w - 24.0f));
  float ph = std::max(220.0f, graphBounds.h - 24.0f);
  frame_ = {graphBounds.right() - pw - 12.0f, graphBounds.y + 12.0f, pw, ph};

  g.fillRound(frame_, 12.0f, 0xF2151920);
  g.strokeRound({frame_.x + 0.5f, frame_.y + 0.5f, frame_.w - 1, frame_.h - 1}, 12.0f, theme::ruleStrong);

  // Header
  RectF hdr{frame_.x, frame_.y, frame_.w, 40.0f};
  g.fillRound(hdr, 12.0f, theme::paper3);
  g.fillRect({hdr.x, hdr.y + 16, hdr.w, hdr.h - 16}, theme::paper3);
  g.line(hdr.x, hdr.bottom() - 0.5f, hdr.right(), hdr.bottom() - 0.5f, theme::rule);
  DrawGlyph(g, Glyph::Shield, hdr.x + 20, hdr.y + 20, 15, theme::accent);
  g.text(tx("코드 닥터"), {hdr.x + 34, hdr.y, hdr.w - 74, hdr.h}, {13.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, theme::ink);
  RectF closeBtn{hdr.right() - 34, hdr.y + 7, 26, 26};
  if (closeBtn.contains(mouseX, mouseY)) g.fillRound(closeBtn, 6, theme::paper4);
  DrawGlyph(g, Glyph::Close, closeBtn.x + 13, closeBtn.y + 13, 12, theme::ink2);
  addHit(closeBtn, [this] { setOpen(false); });

  // Group issues
  std::unordered_set<std::string> ignored, deferred;
  const Json& doc = h_.doc->json()["doctor"];
  for (const Json& x : doc["ignored"].items()) ignored.insert(x.str());
  for (const Json& x : doc["deferred"].items()) deferred.insert(x.str());

  std::vector<const DoctorIssue*> gActive, gDeferred, gIgnored;
  for (const auto& i : issues_) {
    if (ignored.count(i.id)) gIgnored.push_back(&i);
    else if (deferred.count(i.id)) gDeferred.push_back(&i);
    else gActive.push_back(&i);
  }

  // Tabs row + chapterOnly checkbox
  RectF tabBar{frame_.x, hdr.bottom(), frame_.w, 34.0f};
  g.line(tabBar.x, tabBar.bottom() - 0.5f, tabBar.right(), tabBar.bottom() - 0.5f, theme::rule);
  struct TSpec {
    Tab t;
    std::wstring label;
  } tabs[] = {
      {Tab::Active, tx("실수 목록 ({0})", {std::to_wstring(gActive.size())})},
      {Tab::Deferred, tx("보류 ({0})", {std::to_wstring(gDeferred.size())})},
      {Tab::Ignored, tx("실수 아님 ({0})", {std::to_wstring(gIgnored.size())})},
  };
  float tx0 = tabBar.x + 8;
  for (const auto& ts : tabs) {
    float tw = g.measure(ts.label, {12.0f, DWRITE_FONT_WEIGHT_MEDIUM}) + 14;
    RectF r{tx0, tabBar.y, tw, tabBar.h};
    bool on = tab_ == ts.t;
    g.text(ts.label, r, {12.0f, DWRITE_FONT_WEIGHT_MEDIUM}, on ? theme::ink : theme::muted, TextAlign::Center);
    if (on) g.fillRect({r.x + 4, r.bottom() - 2, r.w - 8, 2}, theme::accent);
    Tab which = ts.t;
    addHit(r, [this, which] {
      tab_ = which;
      scroll_ = 0;
    });
    tx0 += tw + 2;
  }
  std::wstring chapLbl = tx("이 챕터만");
  float chapW = g.measure(chapLbl, {11.5f}) + 22;
  RectF chapHit{tabBar.right() - chapW - 8, tabBar.y + 6, chapW, 22};
  RectF cb{chapHit.x, chapHit.y + 4, 14, 14};
  g.fillRound(cb, 3, chapterOnly_ ? theme::accent : theme::paper);
  g.strokeRound(cb, 3, chapterOnly_ ? theme::accent : theme::ruleStrong);
  if (chapterOnly_) DrawGlyph(g, Glyph::Check, cb.x + 7, cb.y + 7, 10, theme::accentInk);
  g.text(chapLbl, {cb.right() + 5, chapHit.y, chapW - 19, chapHit.h}, {11.5f}, theme::muted);
  addHit(chapHit, [this] {
    chapterOnly_ = !chapterOnly_;
    scroll_ = 0;
  });

  // Filtered list
  const auto& srcList = (tab_ == Tab::Active) ? gActive : (tab_ == Tab::Deferred ? gDeferred : gIgnored);
  std::string curScript = h_.graph ? h_.graph->scriptId() : "";
  std::vector<const DoctorIssue*> list;
  for (const DoctorIssue* i : srcList) {
    if (!chapterOnly_ || i->scriptId == curScript) list.push_back(i);
  }

  RectF body{frame_.x, tabBar.bottom(), frame_.w, frame_.bottom() - tabBar.bottom()};
  scroll_ = std::clamp(scroll_, 0.0f, std::max(0.0f, contentH_ - body.h));
  g.pushClip(body);
  float y = body.y + 10 - scroll_;
  float startY = y;

  if (list.empty()) {
    std::wstring emptyMsg = tab_ == Tab::Active     ? tx("찾은 실수가 없습니다.")
                            : tab_ == Tab::Deferred ? tx("보류한 항목이 없습니다.")
                                                    : tx("실수 아님으로 표시한 항목이 없습니다.");
    g.text(emptyMsg, {body.x + 16, body.y + 40, body.w - 32, 24}, {13.5f}, theme::muted, TextAlign::Center);
    contentH_ = 80.0f;
    g.popClip();
    return;
  }

  for (const DoctorIssue* iss : list) {
    float cw = body.w - 20;
    float cx = body.x + 10;
    int msgLines = std::max(1, g.countLines(iss->message, cw - 20, {12.5f}, 18));
    float exH = iss->excerpt.empty() ? 0.0f : 32.0f;
    float sugH = iss->suggestion.empty() ? 0.0f : 22.0f;
    float cardH = 10 + 22 + 4 + msgLines * 18.0f + (exH > 0 ? exH + 6 : 0) + (sugH > 0 ? sugH + 4 : 0) + 34 + 8;

    RectF card{cx, y, cw, cardH};
    y += cardH + 8;
    if (card.bottom() < body.y || card.y > body.bottom()) continue;

    bool cardHover = card.contains(mouseX, mouseY) && body.contains(mouseX, mouseY);
    g.fillRound(card, 8, theme::paper2);
    g.strokeRound({card.x + 0.5f, card.y + 0.5f, card.w - 1, card.h - 1}, 8, cardHover ? theme::ruleStrong : theme::rule);

    // Top line: severity icon + kind badge + node label + chapter
    float iy = card.y + 10;
    uint32_t scol = SeverityColor(iss->severity);
    DrawGlyph(g, iss->severity == DoctorSeverity::Info ? Glyph::Note : Glyph::Warning, card.x + 18, iy + 10, 14, scol);
    std::wstring kl = KindLabel(iss->kind);
    float kw = g.measure(kl, {11.0f, DWRITE_FONT_WEIGHT_MEDIUM}) + 12;
    RectF kb{card.x + 30, iy + 1, kw, 19};
    g.fillRound(kb, 4, theme::paper4);
    g.text(kl, kb, {11.0f, DWRITE_FONT_WEIGHT_MEDIUM}, theme::ink2, TextAlign::Center);

    std::wstring chap = scriptTitle(iss->scriptId);
    float chapMaxW = std::min(110.0f, g.measure(chap, {11.0f}) + 4);
    float nlX = kb.right() + 6;
    float nlW = std::max(40.0f, card.right() - nlX - chapMaxW - 14);
    g.text(nodeLabel(iss->nodeId), {nlX, iy, nlW, 20}, {12.5f, DWRITE_FONT_WEIGHT_MEDIUM}, theme::ink);
    if (!chap.empty()) g.text(chap, {card.right() - chapMaxW - 10, iy, chapMaxW, 20}, {11.0f}, theme::faint, TextAlign::Trailing);

    iy += 24;
    g.textBlock(iss->message, {card.x + 10, iy, cw - 20, msgLines * 18.0f}, {12.5f}, theme::ink2, 18, msgLines);
    iy += msgLines * 18.0f + 4;

    if (!iss->excerpt.empty()) {
      RectF eb{card.x + 10, iy, cw - 20, 26};
      g.fillRound(eb, 5, theme::paper);
      g.text(Widen(iss->excerpt), {eb.x + 8, eb.y, eb.w - 16, eb.h}, {11.5f, DWRITE_FONT_WEIGHT_NORMAL, true}, theme::muted);
      iy += 32;
    }

    if (!iss->suggestion.empty()) {
      std::wstring pref = tx("추천") + L": ";
      float pw2 = g.measure(pref, {12.0f});
      g.text(pref, {card.x + 10, iy, pw2, 18}, {12.0f}, theme::muted);
      g.text(Widen(iss->suggestion), {card.x + 10 + pw2, iy, cw - 20 - pw2, 18}, {12.0f, DWRITE_FONT_WEIGHT_NORMAL, true}, theme::accent);
      iy += 22;
    }

    // Click card body (above buttons) to focus node
    std::string nid = iss->nodeId;
    addHit({card.x, card.y, card.w, iy - card.y}, [this, nid] {
      if (h_.focusNode) h_.focusNode(nid);
    });

    // Action buttons row
    float bx = card.x + 10, by = card.bottom() - 34;
    auto actBtn = [&](const std::wstring& lbl, bool primary, std::function<void()> fn) {
      float w = g.measure(lbl, {12.0f, primary ? DWRITE_FONT_WEIGHT_SEMI_BOLD : DWRITE_FONT_WEIGHT_MEDIUM}) + 20;
      RectF r{bx, by, w, 24};
      bool hv = r.contains(mouseX, mouseY) && body.contains(mouseX, mouseY);
      g.fillRound(r, primary ? 12.0f : 6.0f, primary ? (hv ? theme::accentHi : theme::accent) : (hv ? theme::paper4 : theme::paper3));
      if (!primary) g.strokeRound(r, 6.0f, hv ? theme::ruleStrong : theme::rule);
      g.text(lbl, r, {12.0f, primary ? DWRITE_FONT_WEIGHT_SEMI_BOLD : DWRITE_FONT_WEIGHT_MEDIUM}, primary ? theme::accentInk : theme::ink2, TextAlign::Center);
      addHit(r, std::move(fn));
      bx += w + 6;
    };

    DoctorIssue copyIssue = *iss;
    if (iss->hasFix && tab_ != Tab::Ignored) {
      actBtn(tx("수정"), true, [this, copyIssue] { applyFix(copyIssue); });
    }
    std::string iid = iss->id;
    if (tab_ == Tab::Active) {
      actBtn(tx("보류"), false, [this, iid] { setDecision(iid, "deferred"); });
      actBtn(tx("실수 아님"), false, [this, iid] { setDecision(iid, "ignored"); });
    } else {
      actBtn(tx("실수 목록으로 되돌리기"), false, [this, iid] { setDecision(iid, ""); });
    }
  }

  contentH_ = y - startY + 12;
  g.popClip();

  if (contentH_ > body.h) {
    float th = std::max(28.0f, body.h * body.h / contentH_);
    float ty = body.y + (body.h - th) * (scroll_ / (contentH_ - body.h));
    g.fillRound({body.right() - 6, ty + 2, 4, th - 4}, 2, theme::ruleStrong);
  }
}

bool CodeDoctorPanel::mouseDown(float x, float y) {
  if (!open_ || !frame_.contains(x, y)) return false;
  for (auto it = hits_.rbegin(); it != hits_.rend(); ++it) {
    if (it->rect.contains(x, y)) {
      auto fn = it->act;
      fn();
      if (h_.invalidate) h_.invalidate();
      return true;
    }
  }
  return true;
}

bool CodeDoctorPanel::wheel(float x, float y, float delta) {
  if (!open_ || !frame_.contains(x, y)) return false;
  scroll_ = std::max(0.0f, scroll_ - delta * 0.8f);
  return true;
}

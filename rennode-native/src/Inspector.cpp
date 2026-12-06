#include "Inspector.h"

#include <algorithm>
#include <cmath>
#include <cwchar>

#include "App.h"
#include "Cards.h"
#include "Js.h"
#include "NodeDefaults.h"
#include "PluginManifest.h"
#include "TextTags.h"
#include "Theme.h"
#include "Utf.h"

namespace {
constexpr float kPad = 14, kInputH = 34, kLabelGap = 6;

std::wstring W(const std::string& s) { return Widen(s); }
// String(value) for display, like the TSX's String(op.value).
std::wstring Show(const Json& j) {
  switch (j.type()) {
    case Json::Type::String: return Widen(j.asString());
    case Json::Type::Number: return Widen(FormatJsNumber(j.asNumber()));
    case Json::Type::Bool: return j.asBool() ? L"true" : L"false";
    default: return L"";
  }
}
// value ?? fallback for numbers.
double NumOr(const Json& j, double fallback) { return j.isNumber() ? j.asNumber() : fallback; }
bool Truthy(const Json& j) { return JV(j).truthy(); }
std::wstring CutParen(const std::wstring& s) {
  size_t p = s.find(L" (");
  return p == std::wstring::npos ? s : s.substr(0, p);
}
const Json* FindById(const Json& arr, const std::string& id) {
  for (const Json& x : arr.items())
    if (x["id"].str() == id) return &x;
  return nullptr;
}

struct Choice {
  std::string value;
  const char* label;
};
}  // namespace

// ---------------------------------------------------------------------------------------------------
// Data

Json* Inspector::node() {
  Json* nodes = doc_->nodes();
  if (!nodes || id_.empty()) return nullptr;
  for (Json& n : nodes->items())
    if (n["id"].str() == id_) return &n;
  return nullptr;
}

void Inspector::edit(const std::string& fieldName, bool newStep, const std::function<void(Json&)>& fn) {
  Json* n = node();
  if (!n) return;
  if (newStep) doc_->pushHistory();
  else doc_->pushHistory("data:" + id_ + ":" + fieldName);
  n = node();  // the snapshot does not move nodes, but stay safe
  Json* d = n->find("data");
  if (!d || !d->isObject()) {
    n->set("data", Json::Object());
    d = n->find("data");
  }
  fn(*d);
  graph_->nodeDataChanged(id_);
  if (invalidate_) invalidate_();
}

void Inspector::set(const std::string& fieldName, Json value, bool newStep) {
  edit(fieldName, newStep, [&](Json& d) { d.set(fieldName, value); });
}

// ---------------------------------------------------------------------------------------------------
// Painting

void Inspector::paint(const RectF& bounds, float mouseX, float mouseY) {
  Gfx& g = *gfx_;
  bounds_ = bounds;
  beginForm(mouseX, mouseY);
  clip_ = bounds;
  g.fillRect(bounds, theme::paper2);
  g.line(bounds.x + 0.5f, bounds.y, bounds.x + 0.5f, bounds.bottom(), theme::rule);

  std::string primary = graph_->primary();
  if (primary != id_) {
    id_ = primary;
    scroll_ = 0;
  }
  Json* n = node();
  if (!n) {
    id_.clear();
    RectF area{bounds.x + 20, bounds.y, bounds.w - 40, bounds.h};
    float cy = bounds.y + bounds.h / 2;
    g.text(tx("선택된 노드가 없습니다"), {area.x, cy - 30, area.w, 22}, {13.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, theme::ink, TextAlign::Center);
    std::wstring hint = tx("캔버스에서 노드를 클릭하면 속성을 편집할 수 있습니다.");
    g.textBlock(hint, {area.x, cy - 2, area.w, 44}, {13.5f}, theme::muted, 21, 2);
    body_ = {};
    return;
  }
  vars_ = ProjectVariableNames(doc_->json());
  clip_ = {bounds.x, bounds.y, bounds.w, 52};
  paintHeader(*n);
  body_ = {bounds.x + 1, bounds.y + 52, bounds.w - 1, bounds.h - 52};
  col_ = {body_.x + kPad, 0, body_.w - kPad * 2 - 4, 0};
  contentH_ = std::max(contentH_, 1.0f);
  scroll_ = std::clamp(scroll_, 0.0f, std::max(0.0f, contentH_ - body_.h));
  y_ = body_.y + kPad - scroll_;
  float startY = y_;
  clip_ = body_;  // body hits and fields only count where the body shows them
  g.pushClip(body_);
  paintBody(*n);
  g.popClip();
  contentH_ = y_ - startY + kPad;
  if (contentH_ > body_.h) {  // scroll position indicator
    float th = std::max(28.0f, body_.h * body_.h / contentH_);
    float ty = body_.y + (body_.h - th) * (scroll_ / (contentH_ - body_.h));
    g.fillRound({body_.right() - 6, ty + 2, 4, th - 4}, 2, theme::ruleStrong);
  }
}

void Inspector::paintHeader(const Json& n) {
  Gfx& g = *gfx_;
  RectF head{bounds_.x + 1, bounds_.y, bounds_.w - 1, 52};
  g.fillRect(head, theme::paper3);
  g.line(head.x, head.bottom() - 0.5f, head.right(), head.bottom() - 0.5f, theme::rule);
  bool locked = IsLockedNode(n);
  float right = head.right() - 10;
  if (!locked) {
    RectF del{right - 28, head.y + 12, 28, 28};
    iconButton(del, Glyph::Trash, theme::rose, true, [this] {
      std::string id = id_;
      graph_->selectOnly(id);
      graph_->deleteSelection();
    });
    RectF dup{right - 60, head.y + 12, 28, 28};
    iconButton(dup, Glyph::Copy, theme::ink2, true, [this] {
      graph_->selectOnly(id_);
      graph_->duplicate();
    });
    right -= 66;
  }
  if (playFromNode_ && n["type"].str() != "memo") {
    RectF playBtn{right - 28, head.y + 12, 28, 28};
    std::string nid = id_;
    iconButton(playBtn, Glyph::Play, theme::accent, true, [this, nid] {
      if (playFromNode_) playFromNode_(nid);
    });
    right -= 32;
  }
  g.text(tx("노드 속성 편집"), {head.x + kPad, head.y + 8, right - head.x - kPad, 20}, {13.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, theme::ink);
  g.text(W(n["type"].str() + " (" + n["id"].str() + ")"), {head.x + kPad, head.y + 27, right - head.x - kPad, 17}, {12.0f, DWRITE_FONT_WEIGHT_NORMAL, true},
         theme::muted);
}

void Inspector::paintBody(const Json& n) {
  std::string type = n["type"].str();
  const Json& d = n["data"];
  if (type == "memo") return formMemo(d);
  if (type == "scriptStart" || (type == "start" && Truthy(d["isEntry"]))) {
    note(type == "scriptStart" ? tx("이 챕터의 시작 지점입니다. 스크립트 전환 노드가 이 스크립트를 고르면 여기서부터 진행합니다. 삭제·복제·이동할 수 없습니다.")
                               : tx("게임이 시작되는 지점(label start)입니다. 삭제·복제·이동할 수 없습니다."),
         theme::paper, theme::ink2, theme::rule);
    return;
  }
  if (type == "dialogue") return formDialogue(d);
  if (type == "choice") return formChoice(d);
  if (type == "event") return formEvent(d);
  if (type == "if") return formIf(d);
  if (type == "bgm" || type == "sfx" || type == "voice") return formAudio(type, d);
  if (type == "character") return formCharacter(d);
  if (type == "characterAnim") return formCharacterAnim(d);
  if (type == "characterMove") return formCharacterMove(d);
  if (type == "bg") return formBg(d);
  formSimple(type, d);
}

// ---------------------------------------------------------------------------------------------------
// Forms

void Inspector::formMemo(const Json& d) {
  note(tx("메모 노드는 작업용 참고 스티커이며 생성되는 Ren'Py 게임 코드에는 전혀 영향을 미치지 않습니다."), theme::accent2Soft, theme::accent2);
  textInput(key("title"), field(tx("메모 제목"), kInputH), W(d["title"].str()), [this](const std::wstring& s) { set("title", Json::String(Narrow(s))); });
  textArea(key("content"), field(tx("메모 내용"), 6 * 22.75f + 16), W(d["content"].str()), [this](const std::wstring& s) { set("content", Json::String(Narrow(s))); },
           false, false, 14, 22.75f);
  RectF row = field(tx("메모 색상"), 28);
  const Choice colors[] = {{"apricot", "살구"}, {"sage", "세이지"}, {"sky", "하늘"}, {"rose", "로즈"}};
  auto cells = split(row, 4, 6);
  for (int i = 0; i < 4; ++i) {
    std::string c = colors[i].value;
    bool on = d["color"].str() == c;
    button(cells[static_cast<size_t>(i)], tx(colors[i].label), on ? Btn::Apricot : Btn::Ghost, on, [this, c] { set("color", Json::String(c), true); });
  }
}

void Inspector::formDialogue(const Json& d) {
  const Json& project = doc_->json();
  // Speaker
  std::vector<PopupItem> items{{tx("내레이션 (화자 없음)"), L"", !Truthy(d["speakerId"])}};
  std::vector<std::string> ids{""};
  std::wstring display = tx("내레이션 (화자 없음)");
  for (const Json& c : project["characters"].items()) {
    std::wstring label = W(c["displayName"].str()) + L" (" + W(c["codeId"].str()) + L")";
    bool sel = c["id"].str() == d["speakerId"].str() && Truthy(d["speakerId"]);
    if (sel) display = label;
    items.push_back({label, L"", sel});
    ids.push_back(c["id"].str());
  }
  select(field(tx("화자 선택 (미선택 시 내레이션)"), kInputH), items, display, [this, ids](int i) {
    const std::string& v = ids[static_cast<size_t>(i)];
    set("speakerId", v.empty() ? Json() : Json::String(v), true);
  });
  // Text
  bool raw = Truthy(d["rawText"]);
  {
    // RichDialogueInput: tag buttons above the text, then the text with @/# suggestions.
    RectF area = field(raw ? tx("대사 입력 (Ren'Py 원문)") : tx("대사 입력"), 26 + 6 + 5 * 22.75f + 16);
    RectF bar{area.x, area.y, area.w, 26};
    std::wstring at = tx("@ 텍스트 효과"), hash = tx("# 윈도우 태그");
    float aw = gfx_->measure(at, {12.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD}) + 34;
    float hw = gfx_->measure(hash, {12.5f, DWRITE_FONT_WEIGHT_MEDIUM}) + 34;
    button({bar.x, bar.y, aw, 26}, at, Btn::Apricot, false, [this] { openTagMenu(L'@'); }, Glyph::Sparkles, true, 12.5f);
    button({bar.x + aw + 6, bar.y, hw, 26}, hash, Btn::Ghost, false, [this] { openTagMenu(L'#'); }, Glyph::Braces, true, 12.5f);
    std::wstring nl = tx("Enter 줄바꿈");
    float nw = gfx_->measure(nl, {12.5f}) + 2;
    gfx_->text(nl, {bar.right() - nw, bar.y, nw, 26}, {12.5f}, theme::muted);
    DrawGlyph(*gfx_, Glyph::CornerDownRight, bar.right() - nw - 10, bar.y + 13, 12, theme::muted);
    RectF box{area.x, area.y + 32, area.w, area.h - 32};
    textArea(key("text"), box, W(d["text"].str()), [this](const std::wstring& s) { set("text", Json::String(Narrow(s))); }, false, false, 14, 22.75f,
             tx("대사를 입력하세요 (Enter: 자동 줄바꿈, @: 텍스트 효과, #: 윈도우 태그)"));
    fields_.back().spec.onCaret = [this] { detectTags(); };
    fields_.back().spec.onKey = [this](UINT vk) { return tagKey(vk); };
    tagAnchor_ = box;
    tagFieldKey_ = key("text");
  }
  if (raw) {
    y_ -= 10;
    note(tx("가져온 원문 그대로 저장됩니다. \\n, \\\", [변수] 같은 Ren'Py 문법이 그대로 적용됩니다."), 0, theme::muted);
  }
  // Font
  {
    std::wstring inherit = tx("캐릭터·프로젝트 기본 폰트");
    std::vector<std::pair<std::string, std::wstring>> refs{{"", inherit},
                                                           {"builtin:korean", tx("한글 기본 (SourceHanSansLite, SDK 제공)")},
                                                           {"builtin:dejavu", tx("Ren'Py 기본 (DejaVuSans, 한글 미지원)")}};
    for (const Json& f : project["fonts"].items()) refs.push_back({f["id"].str(), W(f["name"].str())});
    std::string cur = d["font"].str();
    std::wstring shown = inherit;
    std::vector<PopupItem> fitems;
    for (const auto& r : refs) {
      bool sel = r.first == cur;
      if (sel && !cur.empty()) shown = r.second;
      fitems.push_back({r.second, L"", sel});
    }
    std::vector<std::string> values;
    for (const auto& r : refs) values.push_back(r.first);
    int pickIdx = -1;
    if (pickSystemFont_) {
      pickIdx = static_cast<int>(fitems.size());
      fitems.push_back({tx("+ 설치된 시스템 폰트에서 찾기..."), L"", false});
    }
    select(field(tx("이 대사의 폰트"), kInputH), fitems, shown, [this, values, pickIdx](int i) {
      if (pickIdx >= 0 && i == pickIdx && pickSystemFont_) {
        pickSystemFont_(tx("대사 폰트 선택"), [this](const std::string& fid) {
          if (!fid.empty()) set("font", Json::String(fid), true);
        });
        return;
      }
      if (i < 0 || i >= static_cast<int>(values.size())) return;
      const std::string& v = values[static_cast<size_t>(i)];
      if (v.empty()) edit("font", true, [](Json& dd) { dd.erase("font"); });
      else set("font", Json::String(v), true);
    });
  }
  // Window action + NVL
  auto cols = fieldRow({tx("대사창 동작"), L""}, kInputH);
  const Choice acts[] = {{"keep", "유지"}, {"show", "창 보이기"}, {"hide", "창 숨기기"}, {"auto", "자동 제어"}};
  std::string wa = d["windowAction"].str().empty() ? "keep" : d["windowAction"].str();
  std::vector<PopupItem> aitems;
  std::wstring ashown;
  std::vector<std::string> avals;
  for (const auto& a : acts) {
    aitems.push_back({tx(a.label), L"", wa == a.value});
    avals.push_back(a.value);
    if (wa == a.value) ashown = tx(a.label);
  }
  select(cols[0], aitems, ashown, [this, avals](int i) { set("windowAction", Json::String(avals[static_cast<size_t>(i)]), true); });
  checkbox(cols[1], tx("NVL 전체화면 대사로 출력"), Truthy(d["nvl"]), [this](bool v) { set("nvl", Json::Bool(v), true); });
}

void Inspector::conditionEditor(const std::string& prefix, const Json& c, std::function<void(std::function<void(Json&)>)> editCond, bool compact) {
  bool isExpr = c.find("expression") != nullptr;  // condition.expression !== undefined
  // Mode toggle: variable comparison builder or a raw Ren'Py expression.
  auto modes = split(take(24), 2, 4);
  gap(compact ? 8.0f : 16.0f);
  button(modes[0], tx("변수 비교"), Btn::Ghost, !isExpr, [editCond] { editCond([](Json& cc) { cc.erase("expression"); }); }, Glyph::File, false, 12);
  button(modes[1], tx("조건식 직접 입력"), Btn::Ghost, isExpr, [editCond, c] {
    std::string vt = c["valueType"].str();
    std::string lit = vt == "boolean" ? (Truthy(c["value"]) ? "True" : "False") : vt == "number" ? Narrow(Show(c["value"])) : Quote(Narrow(Show(c["value"])));
    std::string var = c["variable"].str();
    std::string expr = var.empty() ? "True" : var + " " + c["operator"].str() + " " + lit;
    editCond([expr](Json& cc) { cc.set("expression", Json::String(expr)); });
  }, Glyph::File, false, 12);
  if (isExpr) {
    RectF box = compact ? take(kInputH) : field(tx("조건식 (Ren'Py / Python)"), kInputH);
    if (compact) gap(8);
    textInput(key(prefix + "expr"), box, Show(c["expression"]), [editCond](const std::wstring& s) {
      std::string v = Narrow(s);
      editCond([v](Json& cc) { cc.set("expression", Json::String(v)); });
    }, true);
    return;
  }
  const Choice ops[] = {{"==", "== 같음"}, {"!=", "!= 다름"}, {">", "> 초과"}, {">=", ">= 이상"}, {"<", "< 미만"}, {"<=", "<= 이하"}};
  std::vector<PopupItem> oitems;
  std::vector<std::string> ovals;
  std::wstring oshown;
  for (const auto& o : ops) {
    std::wstring lbl = compact ? W(o.value) : tx(o.label);
    oitems.push_back({lbl, L"", c["operator"].str() == o.value});
    ovals.push_back(o.value);
    if (c["operator"].str() == o.value) oshown = lbl;
  }
  auto pickOp = [editCond, ovals](int i) {
    std::string v = ovals[static_cast<size_t>(i)];
    editCond([v](Json& cc) { cc.set("operator", Json::String(v)); });
  };
  if (compact) {
    // Option conditions: variable, operator and a value whose type follows what is typed.
    auto cells = split(take(kInputH), 3, 6);
    gap(4);
    textInput(key(prefix + "var"), cells[0], W(c["variable"].str()), [editCond](const std::wstring& s) {
      std::string v = Narrow(s);
      editCond([v](Json& cc) { cc.set("variable", Json::String(v)); });
    }, false, &vars_);
    select(cells[1], oitems, oshown, pickOp);
    textInput(key(prefix + "val"), cells[2], Show(c["value"]), [editCond](const std::wstring& s) {
      std::string raw = Narrow(s);
      double num;
      bool isBool = raw == "true" || raw == "false";
      bool isNum = !raw.empty() && ParseJsNumberInput(s, num);
      editCond([raw, isBool, isNum, num](Json& cc) {
        cc.set("valueType", Json::String(isBool ? "boolean" : isNum ? "number" : "string"));
        cc.set("value", isBool ? Json::Bool(raw == "true") : isNum ? Json::Number(num) : Json::String(raw));
      });
    });
    return;
  }
  textInput(key(prefix + "var"), field(tx("검사할 변수 이름"), kInputH), W(c["variable"].str()), [editCond](const std::wstring& s) {
    std::string v = Narrow(s);
    editCond([v](Json& cc) { cc.set("variable", Json::String(v)); });
  }, false, &vars_);
  checkbox(take(22), tx("영구 변수(persistent) 검사"), Truthy(c["persistent"]), [editCond](bool v) { editCond([v](Json& cc) { cc.set("persistent", Json::Bool(v)); }); }, true);
  gap();
  auto cols = fieldRow({tx("값 형식"), tx("비교 연산자")}, kInputH);
  const Choice vts[] = {{"boolean", "True/False"}, {"number", "숫자"}, {"string", "문자열"}};
  std::vector<PopupItem> vitems;
  std::vector<std::string> vvals;
  std::wstring vshown;
  for (const auto& v : vts) {
    std::wstring lbl = std::string(v.value) == "boolean" ? L"True/False" : tx(v.label);
    vitems.push_back({lbl, L"", c["valueType"].str() == v.value});
    vvals.push_back(v.value);
    if (c["valueType"].str() == v.value) vshown = lbl;
  }
  select(cols[0], vitems, vshown, [editCond, vvals](int i) {
    std::string vt = vvals[static_cast<size_t>(i)];
    editCond([vt](Json& cc) {
      cc.set("valueType", Json::String(vt));
      cc.set("value", vt == "boolean" ? Json::Bool(true) : vt == "number" ? Json::Number(0) : Json::String(""));
    });
  });
  select(cols[1], oitems, oshown, pickOp);
  RectF valBox = field(tx("비교 기준 값"), kInputH);
  std::string vt = c["valueType"].str();
  if (vt == "boolean") {
    select(valBox, {{L"True", L"", Truthy(c["value"])}, {L"False", L"", !Truthy(c["value"])}}, Truthy(c["value"]) ? L"True" : L"False",
           [editCond](int i) { editCond([i](Json& cc) { cc.set("value", Json::Bool(i == 0)); }); });
  } else if (vt == "number") {
    numberInput(key(prefix + "num"), valBox, NumOr(c["value"], 0), [editCond](double v) { editCond([v](Json& cc) { cc.set("value", Json::Number(v)); }); });
  } else {
    textInput(key(prefix + "str"), valBox, Show(c["value"]), [editCond](const std::wstring& s) {
      std::string v = Narrow(s);
      editCond([v](Json& cc) { cc.set("value", Json::String(v)); });
    });
  }
}

void Inspector::formChoice(const Json& d) {
  const Json& project = doc_->json();
  std::vector<PopupItem> items{{tx("내레이션 / 없음"), L"", !Truthy(d["speakerId"])}};
  std::vector<std::string> ids{""};
  std::wstring display = tx("내레이션 / 없음");
  for (const Json& c : project["characters"].items()) {
    bool sel = Truthy(d["speakerId"]) && c["id"].str() == d["speakerId"].str();
    if (sel) display = W(c["displayName"].str());
    items.push_back({W(c["displayName"].str()), L"", sel});
    ids.push_back(c["id"].str());
  }
  select(field(tx("안내 문구 화자 (선택 사항)"), kInputH), items, display, [this, ids](int i) {
    const std::string& v = ids[static_cast<size_t>(i)];
    set("speakerId", v.empty() ? Json() : Json::String(v), true);
  });
  bool raw = Truthy(d["rawText"]);
  textInput(key("prompt"), field(raw ? tx("선택지 안내 문구 (Ren'Py 원문)") : tx("선택지 안내 문구"), kInputH), W(d["promptText"].str()),
            [this](const std::wstring& s) { set("promptText", Json::String(Narrow(s))); });
  if (raw) {
    y_ -= 10;
    note(tx("가져온 원문 그대로 저장됩니다. \\n, \\\", [변수] 같은 Ren'Py 문법이 그대로 적용됩니다."), 0, theme::muted);
  }

  const Json& options = d["options"];
  size_t count = options.size();
  RectF head = take(24);
  gfx_->text(tx("선택지 항목"), head, {12.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, theme::muted);
  std::wstring addLabel = tx("추가");
  float aw = gfx_->measure(addLabel, {12.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD}) + 36;
  button({head.right() - aw, head.y, aw, 24}, addLabel, Btn::Apricot, false, [this, count] {
    std::string text = Narrow(tx("선택지 {0}", {std::to_wstring(count + 1)}));
    edit("options", true, [text](Json& dd) {
      Json* opts = dd.find("options");
      if (!opts || !opts->isArray()) {
        dd.set("options", Json::Array());
        opts = dd.find("options");
      }
      Json o = Json::Object();
      o.set("id", Json::String("o_" + Base36Now()));
      o.set("text", Json::String(text));
      opts->push(o);
    });
  }, Glyph::Plus, true, 12.5f);
  gap(8);

  for (size_t i = 0; i < count; ++i) {
    const Json& opt = options[i];
    std::string oid = opt["id"].str();
    bool hasCond = Truthy(opt["hasCondition"]) && opt["condition"].isObject();
    bool isExpr = hasCond && opt["condition"].find("expression") != nullptr;
    float innerH = 34 + 8 + 22 + (hasCond ? 8 + 24 + 8 + kInputH : 0);
    RectF box = take(innerH + 20);
    gap(8);
    gfx_->fillRound(box, theme::radiusInner, theme::paper);
    gfx_->strokeRound({box.x + 0.5f, box.y + 0.5f, box.w - 1, box.h - 1}, theme::radiusInner, theme::rule);
    RectF line{box.x + 10, box.y + 10, box.w - 20, 34};
    gfx_->text(L"#" + std::to_wstring(i + 1), {line.x, line.y, 26, 34}, {12.0f, DWRITE_FONT_WEIGHT_NORMAL, true}, theme::accent2);
    float bx = line.right();
    auto move = [this, i](size_t to) {
      edit("options", true, [i, to](Json& dd) {
        auto& v = dd.find("options")->items();
        Json item = v[i];
        v.erase(v.begin() + static_cast<long>(i));
        v.insert(v.begin() + static_cast<long>(to), item);
      });
    };
    if (count > 1) {
      bx -= 26;
      iconButton({bx, line.y + 5, 24, 24}, Glyph::Trash, theme::rose, true, [this, i] {
        edit("options", true, [i](Json& dd) {
          auto& v = dd.find("options")->items();
          v.erase(v.begin() + static_cast<long>(i));
        });
      });
    }
    bx -= 26;
    iconButton({bx, line.y + 5, 24, 24}, Glyph::ArrowDown, theme::ink2, i + 1 < count, [move, i] { move(i + 1); });
    bx -= 26;
    iconButton({bx, line.y + 5, 24, 24}, Glyph::ArrowUp, theme::ink2, i > 0, [move, i] { move(i - 1); });
    textInput(key("opt:" + oid + ":text"), {line.x + 28, line.y, bx - line.x - 32, 34}, W(opt["text"].str()), [this, i](const std::wstring& s) {
      std::string v = Narrow(s);
      edit("options", false, [i, v](Json& dd) { dd.find("options")->items()[i].set("text", Json::String(v)); });
    });
    float saveY = y_;
    RectF saveCol = col_;
    col_ = {box.x + 10, 0, box.w - 20, 0};
    y_ = line.bottom() + 8;
    checkbox(take(22), tx("조건 충족 시에만 선택지 표시"), Truthy(opt["hasCondition"]), [this, i](bool v) {
      std::string firstVar = vars_.empty() ? "event_flag" : vars_[0];
      edit("options", true, [i, v, firstVar](Json& dd) {
        Json& o = dd.find("options")->items()[i];
        o.set("hasCondition", Json::Bool(v));
        if (!o["condition"].isObject()) {
          Json c = Json::Object();
          c.set("variable", Json::String(firstVar));
          c.set("operator", Json::String("=="));
          c.set("valueType", Json::String("boolean"));
          c.set("value", Json::Bool(true));
          o.set("condition", c);
        }
      });
    }, true);
    if (hasCond) {
      y_ += 8;
      (void)isExpr;
      conditionEditor("opt:" + oid + ":", opt["condition"], [this, i](std::function<void(Json&)> fn) {
        edit("options", false, [i, fn](Json& dd) {
          Json& o = dd.find("options")->items()[i];
          Json* c = o.find("condition");
          if (c) fn(*c);
        });
      }, true);
    }
    col_ = saveCol;
    y_ = saveY;
  }
}

void Inspector::formEvent(const Json& d) {
  textInput(key("title"), field(tx("이벤트 설명"), kInputH), W(d["title"].str()), [this](const std::wstring& s) { set("title", Json::String(Narrow(s))); });
  const Json& ops = d["operations"];
  size_t count = ops.size();
  RectF head = take(24);
  gfx_->text(tx("변수 연산 목록"), head, {12.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, theme::muted);
  std::wstring addLabel = tx("연산 추가");
  float aw = gfx_->measure(addLabel, {12.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD}) + 36;
  button({head.right() - aw, head.y, aw, 24}, addLabel, Btn::Apricot, false, [this] {
    std::string var = vars_.empty() ? Narrow(tx("새 변수")) : vars_[0];
    edit("operations", false, [var](Json& dd) {
      Json* o = dd.find("operations");
      if (!o || !o->isArray()) {
        dd.set("operations", Json::Array());
        o = dd.find("operations");
      }
      Json op = Json::Object();
      op.set("id", Json::String("op_" + Base36Now()));
      op.set("variable", Json::String(var));
      op.set("valueType", Json::String("number"));
      op.set("operator", Json::String("+="));
      op.set("value", Json::Number(1));
      o->push(op);
    });
  }, Glyph::Plus, true, 12.5f);
  gap(8);
  for (size_t i = 0; i < count; ++i) {
    const Json& op = ops[i];
    std::string oid = op["id"].str();
    RectF box = take(10 + 34 + 8 + 34 + 8 + 22 + 10);
    gap(8);
    gfx_->fillRound(box, theme::radiusInner, theme::paper);
    gfx_->strokeRound({box.x + 0.5f, box.y + 0.5f, box.w - 1, box.h - 1}, theme::radiusInner, theme::rule);
    auto editOp = [this, i](std::function<void(Json&)> fn) {
      edit("operations", false, [i, fn](Json& dd) { fn(dd.find("operations")->items()[i]); });
    };
    RectF line{box.x + 10, box.y + 10, box.w - 20, 34};
    float right = line.right();
    if (count > 1) {
      right -= 28;
      iconButton({right, line.y + 5, 24, 24}, Glyph::Trash, theme::rose, true, [this, i] {
        edit("operations", false, [i](Json& dd) {
          auto& v = dd.find("operations")->items();
          v.erase(v.begin() + static_cast<long>(i));
        });
      });
      right -= 4;
    }
    textInput(key("op:" + oid + ":var"), {line.x, line.y, right - line.x, 34}, W(op["variable"].str()), [editOp](const std::wstring& s) {
      std::string v = Narrow(s);
      editOp([v](Json& o) { o.set("variable", Json::String(v)); });
    }, false, &vars_);
    auto cells = split({line.x, line.bottom() + 8, line.w, 34}, 3, 6);
    std::string vt = op["valueType"].str();
    const Choice vts[] = {{"boolean", "True/False"}, {"number", "숫자"}, {"string", "문자열"}};
    std::vector<PopupItem> vitems;
    std::vector<std::string> vvals;
    std::wstring vshown;
    for (const auto& v : vts) {
      std::wstring lbl = std::string(v.value) == "boolean" ? L"True/False" : tx(v.label);
      vitems.push_back({lbl, L"", vt == v.value});
      vvals.push_back(v.value);
      if (vt == v.value) vshown = lbl;
    }
    std::string curOp = op["operator"].str();
    select(cells[0], vitems, vshown, [editOp, vvals, curOp](int k) {
      std::string nv = vvals[static_cast<size_t>(k)];
      editOp([nv, curOp](Json& o) {
        o.set("valueType", Json::String(nv));
        o.set("operator", Json::String(nv == "number" ? curOp : "="));
        o.set("value", nv == "boolean" ? Json::Bool(true) : nv == "number" ? Json::Number(0) : Json::String(""));
      });
    });
    std::vector<Choice> opChoices{{"=", "= 대입"}};
    if (vt == "number") {
      opChoices.push_back({"+=", "+= 덧셈"});
      opChoices.push_back({"-=", "-= 뺄셈"});
      opChoices.push_back({"*=", "*= 곱셈"});
      opChoices.push_back({"/=", "/= 나눗셈"});
    }
    std::vector<PopupItem> oitems;
    std::vector<std::string> ovals;
    std::wstring oshown;
    for (const auto& o : opChoices) {
      oitems.push_back({tx(o.label), L"", curOp == o.value});
      ovals.push_back(o.value);
      if (curOp == o.value) oshown = tx(o.label);
    }
    select(cells[1], oitems, oshown, [editOp, ovals](int k) {
      std::string v = ovals[static_cast<size_t>(k)];
      editOp([v](Json& o) { o.set("operator", Json::String(v)); });
    });
    if (vt == "boolean") {
      bool val = Show(op["value"]) == L"true";
      select(cells[2], {{L"True", L"", val}, {L"False", L"", !val}}, val ? L"True" : L"False",
             [editOp](int k) { editOp([k](Json& o) { o.set("value", Json::Bool(k == 0)); }); });
    } else if (vt == "number") {
      double v = op["value"].isNumber() ? op["value"].asNumber() : JV(op["value"]).num();
      numberInput(key("op:" + oid + ":num"), cells[2], std::isfinite(v) ? v : 0, [editOp](double nv) { editOp([nv](Json& o) { o.set("value", Json::Number(nv)); }); });
    } else {
      textInput(key("op:" + oid + ":str"), cells[2], Show(op["value"]), [editOp](const std::wstring& s) {
        std::string v = Narrow(s);
        editOp([v](Json& o) { o.set("value", Json::String(v)); });
      });
    }
    checkbox({line.x, line.bottom() + 8 + 34 + 8, line.w, 22}, tx("영구 변수로 저장 (persistent: 게임 재시작/회차 후에도 유지)"), Truthy(op["persistent"]),
             [editOp](bool v) { editOp([v](Json& o) { o.set("persistent", Json::Bool(v)); }); }, true);
  }
}

void Inspector::formIf(const Json& d) {
  textInput(key("title"), field(tx("조건 설명"), kInputH), W(d["title"].str()), [this](const std::wstring& s) { set("title", Json::String(Narrow(s))); });
  conditionEditor("cond:", d["condition"], [this](std::function<void(Json&)> fn) {
    edit("condition", false, [fn](Json& dd) {
      Json* c = dd.find("condition");
      if (!c || !c->isObject()) {
        dd.set("condition", Json::Object());
        c = dd.find("condition");
      }
      fn(*c);
    });
  }, false);
}

void Inspector::formAudio(const std::string& type, const Json& d) {
  const Json& project = doc_->json();
  std::string action = d["action"].str();
  auto audioPreviewBar = [&](const std::string& audioId, double vol) {
    if (!audio_ || audioId.empty()) return;
    std::string rel;
    for (const Json& a : project["audio"].items())
      if (a["id"].str() == audioId) {
        rel = a["filePath"].str();
        break;
      }
    if (rel.empty()) return;
    std::wstring absPath = doc_->assetPath(rel);
    bool active = audio_->previewPath() == absPath && (audio_->previewPlaying() || audio_->previewPaused());
    bool playing = audio_->previewPath() == absPath && audio_->previewPlaying();
    RectF r = take(36);
    gap();
    gfx_->fillRound(r, theme::radiusInner, theme::paper);
    gfx_->strokeRound({r.x + 0.5f, r.y + 0.5f, r.w - 1, r.h - 1}, theme::radiusInner, active ? theme::accent : theme::rule);
    RectF pb{r.x + 6, r.y + 5, 26, 26};
    bool phv = pb.contains(mouseX_, mouseY_) && clip_.contains(mouseX_, mouseY_);
    gfx_->fillCircle(pb.x + 13, pb.y + 13, 13, active ? theme::accent : phv ? theme::paper4 : theme::paper3);
    if (playing) {
      gfx_->fillRound({pb.x + 9, pb.y + 8, 3, 10}, 1, theme::accentInk);
      gfx_->fillRound({pb.x + 14, pb.y + 8, 3, 10}, 1, theme::accentInk);
    } else {
      DrawGlyph(*gfx_, Glyph::Play, pb.x + 14, pb.y + 13, 11, active ? theme::accentInk : theme::ink);
    }
    addHit(pb, [this, absPath, vol] {
      audio_->togglePreview(absPath, static_cast<float>(std::clamp(vol, 0.0, 1.0)));
      std::wstring err = audio_->previewError();
      if (!err.empty() && toast_) toast_(err);
    });
    if (active) {
      double pos = audio_->previewPosition(), dur = audio_->previewDuration();
      float frac = dur > 0.001 ? static_cast<float>(std::clamp(pos / dur, 0.0, 1.0)) : 0.0f;
      int ps = static_cast<int>(pos), ds = static_cast<int>(dur);
      wchar_t tb[32];
      swprintf_s(tb, L"%d:%02d / %d:%02d", ps / 60, ps % 60, ds / 60, ds % 60);
      float tw = gfx_->measure(tb, {11.0f, DWRITE_FONT_WEIGHT_NORMAL, true}) + 6;
      RectF bar{pb.right() + 8, r.y + 15, std::max(40.0f, r.right() - pb.right() - tw - 20), 6};
      gfx_->fillRound(bar, 3, theme::paper3);
      if (frac > 0) gfx_->fillRound({bar.x, bar.y, std::max(4.0f, bar.w * frac), bar.h}, 3, theme::accent);
      addHit({bar.x, r.y, bar.w, r.h}, [this, bar, dur] {
        if (!audio_ || dur <= 0) return;
        float t = std::clamp((mouseX_ - bar.x) / std::max(1.0f, bar.w), 0.0f, 1.0f);
        audio_->seekPreview(t * dur);
      });
      gfx_->text(tb, {bar.right() + 6, r.y, tw, r.h}, {11.0f, DWRITE_FONT_WEIGHT_NORMAL, true}, theme::muted);
    } else {
      gfx_->text(tx("미리듣기"), {pb.right() + 10, r.y, r.right() - pb.right() - 18, r.h}, {12.5f}, theme::muted);
      addHit({pb.right(), r.y, r.right() - pb.right(), r.h}, [this, absPath, vol] {
        audio_->togglePreview(absPath, static_cast<float>(std::clamp(vol, 0.0, 1.0)));
        std::wstring err = audio_->previewError();
        if (!err.empty() && toast_) toast_(err);
      });
    }
  };
  auto audioSelect = [&](const std::wstring& labelText, const std::wstring& empty, bool bgmOnly) {
    std::vector<PopupItem> items{{empty, L"", d["audioId"].str().empty()}};
    std::vector<std::string> ids{""};
    std::wstring shown = empty;
    for (const Json& a : project["audio"].items()) {
      bool isBgm = a["category"].str() == "bgm";
      if (bgmOnly != isBgm) continue;
      std::wstring lbl = L"[" + W(a["folder"].str()) + L"] " + W(a["name"].str());
      bool sel = !d["audioId"].str().empty() && a["id"].str() == d["audioId"].str();
      if (sel) shown = lbl;
      items.push_back({lbl, L"", sel});
      ids.push_back(a["id"].str());
    }
    select(field(labelText, kInputH), items, shown, [this, ids](int i) { set("audioId", Json::String(ids[static_cast<size_t>(i)]), true); });
  };
  if (type == "bgm") {
    RectF row = field(tx("BGM 상태"), 30);
    const Choice acts[] = {{"play", "시작"}, {"swap", "교체"}, {"stop", "중단"}};
    auto cells = split(row, 3, 6);
    for (int i = 0; i < 3; ++i) {
      std::string v = acts[i].value;
      button(cells[static_cast<size_t>(i)], tx(acts[i].label), Btn::Ghost, action == v, [this, v] { set("action", Json::String(v), true); });
    }
    if (action != "stop") {
      audioSelect(tx("BGM 오디오"), tx("-- BGM 선택 --"), true);
      audioPreviewBar(d["audioId"].str(), NumOr(d["volume"], 0.8));
    }
    std::vector<std::wstring> labels;
    if (action != "stop") labels.push_back(tx("페이드인 (초)"));
    labels.push_back(tx("페이드아웃 (초)"));
    auto cols = fieldRow(labels, kInputH);
    size_t c = 0;
    if (action != "stop") numberInput(key("fadeIn"), cols[c++], NumOr(d["fadeIn"], 0.5), [this](double v) { set("fadeIn", Json::Number(v)); });
    numberInput(key("fadeOut"), cols[c], NumOr(d["fadeOut"], 0.5), [this](double v) { set("fadeOut", Json::Number(v)); });
    if (action != "stop") {
      double vol = NumOr(d["volume"], 0.8);
      slider(key("volume"), field(tx("볼륨 ({0}%)", {std::to_wstring(static_cast<int>(Round(vol * 100)))}), 20), vol, 0, 1, 0.05,
             [this](double v) { set("volume", Json::Number(v)); });
      checkbox(take(22), tx("반복 재생"), !(d["loop"].type() == Json::Type::Bool && !d["loop"].asBool()), [this](bool v) { set("loop", Json::Bool(v), true); });
      gap();
    }
    return;
  }
  if (type == "sfx") {
    audioSelect(tx("효과음 선택 (BGM 유지)"), tx("-- 효과음 선택 --"), false);
    double vol = NumOr(d["volume"], 0.9);
    audioPreviewBar(d["audioId"].str(), vol);
    slider(key("volume"), field(tx("볼륨 ({0}%)", {std::to_wstring(static_cast<int>(Round(vol * 100)))}), 20), vol, 0, 1, 0.05,
           [this](double v) { set("volume", Json::Number(v)); });
    return;
  }
  // voice
  auto cells = split(take(30), 2, 6);
  gap();
  button(cells[0], tx("보이스 재생"), Btn::Ghost, action == "play", [this] { set("action", Json::String("play"), true); });
  button(cells[1], tx("보이스 정지"), Btn::Ghost, action == "stop", [this] { set("action", Json::String("stop"), true); });
  if (action == "play") {
    audioSelect(tx("보이스 파일 선택 (다음 대사로 넘기면 자동 정지)"), tx("-- 오디오 선택 --"), false);
    audioPreviewBar(d["audioId"].str(), NumOr(d["volume"], 1.0));
  }
}

void Inspector::positionPresets(const Json& d) {
  struct Preset {
    const char* key;
    const char* label;
    double x;
  };
  static const Preset presets[] = {{"left1", "좌측 1 (끝)", 0.1},    {"left2", "좌측 2 (중간)", 0.24},  {"left3", "좌측 3 (안쪽)", 0.37}, {"center", "중앙", 0.5},
                                   {"right1", "우측 1 (안쪽)", 0.63}, {"right2", "우측 2 (중간)", 0.76}, {"right3", "우측 3 (끝)", 0.9}};
  RectF area = take(26 * 2 + 4);
  gap();
  auto rows = split({area.x, area.y, area.w, 26}, 4, 4);
  auto rows2 = split({area.x, area.y + 30, area.w, 26}, 4, 4);
  for (int i = 0; i < 8; ++i) {
    RectF cell = i < 4 ? rows[static_cast<size_t>(i)] : rows2[static_cast<size_t>(i - 4)];
    if (i < 7) {
      const Preset& p = presets[i];
      std::string k = p.key;
      double x = p.x;
      button(cell, CutParen(tx(p.label)), Btn::Ghost, d["positionPreset"].str() == k, [this, k, x] {
        edit("positionPreset", true, [k, x](Json& dd) {
          dd.set("positionPreset", Json::String(k));
          dd.set("xalign", Json::Number(x));
          dd.set("yalign", Json::Number(1));
        });
      }, Glyph::File, false, 12);
    } else {
      bool flip = Truthy(d["flipX"]);
      button(cell, tx("반전"), flip ? Btn::Apricot : Btn::Ghost, flip, [this, flip] { set("flipX", Json::Bool(!flip), true); }, Glyph::FlipH, true, 12);
    }
  }
}

void Inspector::formCharacter(const Json& d) {
  const Json& project = doc_->json();
  std::string action = d["action"].str();
  auto cells = split(take(30), 2, 6);
  gap();
  button(cells[0], tx("캐릭터 표시"), Btn::Ghost, action == "show", [this] { set("action", Json::String("show"), true); });
  button(cells[1], tx("캐릭터 퇴장"), Btn::Ghost, action == "hide", [this] { set("action", Json::String("hide"), true); });
  const Json* ch = FindById(project["characters"], d["characterId"].str());
  if (d["characterId"].str().empty()) ch = nullptr;
  std::vector<PopupItem> items{{tx("-- 캐릭터 선택 --"), L"", !ch}};
  std::vector<std::string> ids{""};
  for (const Json& c : project["characters"].items()) {
    items.push_back({W(c["displayName"].str()), L"", ch == &c});
    ids.push_back(c["id"].str());
  }
  select(field(tx("캐릭터 선택"), kInputH), items, ch ? W((*ch)["displayName"].str()) : tx("-- 캐릭터 선택 --"), [this, ids](int i) {
    std::string cid = ids[static_cast<size_t>(i)];
    const Json* c = FindById(doc_->json()["characters"], cid);
    std::string sprite = c && (*c)["sprites"].size() ? (*c)["sprites"][0]["id"].str() : "";
    edit("characterId", true, [cid, sprite](Json& dd) {
      dd.set("characterId", Json::String(cid));
      dd.set("spriteId", Json::String(sprite));
    });
  });
  if (action != "show" || !ch) return;

  // Sprites
  const Json& sprites = (*ch)["sprites"];
  int rowsN = static_cast<int>((sprites.size() + 2) / 3);
  RectF grid = field(tx("{0} 표정/복장 선택", {W((*ch)["displayName"].str())}), rowsN * 112.0f + std::max(0, rowsN - 1) * 6.0f);
  float cw = (grid.w - 12) / 3;
  for (size_t i = 0; i < sprites.size(); ++i) {
    const Json& sp = sprites[i];
    RectF c{grid.x + (i % 3) * (cw + 6), grid.y + (i / 3) * 118.0f, cw, 112};
    std::string sid = sp["id"].str();
    card(c, d["spriteId"].str() == sid, [this, sid] { set("spriteId", Json::String(sid), true); });
    if (c.bottom() >= body_.y && c.y <= body_.bottom())
      gfx_->drawImage(gfx_->image(doc_->assetPath(sp["filePath"].str()), 160), {c.x + 6, c.y + 6, c.w - 12, 64}, false);
    gfx_->text(W(sp["expression"].str()), {c.x + 4, c.y + 74, c.w - 8, 18}, {12.0f, DWRITE_FONT_WEIGHT_MEDIUM}, theme::ink, TextAlign::Center);
    gfx_->text(W(sp["outfit"].str() + "/" + sp["pose"].str()), {c.x + 4, c.y + 91, c.w - 8, 16}, {11.0f}, theme::muted, TextAlign::Center);
  }
  // Placement
  std::string placement = d["placement"].str().empty() ? "studio" : d["placement"].str();
  RectF prow = field(tx("위치 지정 방식"), 26);
  const Choice modes[] = {{"studio", "위치 지정"}, {"keep", "현재 위치 유지"}, {"raw", "Ren'Py 위치식"}};
  auto pcells = split(prow, 3, 4);
  for (int i = 0; i < 3; ++i) {
    std::string m = modes[i].value;
    bool needRawAt = m == "raw" && d["rawAt"].str().empty();
    button(pcells[static_cast<size_t>(i)], tx(modes[i].label), Btn::Ghost, placement == m, [this, m, needRawAt] {
      edit("placement", true, [m, needRawAt](Json& dd) {
        dd.set("placement", Json::String(m));
        if (needRawAt) dd.set("rawAt", Json::String("center"));
      });
    }, Glyph::File, false, 12);
  }
  if (d["placement"].str() == "raw")
    textInput(key("rawAt"), field(tx("at 위치식 (예: left, right, center)"), kInputH), W(d["rawAt"].str()),
              [this](const std::wstring& s) { set("rawAt", Json::String(Narrow(s))); }, true);
  if (placement == "studio") {
    RectF l = take(18);
    label(l, tx("위치 프리셋 (우측 게임 화면에서 드래그로도 조절 가능)"));
    y_ += kLabelGap;
    positionPresets(d);
    auto cols = fieldRow({tx("X 좌표"), tx("Y 좌표"), tx("배율")}, kInputH);
    numberInput(key("xalign"), cols[0], std::stod(ToFixed(NumOr(d["xalign"], 0.5), 2)), [this](double v) {
      edit("xalign", false, [v](Json& dd) {
        dd.set("positionPreset", Json::String("custom"));
        dd.set("xalign", Json::Number(v));
      });
    });
    numberInput(key("yalign"), cols[1], std::stod(ToFixed(NumOr(d["yalign"], 1), 2)), [this](double v) {
      edit("yalign", false, [v](Json& dd) {
        dd.set("positionPreset", Json::String("custom"));
        dd.set("yalign", Json::Number(v));
      });
    });
    numberInput(key("scale"), cols[2], NumOr(d["scale"], 1), [this](double v) { set("scale", Json::Number(v)); });
  }
}

void Inspector::formCharacterAnim(const Json& d) {
  const Json& project = doc_->json();
  std::vector<PopupItem> items{{tx("-- 캐릭터 선택 --"), L"", d["characterId"].str().empty()}};
  std::vector<std::string> ids{""};
  std::wstring shown = tx("-- 캐릭터 선택 --");
  for (const Json& c : project["characters"].items()) {
    bool sel = !d["characterId"].str().empty() && c["id"].str() == d["characterId"].str();
    if (sel) shown = W(c["displayName"].str());
    items.push_back({W(c["displayName"].str()), L"", sel});
    ids.push_back(c["id"].str());
  }
  select(field(tx("대상 캐릭터"), kInputH), items, shown, [this, ids](int i) { set("characterId", Json::String(ids[static_cast<size_t>(i)]), true); });
  struct Anim {
    const char* key;
    const char* label;
    const char* desc;
  };
  static const Anim anims[] = {{"jump", "점프", "위로 통통 튀어오르는 움직임"},
                               {"shake", "흔들기 (화남/충격)", "좌우로 빠르게 흔들리는 연출"},
                               {"nod", "끄덕임", "아래로 고개를 끄덕이는 움직임"},
                               {"bounce", "바운스 (신남)", "탄력 있게 통통 튀는 움직임"},
                               {"startle", "깜짝 놀람", "순간적으로 움찔하며 커지는 연출"},
                               {"sway", "좌우 흔들림", "부드럽게 좌우로 기울어지는 움직임"},
                               {"flash", "깜빡임 (피격/강조)", "투명도가 빠르게 깜빡이는 연출"}};
  RectF grid = field(tx("애니메이션 선택"), 4 * 52.0f + 3 * 6);
  float cw = (grid.w - 6) / 2;
  for (int i = 0; i < 7; ++i) {
    RectF c{grid.x + (i % 2) * (cw + 6), grid.y + (i / 2) * 58.0f, cw, 52};
    std::string k = anims[i].key;
    card(c, d["animation"].str() == k, [this, k] { set("animation", Json::String(k), true); });
    gfx_->text(tx(anims[i].label), {c.x + 10, c.y + 7, c.w - 20, 20}, {13.5f, DWRITE_FONT_WEIGHT_MEDIUM}, theme::ink);
    gfx_->text(tx(anims[i].desc), {c.x + 10, c.y + 28, c.w - 20, 17}, {11.5f}, theme::muted);
  }
  auto cols = fieldRow({tx("반복 횟수"), tx("속도(초)"), tx("강도(px)")}, kInputH);
  numberInput(key("repeat"), cols[0], NumOr(d["repeatCount"], 2), [this](double v) { set("repeatCount", Json::Number(std::max(1.0, v))); });
  numberInput(key("duration"), cols[1], NumOr(d["duration"], 0.18), [this](double v) { set("duration", Json::Number(v)); });
  numberInput(key("intensity"), cols[2], NumOr(d["intensity"], 40), [this](double v) { set("intensity", Json::Number(v)); });
}

void Inspector::formCharacterMove(const Json& d) {
  const Json& project = doc_->json();
  std::vector<PopupItem> items{{tx("-- 캐릭터 선택 --"), L"", d["characterId"].str().empty()}};
  std::vector<std::string> ids{""};
  std::wstring shown = tx("-- 캐릭터 선택 --");
  for (const Json& c : project["characters"].items()) {
    bool sel = !d["characterId"].str().empty() && c["id"].str() == d["characterId"].str();
    if (sel) shown = W(c["displayName"].str());
    items.push_back({W(c["displayName"].str()), L"", sel});
    ids.push_back(c["id"].str());
  }
  select(field(tx("이동할 캐릭터"), kInputH), items, shown, [this, ids](int i) { set("characterId", Json::String(ids[static_cast<size_t>(i)]), true); });
  RectF l = take(18);
  label(l, tx("목표 위치 프리셋"));
  y_ += kLabelGap;
  positionPresets(d);
  auto cols = fieldRow({tx("이동 시간(초)"), tx("가속 곡선")}, kInputH);
  numberInput(key("duration"), cols[0], NumOr(d["duration"], 0.5), [this](double v) { set("duration", Json::Number(v)); });
  const Choice eases[] = {{"ease", "부드럽게 (Ease)"}, {"linear", "일정 속도 (Linear)"}, {"easein", "천천히 출발"}, {"easeout", "천천히 도착"}, {"bounce", "통통 튀며 도착"}};
  std::string cur = d["easing"].str().empty() ? "ease" : d["easing"].str();
  std::vector<PopupItem> eitems;
  std::vector<std::string> evals;
  std::wstring eshown;
  for (const auto& e : eases) {
    eitems.push_back({tx(e.label), L"", cur == e.value});
    evals.push_back(e.value);
    if (cur == e.value) eshown = tx(e.label);
  }
  select(cols[1], eitems, eshown, [this, evals](int i) { set("easing", Json::String(evals[static_cast<size_t>(i)]), true); });
}

void Inspector::formBg(const Json& d) {
  const Json& project = doc_->json();
  const Json& bgs = project["backgrounds"];
  int rowsN = static_cast<int>((bgs.size() + 1) / 2);
  RectF grid = field(tx("배경 이미지 선택"), std::max(0, rowsN) * 96.0f + std::max(0, rowsN - 1) * 8.0f);
  float cw = (grid.w - 8) / 2;
  for (size_t i = 0; i < bgs.size(); ++i) {
    const Json& bg = bgs[i];
    RectF c{grid.x + (i % 2) * (cw + 8), grid.y + (i / 2) * 104.0f, cw, 96};
    std::string bid = bg["id"].str();
    card(c, d["bgId"].str() == bid, [this, bid] { set("bgId", Json::String(bid), true); });
    RectF img{c.x + 4, c.y + 4, c.w - 8, 64};
    if (c.bottom() >= body_.y && c.y <= body_.bottom()) {
      gfx_->pushClip(img);
      gfx_->drawImage(gfx_->image(doc_->assetPath(bg["filePath"].str()), 240), img, true);
      gfx_->popClip();
    }
    gfx_->text(W(bg["name"].str()), {c.x + 6, c.y + 72, c.w - 12, 18}, {12.5f, DWRITE_FONT_WEIGHT_MEDIUM}, theme::ink);
  }
  struct Tr {
    const char* key;
    const char* label;
  };
  static const Tr trs[] = {{"none", "즉시 전환"},           {"dissolve", "디졸브"},   {"fadein", "페이드인"},     {"fadeout", "페이드아웃 후 전환"},
                           {"mosaic", "모자이크 (픽셀화)"}, {"blur", "블러 (흐림)"}, {"wipeleft", "좌측 와이프"}, {"wiperight", "우측 와이프"},
                           {"blinds", "블라인드"}};
  std::string cur = d["transition"].str().empty() ? "dissolve" : d["transition"].str();
  std::vector<PopupItem> items;
  std::vector<std::string> vals;
  std::wstring shown;
  for (const auto& t : trs) {
    items.push_back({tx(t.label), L"", cur == t.key});
    vals.push_back(t.key);
    if (cur == t.key) shown = tx(t.label);
  }
  select(field(tx("전환 효과"), kInputH), items, shown, [this, vals](int i) { set("transition", Json::String(vals[static_cast<size_t>(i)]), true); });
  numberInput(key("duration"), field(tx("전환 시간(초)"), kInputH), NumOr(d["duration"], 0.6), [this](double v) { set("duration", Json::Number(v)); });
}

void Inspector::formSimple(const std::string& type, const Json& d) {
  const Json& project = doc_->json();
  auto textField = [&](const char* fieldName, const std::wstring& labelText, bool mono = false) {
    std::string f = fieldName;
    textInput(key(f), field(labelText, kInputH), W(d[fieldName].str()), [this, f](const std::wstring& s) { set(f, Json::String(Narrow(s))); }, mono);
  };
  if (type == "scriptSwitch") {
    std::vector<PopupItem> items{{tx("-- 스크립트 선택 --"), L"", d["targetScriptId"].str().empty()}};
    std::vector<std::string> ids{""};
    std::wstring shown = tx("-- 스크립트 선택 --");
    size_t i = 0;
    for (const Json& sc : project["scripts"].items()) {
      std::wstring lbl = W(sc["title"].str()) + L" (" + W(sc["fileName"].str()) + L")" + (i == 0 ? tx(" · 게임 시작") : L"");
      bool sel = !d["targetScriptId"].str().empty() && sc["id"].str() == d["targetScriptId"].str();
      if (sel) shown = lbl;
      items.push_back({lbl, L"", sel});
      ids.push_back(sc["id"].str());
      ++i;
    }
    select(field(tx("이동할 스크립트 (그 스크립트의 시작 노드부터 진행)"), kInputH), items, shown,
           [this, ids](int k) { set("targetScriptId", Json::String(ids[static_cast<size_t>(k)]), true); });
  } else if (type == "start") {
    textField("title", tx("라벨 표시 이름"));
    textField("labelName", tx("라벨 ID (점프/호출 대상)"), true);
  } else if (type == "cameraEffect") {
    struct Fx {
      const char* key;
      const char* label;
    };
    static const Fx fx[] = {{"vpunch", "수직 화면 흔들림 (vpunch)"}, {"hpunch", "수평 화면 흔들림 (hpunch)"}, {"flash", "화면 플래시 (번쩍임)"},
                            {"zoomIn", "카메라 줌인"},               {"zoomReset", "카메라 원위치"}};
    std::string cur = d["effect"].str();
    std::vector<PopupItem> items;
    std::vector<std::string> vals;
    std::wstring shown;
    for (const auto& f : fx) {
      items.push_back({tx(f.label), L"", cur == f.key});
      vals.push_back(f.key);
      if (cur == f.key) shown = tx(f.label);
    }
    select(field(tx("화면 / 카메라 연출"), kInputH), items, shown, [this, vals](int k) { set("effect", Json::String(vals[static_cast<size_t>(k)]), true); });
    if (cur == "zoomIn" || cur == "zoomReset") {
      std::vector<std::wstring> labels;
      if (cur == "zoomIn") labels.push_back(tx("확대 배율"));
      labels.push_back(tx("지속 시간(초)"));
      auto cols = fieldRow(labels, kInputH);
      size_t c = 0;
      if (cur == "zoomIn") numberInput(key("zoom"), cols[c++], NumOr(d["zoom"], 1.2), [this](double v) { set("zoom", Json::Number(v)); });
      numberInput(key("duration"), cols[c], NumOr(d["duration"], 0.45), [this](double v) { set("duration", Json::Number(v)); });
    }
  } else if (type == "pause") {
    numberInput(key("seconds"), field(tx("대기 시간 (초)"), kInputH), NumOr(d["seconds"], 1), [this](double v) { set("seconds", Json::Number(v)); });
    checkbox(take(22), tx("클릭으로 건너뛰기 방지 (hard=True)"), Truthy(d["hard"]), [this](bool v) { set("hard", Json::Bool(v), true); });
    gap();
  } else if (type == "input") {
    textField("prompt", tx("입력 안내 문구"));
    textInput(key("variable"), field(tx("저장할 변수 이름"), kInputH), W(d["variable"].str()),
              [this](const std::wstring& s) { set("variable", Json::String(Narrow(s))); }, false, &vars_);
    auto cols = fieldRow({tx("기본값 (미입력 시)"), tx("최대 글자 수")}, kInputH);
    textInput(key("defaultValue"), cols[0], W(d["defaultValue"].str()), [this](const std::wstring& s) { set("defaultValue", Json::String(Narrow(s))); });
    numberInput(key("maxLength"), cols[1], NumOr(d["maxLength"], 14), [this](double v) { set("maxLength", Json::Number(v)); });
  } else if (type == "notify") {
    textField("message", tx("상단 알림 메시지 (renpy.notify)"));
  } else if (type == "video") {
    std::vector<PopupItem> items{{tx("-- 비디오 선택 --"), L"", d["videoId"].str().empty()}};
    std::vector<std::string> ids{""};
    std::wstring shown = tx("-- 비디오 선택 --");
    for (const Json& v : project["videos"].items()) {
      bool sel = !d["videoId"].str().empty() && v["id"].str() == d["videoId"].str();
      if (sel) shown = W(v["name"].str());
      items.push_back({W(v["name"].str()), L"", sel});
      ids.push_back(v["id"].str());
    }
    select(field(tx("재생할 비디오 컷신 (.webm)"), kInputH), items, shown, [this, ids](int k) { set("videoId", Json::String(ids[static_cast<size_t>(k)]), true); });
  } else if (type == "nvlMode") {
    RectF row = field(tx("NVL 창 동작"), 30);
    const Choice acts[] = {{"show", "보이기"}, {"hide", "숨기기"}, {"clear", "비우기"}};
    auto cells = split(row, 3, 6);
    for (int i = 0; i < 3; ++i) {
      std::string v = acts[i].value;
      button(cells[static_cast<size_t>(i)], tx(acts[i].label), Btn::Ghost, d["action"].str() == v, [this, v] { set("action", Json::String(v), true); });
    }
  } else if (type == "uiChange") {
    const Json& presets = project["uiPresets"];
    float total = 0;
    for (size_t i = 0; i < presets.size(); ++i) total += 60 + (i ? 6 : 0);
    RectF area = field(tx("전환할 GUI 이미지 프리셋"), total);
    float y = area.y;
    for (const Json& p : presets.items()) {
      RectF c{area.x, y, area.w, 60};
      std::string pid = p["id"].str();
      card(c, d["presetId"].str() == pid, [this, pid] { set("presetId", Json::String(pid), true); });
      gfx_->text(W(p["name"].str()), {c.x + 10, c.y + 9, c.w - 20, 20}, {13.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, theme::ink);
      gfx_->text(W(p["description"].str()), {c.x + 10, c.y + 31, c.w - 20, 18}, {12.5f}, theme::muted);
      y += 66;
    }
  } else if (type == "jump" || type == "call") {
    std::string cur = d["targetLabel"].str().empty() ? "start" : d["targetLabel"].str();
    std::vector<PopupItem> items;
    std::vector<std::string> vals;
    bool known = false;
    for (const Json& n : project["nodes"].items())
      if (n["type"].str() == "start" && n["data"]["labelName"].str() == cur) known = true;
    if (!d["targetLabel"].str().empty() && !known) {
      items.push_back({W(cur) + L" " + tx("(코드에 정의된 라벨)"), L"", true, true});
      vals.push_back(cur);
    }
    for (const Json& n : project["nodes"].items()) {
      if (n["type"].str() != "start") continue;
      const Json& ld = n["data"];
      std::string name = ld["labelName"].str();
      std::vector<std::wstring> extra;
      if (!ld["title"].str().empty() && ld["title"].str() != name) extra.push_back(W(ld["title"].str()));
      const Json* chapter = FindById(project["scripts"], n["scriptId"].str());
      if (chapter && !(*chapter)["fileName"].str().empty()) extra.push_back(W((*chapter)["fileName"].str()));
      std::wstring lbl = W(name);
      if (!extra.empty()) {
        lbl += L" (";
        for (size_t i = 0; i < extra.size(); ++i) lbl += (i ? L", " : L"") + extra[i];
        lbl += L")";
      }
      items.push_back({lbl, L"", name == cur, true});
      vals.push_back(name);
    }
    select(field(type == "call" ? tx("호출할 서브루틴 라벨 (끝나면 다음 노드로 복귀)") : tx("이동할 라벨"), kInputH), items, W(cur),
           [this, vals](int k) { set("targetLabel", Json::String(vals[static_cast<size_t>(k)]), true); }, true);
  } else if (type == "code") {
    textField("title", tx("노드 이름"));
    textArea(key("code"), field(tx("Ren'Py 코드 (노드 위치의 들여쓰기에 맞춰 그대로 삽입됩니다)"), 14 * 20.0f + 16), W(d["code"].str()),
             [this](const std::wstring& s) { set("code", Json::String(Narrow(s))); }, true, true, 13, 20);
  } else if (type == "plugin") {
    PluginNodeSpec spec;
    bool found = FindPluginNodeSpec(project, d["pluginId"].str(), d["pluginNodeId"].str(), spec, false);
    if (!found) {
      note(tx("이 노드를 정의한 플러그인을 찾을 수 없습니다. [변수 및 설정 → 로컬 플러그인]에서 플러그인이 등록·활성화되어 있는지 확인하세요."),
           theme::roseSoft, theme::rose);
      return;
    }
    std::wstring hdrNote = tx("플러그인: {0}", {W(spec.pluginName.empty() ? spec.pluginId : spec.pluginName)});
    if (!spec.desc.empty()) hdrNote += L" — " + W(spec.desc);
    note(hdrNote, theme::accentSoft, theme::accent);

    const Json* fieldsObj = d.find("fields");
    auto setFieldVal = [this](const std::string& fkey, Json val, bool newStep) {
      edit("pf:" + fkey, newStep, [fkey, val](Json& data) {
        Json* fo = data.find("fields");
        if (!fo || !fo->isObject()) fo = &data.set("fields", Json::Object());
        fo->set(fkey, val);
      });
    };
    for (const auto& f : spec.fields) {
      const Json* cur = (fieldsObj && fieldsObj->isObject()) ? fieldsObj->find(f.key) : nullptr;
      std::string fkey = f.key;
      if (f.type == "number") {
        double defN = strtod(f.defaultValue.c_str(), nullptr);
        double curN = (cur && cur->isNumber()) ? cur->asNumber() : (cur && cur->isString() ? strtod(cur->asString().c_str(), nullptr) : defN);
        numberInput(key("pf:" + fkey), field(W(f.label), kInputH), curN,
                    [setFieldVal, fkey](double v) { setFieldVal(fkey, Json::Number(v), false); });
      } else if (f.type == "bool") {
        bool curB = (cur && cur->type() == Json::Type::Bool) ? cur->asBool() : (f.defaultValue == "true" || f.defaultValue == "1");
        checkbox(take(24), W(f.label), curB, [setFieldVal, fkey](bool v) { setFieldVal(fkey, Json::Bool(v), true); });
        gap();
      } else if (f.type == "select" && !f.options.empty()) {
        std::string curS = (cur && cur->isString()) ? cur->asString() : f.defaultValue;
        std::vector<PopupItem> items;
        std::wstring shown = W(curS);
        for (const auto& opt : f.options) {
          bool sel = (opt == curS);
          items.push_back({W(opt), L"", sel});
          if (sel) shown = W(opt);
        }
        auto optsCopy = f.options;
        select(field(W(f.label), kInputH), items, shown, [setFieldVal, fkey, optsCopy](int idx) {
          if (idx >= 0 && idx < static_cast<int>(optsCopy.size())) setFieldVal(fkey, Json::String(optsCopy[static_cast<size_t>(idx)]), true);
        });
      } else {
        std::wstring curW = cur ? Show(*cur) : W(f.defaultValue);
        textInput(key("pf:" + fkey), field(W(f.label), kInputH), curW,
                  [setFieldVal, fkey](const std::wstring& s) { setFieldVal(fkey, Json::String(Narrow(s)), false); },
                  f.type == "code");
      }
    }
    auto emitted = FormatPluginNodeEmitLines(spec, d);
    std::wstring preview;
    for (size_t i = 0; i < emitted.size(); ++i) preview += (i ? L"\n" : L"") + W(emitted[i]);
    RectF box = field(tx("생성되는 Ren'Py 코드 미리보기"), std::max(44.0f, static_cast<float>(emitted.size()) * 18.0f + 16.0f));
    gfx_->fillRound(box, theme::radiusInner, theme::paper);
    gfx_->strokeRound({box.x + 0.5f, box.y + 0.5f, box.w - 1, box.h - 1}, theme::radiusInner, theme::rule);
    gfx_->textBlock(preview, {box.x + 10, box.y + 8, box.w - 20, box.h - 16}, {12.0f, DWRITE_FONT_WEIGHT_NORMAL, true}, theme::accent, 18.0f,
                    static_cast<int>(emitted.size()) + 1);
  } else if (type == "end") {
    textField("endingTitle", tx("엔딩 제목 / 메모"));
  }
}

// ---------------------------------------------------------------------------------------------------
// Input

bool Inspector::mouseDown(float x, float y) {
  if (!bounds_.contains(x, y)) return false;
  formMouseDown(x, y);
  return true;
}

bool Inspector::wheel(float x, float y, float delta) {
  if (!body_.contains(x, y)) return bounds_.contains(x, y);
  scroll_ = std::clamp(scroll_ - delta * 0.8f, 0.0f, std::max(0.0f, contentH_ - body_.h));
  return true;
}

// ---------------------------------------------------------------------------------------------------
// Dialogue tag suggestions (RichDialogueInput)

void Inspector::detectTags() {
  wchar_t trigger = L'@';
  int start = 0;
  std::wstring query;
  if (!editor_->active() || editor_->key() != tagFieldKey_ || !DetectTagTrigger(editor_->rawText(), editor_->caret(), trigger, start, query)) {
    tagOpen_ = false;
  } else {
    if (!tagOpen_ || trigger != tagTrigger_ || query != tagQuery_) tagActive_ = 0;
    tagOpen_ = true;
    tagTrigger_ = trigger;
    tagStart_ = start;
    tagQuery_ = query;
  }
  if (invalidate_) invalidate_();
}

void Inspector::openTagMenu(wchar_t trigger) {
  for (const Field& f : fields_)
    if (f.spec.key == tagFieldKey_) {
      TextEditor::Spec spec = f.spec;
      editor_->begin(spec);  // without a prior click the caret sits at the end
      int caret = editor_->caret();
      std::wstring before = editor_->rawText().substr(0, static_cast<size_t>(caret));
      bool spacer = !before.empty() && !iswspace(before.back());
      editor_->replace(caret, caret, std::wstring(spacer ? L" " : L"") + trigger);  // the change opens the list
      return;
    }
}

void Inspector::applyTag(size_t index) {
  auto items = TagSuggestions(tagTrigger_, vars_, tagQuery_);
  if (index >= items.size() || !editor_->active()) return;
  const TagSuggestion item = items[index];
  int caret = editor_->caret();
  int start = tagStart_;
  tagOpen_ = false;
  editor_->replace(start, caret, item.insertText);
  tagOpen_ = false;  // the change above may have looked for a trigger again
  editor_->setCaret(start + static_cast<int>(item.insertText.size()) + item.cursorOffset);
  if (invalidate_) invalidate_();
}

bool Inspector::tagKey(UINT vk) {
  if (!tagOpen_) return false;
  size_t n = TagSuggestions(tagTrigger_, vars_, tagQuery_).size();
  switch (vk) {
    case VK_DOWN: tagActive_ = n ? (tagActive_ + 1) % n : 0; break;
    case VK_UP: tagActive_ = n ? (tagActive_ + n - 1) % n : 0; break;
    case VK_RETURN:
    case VK_TAB:
      if (!n) return false;
      applyTag(tagActive_);
      return true;
    case VK_ESCAPE: tagOpen_ = false; break;
    default: return false;
  }
  if (invalidate_) invalidate_();
  return true;
}

void Inspector::paintOverlay(float viewW, float viewH) {
  if (tagOpen_ && (!editor_->active() || editor_->key() != tagFieldKey_)) tagOpen_ = false;
  tagRows_.clear();
  if (!tagOpen_) return;
  Gfx& g = *gfx_;
  auto items = TagSuggestions(tagTrigger_, vars_, tagQuery_);
  const float headH = 36, rowH = 54, listMax = 240;
  float w = std::max(330.0f, std::min(400.0f, tagAnchor_.w));
  float listH = items.empty() ? 52 : std::min(listMax, items.size() * rowH + 8);
  float h = headH + listH;
  float x = std::min(tagAnchor_.x, viewW - 370);
  float y = tagAnchor_.bottom() + 280 > viewH ? std::max(12.0f, tagAnchor_.y - 270) : tagAnchor_.bottom() + 6;
  tagFrame_ = {x, y, w, h};
  g.fillRound(tagFrame_, theme::radiusCard, theme::paper2);
  g.pushClip(tagFrame_);
  g.fillRect({x, y, w, headH}, theme::paper3);
  g.line(x, y + headH - 0.5f, x + w, y + headH - 0.5f, theme::rule);
  bool at = tagTrigger_ == L'@';
  DrawGlyph(g, at ? Glyph::Sparkles : Glyph::Braces, x + 20, y + headH / 2, 14, at ? theme::accent2 : theme::accent);
  g.text(at ? tx("텍스트 효과 목록 (@)") : tx("윈도우 및 진행 태그 (#)"), {x + 32, y, w - 44, headH}, {13.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, theme::ink);
  g.text(tx("방향키 이동, Enter 선택"), {x + 12, y, w - 24, headH}, {12.0f}, theme::muted, TextAlign::Trailing);
  RectF list{x, y + headH, w, listH};
  if (items.empty()) {
    g.text(tx("일치하는 태그가 없습니다."), list, {13.5f}, theme::muted, TextAlign::Center);
  } else {
    if (tagActive_ >= items.size()) tagActive_ = 0;
    // keep the active row in view
    float top = tagActive_ * rowH, visible = listH - 8;
    if (top < tagScroll_) tagScroll_ = top;
    if (top + rowH > tagScroll_ + visible) tagScroll_ = top + rowH - visible;
    tagScroll_ = std::clamp(tagScroll_, 0.0f, std::max(0.0f, items.size() * rowH - visible));
    g.pushClip(list);
    for (size_t i = 0; i < items.size(); ++i) {
      RectF r{x, list.y + 4 + i * rowH - tagScroll_, w, rowH};
      if (r.bottom() < list.y || r.y > list.bottom()) continue;
      tagRows_.push_back({r, i});
      bool on = i == tagActive_;
      if (on) g.fillRect(r, theme::accentSoft);
      const TagSuggestion& it = items[i];
      TextStyle mono{12.0f, DWRITE_FONT_WEIGHT_NORMAL, true};
      float cw = std::min(g.measure(it.insertText, mono) + 12, w * 0.5f);
      RectF chip{r.right() - 12 - cw, r.y + 8, cw, 20};
      g.fillRound(chip, 4, theme::paper);
      g.text(it.insertText, {chip.x + 6, chip.y, chip.w - 12, chip.h}, mono, theme::muted);
      g.text(it.label, {r.x + 12, r.y + 8, chip.x - r.x - 20, 20}, {13.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, on ? theme::ink : theme::ink2);
      g.text(it.description, {r.x + 12, r.y + 30, w - 24, 18}, {12.5f}, theme::muted);
    }
    g.popClip();
  }
  g.popClip();
  g.strokeRound({tagFrame_.x + 0.5f, tagFrame_.y + 0.5f, tagFrame_.w - 1, tagFrame_.h - 1}, theme::radiusCard, theme::ruleStrong);
}

bool Inspector::overlayContains(float x, float y) const { return tagOpen_ && tagFrame_.contains(x, y); }

void Inspector::overlayMouseMove(float x, float y) {
  for (const auto& r : tagRows_)
    if (r.first.contains(x, y) && tagActive_ != r.second) {
      tagActive_ = r.second;  // onMouseEnter
      if (invalidate_) invalidate_();
    }
}

void Inspector::overlayClick(float x, float y) {
  for (const auto& r : tagRows_)
    if (r.first.contains(x, y)) {
      applyTag(r.second);
      return;
    }
}

bool Inspector::overlayWheel(float x, float y, float delta) {
  if (!overlayContains(x, y)) return false;
  size_t n = TagSuggestions(tagTrigger_, vars_, tagQuery_).size();
  if (n) tagActive_ = delta < 0 ? std::min(n - 1, tagActive_ + 1) : (tagActive_ ? tagActive_ - 1 : 0);
  if (invalidate_) invalidate_();
  return true;
}

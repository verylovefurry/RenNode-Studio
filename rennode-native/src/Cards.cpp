#include "Cards.h"

#include <algorithm>

#include "App.h"
#include "Icons.h"
#include "Js.h"
#include "PluginManifest.h"
#include "Theme.h"
#include "Utf.h"

namespace {
constexpr uint32_t kSky = 0xFF76BFE4, kSkySoft = 0x2476BFE4;
constexpr float kHeaderH = 37, kPadX = 12, kPadY = 10, kMinW = 238, kMaxW = 280;

struct Tone {
  uint32_t bg, fg;
};
Tone ToneOf(const char* t) {
  std::string s = t;
  if (s == "accent") return {theme::accentSoft, theme::accent};
  if (s == "apricot") return {theme::accent2Soft, theme::accent2};
  if (s == "sky") return {kSkySoft, kSky};
  if (s == "rose") return {theme::roseSoft, theme::rose};
  return {theme::paper3, theme::ink2};
}

enum class RowKind { Text, KV, Option, Branch, Op, Code, Thumb, Gap };
struct Row {
  RowKind kind = RowKind::Text;
  std::wstring a, b;  // main text / secondary text
  TextStyle st{11.0f};
  uint32_t color = theme::ink2, color2 = theme::muted, fill = 0;
  int maxLines = 1;
  float lineH = 16, h = 16, thumbW = 0, thumbH = 0;
  bool flag = false;  // option: has condition
  std::string handle;
  Glyph glyph = Glyph::File;
  bool hasGlyph = false;
  std::string image;  // thumbnail picture (project-relative path)
  bool cover = false, flip = false;
};

std::function<ID2D1Bitmap*(const std::string&)> g_imageSource;

struct Spec {
  const char* tone = "accent";
  Glyph glyph = Glyph::Play;
  std::wstring badge, title;
  bool hasTarget = true, hasDefaultSource = true;
  std::vector<Row> rows;
  float width = kMinW;
};

std::wstring W(const std::string& s) { return Widen(s); }
std::wstring T(std::string_view ko) { return tx(ko); }
std::wstring T(std::string_view ko, std::initializer_list<std::wstring> args) { return tx(ko, std::vector<std::wstring>(args)); }

const Json* FindIn(JV arr, JV id) {
  for (size_t i = 0; i < arr.length(); ++i)
    if (arr[i]["id"].strictEq(id)) return arr[i].json();
  return nullptr;
}

std::wstring PositionLabel(const std::string& key) {
  static const std::pair<const char*, const char*> labels[] = {{"left1", "좌측 1 (끝)"}, {"left2", "좌측 2 (중간)"}, {"left3", "좌측 3 (안쪽)"}, {"center", "중앙"},
                                                              {"right1", "우측 1 (안쪽)"}, {"right2", "우측 2 (중간)"}, {"right3", "우측 3 (끝)"}};
  for (const auto& l : labels)
    if (key == l.first) return T(l.second);
  return L"";
}
std::wstring AnimLabel(const std::string& k) {
  static const std::pair<const char*, const char*> m[] = {{"jump", "점프"}, {"shake", "흔들기 (화남/충격)"}, {"nod", "끄덕임"}, {"bounce", "바운스 (신남)"},
                                                         {"startle", "깜짝 놀람"}, {"sway", "좌우 흔들림"}, {"flash", "깜빡임 (피격/강조)"}};
  for (const auto& l : m)
    if (k == l.first) return T(l.second);
  return W(k);
}
std::wstring BgTransitionLabel(const std::string& k) {
  static const std::pair<const char*, const char*> m[] = {{"none", "즉시 전환"}, {"dissolve", "디졸브"}, {"fadein", "페이드인"}, {"fadeout", "페이드아웃 후 전환"},
                                                         {"mosaic", "모자이크 (픽셀화)"}, {"blur", "블러 (흐림)"}, {"wipeleft", "좌측 와이프"}, {"wiperight", "우측 와이프"},
                                                         {"blinds", "블라인드"}};
  for (const auto& l : m)
    if (k == l.first) return T(l.second);
  return W(k);
}
std::pair<std::wstring, std::wstring> CameraLabel(const std::string& k) {
  static const struct {
    const char *k, *label, *desc;
  } m[] = {{"vpunch", "수직 화면 흔들림 (vpunch)", "충격·낙하 연출용 위아래 진동"},
           {"hpunch", "수평 화면 흔들림 (hpunch)", "타격·지진 연출용 좌우 진동"},
           {"flash", "화면 플래시 (번쩍임)", "순간적으로 하얗게 번쩍이는 섬광"},
           {"zoomIn", "카메라 줌인", "화면 전체를 부드럽게 확대"},
           {"zoomReset", "카메라 원위치", "확대·이동된 카메라를 기본으로 복구"}};
  for (const auto& l : m)
    if (k == l.k) return {T(l.label), T(l.desc)};
  return {W(k), L""};
}

// Ren'Py string-literal bodies (imported text) shown readably: \n → line break, \" → ".
std::string RenpyTextForDisplay(const std::string& s) {
  std::string out;
  for (size_t i = 0; i < s.size(); ++i) {
    if (s[i] == '\\' && i + 1 < s.size()) {
      char n = s[i + 1];
      if (n == 'n') out += '\n';
      else out += n;
      ++i;
    } else {
      out += s[i];
    }
  }
  return out;
}

Row TextRow(std::wstring text, uint32_t color, float size = 11.0f, DWRITE_FONT_WEIGHT w = DWRITE_FONT_WEIGHT_NORMAL, bool mono = false) {
  Row r;
  r.a = std::move(text);
  r.color = color;
  r.st = {size, w, mono};
  return r;
}

Spec BuildSpec(const Json& node, const Json& projectJson) {
  JV n(node), d = n["data"], project(projectJson);
  std::string type = n["type"].str();
  Spec s;
  auto simple = [&](const char* tone, Glyph g, std::wstring badge, std::wstring title, Row body) {
    s.tone = tone;
    s.glyph = g;
    s.badge = std::move(badge);
    s.title = std::move(title);
    s.rows.push_back(std::move(body));
  };
  if (type == "start") {
    bool entry = d["isEntry"].truthy();
    s.tone = "accent";
    s.glyph = entry ? Glyph::Lock : Glyph::Play;
    s.badge = entry ? T("게임 시작") : T("라벨");
    s.title = entry ? T("게임 시작") : W(Or(d["title"], d["labelName"], ""));
    s.hasTarget = !entry;
    Row r;
    r.kind = RowKind::KV;
    r.a = T("라벨 ID");
    r.b = W(Or(d["labelName"], "start"));
    r.color2 = theme::accent;
    s.rows.push_back(r);
  } else if (type == "dialogue") {
    JV speaker(FindIn(project["characters"], d["speakerId"]));
    s.tone = "neutral";
    s.glyph = Glyph::Message;
    s.badge = d["nvl"].truthy() ? T("NVL 텍스트") : T("텍스트");
    s.title = !speaker.undef() ? W(speaker["displayName"].str()) : T("내레이션");
    uint32_t nameColor = theme::muted;
    if (!speaker.undef() && speaker["nameColor"].truthy()) {
      std::string hex = speaker["nameColor"].str();
      unsigned r = 0, g2 = 0, b2 = 0;
      if (hex.size() >= 7 && hex[0] == '#' && sscanf_s(hex.c_str() + 1, "%02x%02x%02x", &r, &g2, &b2) == 3)
        nameColor = 0xFF000000u | (r << 16) | (g2 << 8) | b2;
    }
    Row name = TextRow(s.title, nameColor, 11.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD);
    name.h = 20;  // mb-1
    s.rows.push_back(name);
    std::string text = Trim(d["rawText"].truthy() ? RenpyTextForDisplay(d["text"].str()) : d["text"].str());
    Row body = text.empty() ? TextRow(T("대사를 입력하세요..."), theme::faint, 12.0f) : TextRow(W(text), theme::ink, 12.0f);
    body.maxLines = 3;
    body.lineH = 16.5f;
    s.rows.push_back(body);
  } else if (type == "choice") {
    s.tone = "apricot";
    s.glyph = Glyph::Fork;
    s.badge = T("선택지");
    JV opts = d["options"];
    s.title = T("선택지 {0}개", {std::to_wstring(opts.length())});
    s.hasDefaultSource = false;
    if (d["promptText"].truthy()) {
      Row pr = TextRow(W(d["rawText"].truthy() ? RenpyTextForDisplay(d["promptText"].str()) : d["promptText"].str()), theme::muted);
      pr.maxLines = 2;
      pr.h = -1;  // measured; plus mb-2
      s.rows.push_back(pr);
    }
    for (size_t i = 0; i < opts.length(); ++i) {
      JV o = opts[i];
      Row r;
      r.kind = RowKind::Option;
      r.a = std::to_wstring(i + 1) + L". " + W(d["rawText"].truthy() ? RenpyTextForDisplay(o["text"].str()) : o["text"].str());
      r.flag = o["hasCondition"].truthy();
      r.handle = "opt-" + o["id"].str();
      r.h = 30;
      s.rows.push_back(r);
    }
  } else if (type == "event") {
    s.tone = "apricot";
    s.glyph = Glyph::Zap;
    s.badge = T("이벤트");
    s.title = d["title"].truthy() ? W(d["title"].str()) : T("이벤트 변수");
    JV ops = d["operations"];
    for (size_t i = 0; i < ops.length(); ++i) {
      Row r;
      r.kind = RowKind::Op;
      r.a = (ops[i]["persistent"].truthy() ? T("영구:") : L"") + W(ops[i]["variable"].str());
      r.b = W(ops[i]["operator"].str()) + L" " + W(ops[i]["value"].str());
      r.h = 24;
      s.rows.push_back(r);
    }
    if (!ops.length()) {
      Row g;
      g.kind = RowKind::Gap;
      g.h = 0;
      s.rows.push_back(g);
    }
  } else if (type == "if") {
    JV c = d["condition"];
    s.tone = "apricot";
    s.glyph = Glyph::Branch;
    s.badge = T("IF 조건");
    s.title = d["title"].truthy() ? W(d["title"].str()) : T("조건 분기");
    s.hasDefaultSource = false;
    Row cond;
    cond.kind = RowKind::Code;
    cond.flag = true;  // centred condition box
    if (c["expression"].truthy()) cond.a = W(c["expression"].str());
    else cond.a = (c["persistent"].truthy() ? T("영구:") : L"") + (c["variable"].truthy() ? W(c["variable"].str()) : T("변수")) + L" " + W(Or(c["operator"], "==")) + L" " + (c["value"].nullish() ? L"true" : W(c["value"].str()));
    cond.h = 38;  // box 30 + mb-2
    s.rows.push_back(cond);
    Row t;
    t.kind = RowKind::Branch;
    t.a = T("참 (True)");
    t.fill = theme::accentSoft;
    t.color = theme::accent;
    t.handle = "true";
    t.h = 24;
    s.rows.push_back(t);
    Row f = t;
    f.a = T("거짓 (False)");
    f.fill = theme::roseSoft;
    f.color = theme::rose;
    f.handle = "false";
    s.rows.push_back(f);
  } else if (type == "bgm") {
    JV audio(FindIn(project["audio"], d["audioId"]));
    std::wstring mode = d["action"].is("play") ? T("BGM 시작") : d["action"].is("swap") ? T("BGM 교체") : T("BGM 중단");
    std::wstring body = d["action"].is("stop") ? T("페이드아웃 {0}초", {W(d["fadeOut"].str())}) : !audio.undef() && audio["name"].truthy() ? W(audio["name"].str()) : T("오디오 미선택");
    simple("sky", Glyph::Music, L"BGM", mode, TextRow(body, theme::ink2, 11.5f));
  } else if (type == "sfx") {
    JV audio(FindIn(project["audio"], d["audioId"]));
    simple("sky", Glyph::Volume, T("효과음"), T("효과음 재생"), TextRow(!audio.undef() && audio["name"].truthy() ? W(audio["name"].str()) : T("효과음 미선택"), theme::ink2, 11.5f));
    Row sub = TextRow(T("BGM 유지 재생"), theme::muted, 10.5f);
    sub.h = 16;
    s.rows.push_back(sub);
  } else if (type == "voice") {
    JV audio(FindIn(project["audio"], d["audioId"]));
    bool stop = d["action"].is("stop");
    simple("sky", Glyph::Mic, T("보이스"), stop ? T("보이스 중단") : T("캐릭터 보이스"),
           TextRow(stop ? T("음성 정지") : !audio.undef() && audio["name"].truthy() ? W(audio["name"].str()) : T("보이스 미선택"), theme::ink2, 11.5f));
  } else if (type == "character") {
    JV ch(FindIn(project["characters"], d["characterId"]));
    bool hide = d["action"].is("hide");
    s.tone = "rose";
    s.glyph = Glyph::User;
    s.badge = hide ? T("캐릭터 퇴장") : T("캐릭터");
    s.title = !ch.undef() && ch["displayName"].truthy() ? W(ch["displayName"].str()) : T("캐릭터 미선택");
    if (hide) {
      s.rows.push_back(TextRow(T("화면에서 퇴장 (") + W(d["transition"].str()) + L")", theme::muted));
    } else {
      JV sp(FindIn(ch["sprites"], d["spriteId"]));
      if (sp.undef()) sp = ch["sprites"][0];
      std::wstring pos = d["placement"].is("keep") ? T("현재 위치 유지")
                         : d["placement"].is("raw") ? L"at " + W(Or(d["rawAt"], ""))
                         : d["positionPreset"].is("custom") ? L"X " + W(ToFixed(d["xalign"].num(), 2)) + L" / Y " + W(ToFixed(d["yalign"].num(), 2))
                                                             : PositionLabel(d["positionPreset"].str());
      if (pos.empty()) pos = T("중앙");
      Row r;
      r.kind = RowKind::Thumb;
      r.thumbW = 44;
      r.thumbH = 56;
      r.fill = theme::paper;
      r.glyph = Glyph::User;
      r.hasGlyph = true;
      if (!sp.undef() && sp["filePath"].truthy()) {
        r.image = sp["filePath"].str();
        r.flip = d["flipX"].truthy();
      }
      r.a = !sp.undef() ? W(sp["outfit"].str() + " / " + sp["expression"].str()) : T("스프라이트 없음");
      r.b = pos + L" " + (d["flipX"].truthy() ? T("(반전)") : L"");
      r.h = 56;
      s.rows.push_back(r);
    }
  } else if (type == "characterAnim") {
    JV ch(FindIn(project["characters"], d["characterId"]));
    s.tone = "rose";
    s.glyph = Glyph::Sparkles;
    s.badge = T("애니메이션");
    s.title = (!ch.undef() && ch["displayName"].truthy() ? W(ch["displayName"].str()) : T("캐릭터")) + L" " + AnimLabel(d["animation"].str());
    Row r;
    r.kind = RowKind::KV;
    r.a = T("반복 횟수");
    r.b = W(d["repeatCount"].str()) + T("회");
    r.color2 = theme::rose;
    s.rows.push_back(r);
  } else if (type == "characterMove") {
    JV ch(FindIn(project["characters"], d["characterId"]));
    std::wstring pos = d["positionPreset"].is("custom") ? L"X " + W(ToFixed(d["xalign"].num(), 2)) : PositionLabel(d["positionPreset"].str());
    simple("sky", Glyph::MoveH, T("캐릭터 이동"), T("{0} 이동", {!ch.undef() && ch["displayName"].truthy() ? W(ch["displayName"].str()) : T("캐릭터")}),
           TextRow(T("목표:") + L" " + pos + L" (" + W(d["duration"].str()) + T("초)"), theme::ink2));
  } else if (type == "bg") {
    JV bg(FindIn(project["backgrounds"], d["bgId"]));
    s.tone = "sky";
    s.glyph = Glyph::Image;
    s.badge = T("배경 BG");
    s.title = !bg.undef() && bg["name"].truthy() ? W(bg["name"].str()) : T("단색 배경");
    Row r;
    r.kind = RowKind::Thumb;
    r.thumbW = 64;
    r.thumbH = 40;
    r.fill = theme::stage;
    if (bg.undef() && d["fallbackColor"].truthy()) {
      std::string hex = d["fallbackColor"].str();
      unsigned rr = 0, gg = 0, bb = 0;
      if (hex.size() == 7 && hex[0] == '#' && sscanf_s(hex.c_str() + 1, "%02x%02x%02x", &rr, &gg, &bb) == 3) {
        r.fill = 0xFF000000u | (rr << 16) | (gg << 8) | bb;
      } else if (hex.size() == 4 && hex[0] == '#' && sscanf_s(hex.c_str() + 1, "%01x%01x%01x", &rr, &gg, &bb) == 3) {
        r.fill = 0xFF000000u | ((rr * 17) << 16) | ((gg * 17) << 8) | (bb * 17);
      }
    }
    if (!bg.undef()) {
      r.glyph = Glyph::Image;
      r.hasGlyph = true;
      r.image = bg["filePath"].str();
      r.cover = true;
    }
    r.a = BgTransitionLabel(d["transition"].str());
    r.b = W(d["duration"].str()) + T("초");
    r.color = theme::ink;
    r.h = 40;
    s.rows.push_back(r);
  } else if (type == "cameraEffect") {
    auto info = CameraLabel(d["effect"].str());
    simple("rose", Glyph::Camera, T("화면 연출"), info.first,
           TextRow(d["effect"].is("zoomIn") ? T("확대 {0}x ({1}초)", {W(d["zoom"].str()), W(d["duration"].str())}) : info.second, theme::muted));
  } else if (type == "pause") {
    simple("neutral", Glyph::Clock, T("대기"), T("{0}초 대기", {W(d["seconds"].str())}), TextRow(d["hard"].truthy() ? T("클릭 스킵 불가 (강제 대기)") : T("클릭 시 스킵 가능"), theme::muted));
  } else if (type == "input") {
    simple("apricot", Glyph::Cursor, T("텍스트 입력"), d["variable"].truthy() ? W(d["variable"].str()) : T("입력 변수"), TextRow(d["prompt"].truthy() ? W(d["prompt"].str()) : T("안내 문구"), theme::ink2));
  } else if (type == "notify") {
    simple("accent", Glyph::Bell, T("알림"), T("상단 알림 팝업"), TextRow(d["message"].truthy() ? W(d["message"].str()) : T("알림 내용"), theme::ink2));
  } else if (type == "video") {
    JV vid(FindIn(project["videos"], d["videoId"]));
    simple("sky", Glyph::Film, T("비디오"), T("영상 컷신 재생"), TextRow(!vid.undef() && vid["name"].truthy() ? W(vid["name"].str()) : T("비디오 에셋 미선택"), theme::ink2));
  } else if (type == "nvlMode") {
    std::wstring t = d["action"].is("show") ? T("NVL 창 보이기") : d["action"].is("hide") ? T("NVL 창 숨기기") : d["action"].is("clear") ? T("NVL 대사 비우기") : L"NVL";
    simple("neutral", Glyph::Book, T("NVL 제어"), t, TextRow(T("소설형 전체 화면 텍스트 제어"), theme::muted));
  } else if (type == "uiChange") {
    JV preset(FindIn(project["uiPresets"], d["presetId"]));
    simple("accent", Glyph::Layout, T("UI 변경"), T("GUI 프리셋 전환"),
           TextRow(!preset.undef() && preset["name"].truthy() ? W(preset["name"].str()) : W(d["presetId"].str()), theme::accent, 11.5f, DWRITE_FONT_WEIGHT_MEDIUM));
  } else if (type == "jump" || type == "call") {
    bool jump = type == "jump";
    simple("accent", jump ? Glyph::CornerUpRight : Glyph::CornerDownRight, jump ? T("점프") : T("서브루틴"), jump ? T("라벨로 이동") : T("라벨 호출 후 복귀"),
           TextRow((jump ? L"jump " : L"call ") + W(Or(d["targetLabel"], "start")), theme::accent, 11.5f, DWRITE_FONT_WEIGHT_NORMAL, true));
    s.hasDefaultSource = !jump;
  } else if (type == "scriptStart") {
    simple("accent", Glyph::Lock, T("스크립트 시작"), d["title"].truthy() ? W(d["title"].str()) : T("스크립트 시작"), TextRow(T("스크립트 전환 노드가 이 지점부터 진행합니다."), theme::muted));
    s.hasTarget = false;
  } else if (type == "scriptSwitch") {
    JV target(FindIn(project["scripts"], d["targetScriptId"]));
    Row r = TextRow(!target.undef() ? W(target["title"].str() + " (" + target["fileName"].str() + ")") : T("대상 스크립트 없음"), !target.undef() ? theme::accent : theme::rose, 11.5f);
    r.glyph = Glyph::File;
    r.hasGlyph = true;
    simple("accent", Glyph::Shuffle, T("스크립트 전환"), T("스크립트 전환"), r);
    s.hasDefaultSource = false;
  } else if (type == "code") {
    s.tone = "neutral";
    s.glyph = Glyph::Braces;
    s.badge = T("코드");
    s.title = d["title"].truthy() ? W(d["title"].str()) : T("Ren'Py 코드");
    std::string code = d["code"].str();
    std::vector<std::string> lines;
    size_t st = 0;
    while (true) {
      size_t nl = code.find('\n', st);
      lines.push_back(code.substr(st, nl == std::string::npos ? std::string::npos : nl - st));
      if (nl == std::string::npos) break;
      st = nl + 1;
    }
    std::wstring preview;
    for (size_t i = 0; i < lines.size() && i < 4; ++i) preview += (i ? L"\n" : L"") + W(lines[i]);
    if (lines.size() > 4) preview += T("\n… (+{0}줄)", {std::to_wstring(lines.size() - 4)});
    Row r;
    r.kind = RowKind::Code;
    r.a = preview;
    int count = std::min<int>(static_cast<int>(lines.size()), 4) + (lines.size() > 4 ? 1 : 0);
    r.h = std::min(74.0f, 12 + count * 14.4f);
    s.rows.push_back(r);
  } else if (type == "plugin") {
    PluginNodeSpec spec;
    bool found = FindPluginNodeSpec(projectJson, d["pluginId"].str(), d["pluginNodeId"].str(), spec, false);
    std::string toneStr = found ? spec.tone : d["tone"].str();
    s.tone = (toneStr == "apricot") ? "apricot" : (toneStr == "sky") ? "sky" : (toneStr == "rose") ? "rose" : (toneStr == "neutral") ? "neutral" : "accent";
    s.glyph = Glyph::Puzzle;
    std::string pName = found && !spec.pluginName.empty() ? spec.pluginName : d["pluginName"].str();
    s.badge = pName.empty() ? T("플러그인") : W(pName);
    s.title = found ? W(spec.label) : (d["label"].truthy() ? W(d["label"].str()) : T("플러그인 노드"));
    if (found && !spec.fields.empty()) {
      const Json* fields = d.json() ? d.json()->find("fields") : nullptr;
      for (size_t i = 0; i < spec.fields.size() && i < 4; ++i) {
        const auto& f = spec.fields[i];
        std::wstring valStr = W(f.defaultValue);
        if (fields && fields->isObject()) {
          if (const Json* fv = fields->find(f.key)) {
            if (fv->isString()) valStr = W(fv->asString());
            else if (fv->isNumber()) valStr = W(FormatJsNumber(fv->asNumber()));
            else if (fv->type() == Json::Type::Bool) valStr = fv->asBool() ? L"true" : L"false";
          }
        }
        Row r;
        r.kind = RowKind::KV;
        r.a = W(f.label);
        r.b = valStr.empty() ? L"-" : valStr;
        r.color2 = theme::accent;
        s.rows.push_back(r);
      }
    } else if (found && d.json()) {
      auto emitted = FormatPluginNodeEmitLines(spec, *d.json());
      Row r;
      r.kind = RowKind::Code;
      r.a = emitted.empty() ? L"pass" : W(emitted[0]);
      r.h = 28.0f;
      s.rows.push_back(r);
    } else {
      s.rows.push_back(TextRow(T("플러그인 정의를 찾을 수 없습니다"), theme::rose, 11.0f));
    }
  } else if (type == "end") {
    simple("rose", Glyph::Flag, T("종료"), T("시나리오 종료"), TextRow(d["endingTitle"].truthy() ? W(d["endingTitle"].str()) : L"return", theme::ink2, 11.5f));
    s.hasDefaultSource = false;
  } else {
    simple("neutral", Glyph::Braces, W(type), W(type), TextRow(L"", theme::muted));
  }
  return s;
}

struct MemoColors {
  uint32_t bg, border, header, accent;
};
bool ParseCardHexRgb(const std::string& hex, uint32_t& outRgb) {
  if (hex.size() < 7 || hex[0] != '#') return false;
  unsigned r = 0, g = 0, b = 0;
  if (sscanf_s(hex.c_str() + 1, "%02x%02x%02x", &r, &g, &b) != 3) return false;
  outRgb = (r << 16) | (g << 8) | b;
  return true;
}
uint32_t BlendArgb(uint32_t base, uint32_t tint, float t) {
  auto ch = [](uint32_t c, int sh) { return static_cast<float>((c >> sh) & 0xFFu); };
  uint32_t r = static_cast<uint32_t>(std::clamp(ch(base, 16) * (1.0f - t) + ch(tint, 16) * t, 0.0f, 255.0f));
  uint32_t g = static_cast<uint32_t>(std::clamp(ch(base, 8) * (1.0f - t) + ch(tint, 8) * t, 0.0f, 255.0f));
  uint32_t b = static_cast<uint32_t>(std::clamp(ch(base, 0) * (1.0f - t) + ch(tint, 0) * t, 0.0f, 255.0f));
  return 0xFF000000u | (r << 16) | (g << 8) | b;
}
MemoColors MemoColorsOf(const std::string& c) {
  if (c == "sage") return {0xFF0B1F16, 0xFF3D765C, 0xFF0E2A1E, theme::accent};
  if (c == "sky") return {0xFF071D28, 0xFF387795, 0xFF092836, kSky};
  if (c == "rose") return {0xFF2D1516, 0xFFA15558, 0xFF3B1C1D, theme::rose};
  return {0xFF2B1B0A, 0xFF986530, 0xFF39240C, theme::accent2};
}

std::wstring MemoText(JV d) { return d["content"].truthy() ? W(d["content"].str()) : T("메모 내용을 입력하세요..."); }
}  // namespace

bool IsLockedNode(const Json& node) {
  JV n(node);
  return n["type"].is("scriptStart") || (n["type"].is("start") && n["data"]["isEntry"].truthy());
}

CardLayout LayoutCard(Gfx& g, const Json& node, const Json& project) {
  CardLayout L;
  JV n(node);
  if (n["type"].is("memo")) {
    std::wstring text = MemoText(n["data"]);
    float textW = g.measure(text, {11.5f}) + 2 * kPadX + 2;
    L.w = std::clamp(textW, 240.0f, 300.0f);
    int lines = std::max(1, g.countLines(text, L.w - 2 * kPadX - 2, {11.5f}, 18.7f));
    L.h = 35 + kPadY * 2 + lines * 18.7f;
    L.hasTarget = false;
    return L;
  }
  Spec s = BuildSpec(node, project);
  float w = kMinW;
  if (n["type"].is("dialogue") && !s.rows.empty()) {
    // max-w-[280px]: long lines widen the card until it wraps
    std::wstring body = s.rows.back().a;
    float longest = 0;
    size_t st = 0;
    while (st <= body.size()) {
      size_t nl = body.find(L'\n', st);
      longest = std::max(longest, g.measure(body.substr(st, nl == std::wstring::npos ? std::wstring::npos : nl - st), s.rows.back().st));
      if (nl == std::wstring::npos) break;
      st = nl + 1;
    }
    w = std::clamp(longest + 2 * kPadX + 2, kMinW, kMaxW);
  }
  L.w = w;
  L.hasTarget = s.hasTarget;
  float y = kHeaderH + kPadY;
  const float innerW = w - 2 * kPadX - 2;
  for (size_t i = 0; i < s.rows.size(); ++i) {
    Row& r = s.rows[i];
    if (r.maxLines > 1) {
      int lines = std::clamp(g.countLines(r.a, innerW, r.st, r.lineH), 1, r.maxLines);
      r.h = lines * r.lineH + (n["type"].is("choice") ? 8 : 0);
    }
    if (r.kind == RowKind::Option || r.kind == RowKind::Branch) {
      L.outputs.push_back({r.handle, y + r.h / 2, r.kind == RowKind::Option ? theme::accent2 : r.color});
    }
    y += r.h;
    bool nextIsList = i + 1 < s.rows.size() && s.rows[i + 1].kind == r.kind;
    if (nextIsList && (r.kind == RowKind::Option || r.kind == RowKind::Branch)) y += 6;
    if (nextIsList && r.kind == RowKind::Op) y += 4;
  }
  L.h = y + kPadY;
  if (s.hasDefaultSource) L.outputs.push_back({"", L.h / 2, theme::accent});
  return L;
}

void DrawCard(Gfx& g, const Json& node, const Json& project, const CardLayout& L, float x, float y, bool selected) {
  JV n(node), d = n["data"];
  RectF card{x, y, L.w, L.h};
  uint32_t customRgb = 0;
  bool hasCustomColor = ParseCardHexRgb(n["customColor"].str(), customRgb);
  if (n["type"].is("memo")) {
    MemoColors mc = MemoColorsOf(d["color"].str());
    if (hasCustomColor) {
      uint32_t cFull = 0xFF000000u | customRgb;
      mc = {BlendArgb(0xFF0D1016, cFull, 0.16f), BlendArgb(0xFF2A2E36, cFull, 0.65f), BlendArgb(0xFF101319, cFull, 0.28f), cFull};
    }
    if (selected) g.fillRound({x - 2, y - 2, L.w + 4, L.h + 4}, 14, hasCustomColor ? (0x33000000u | customRgb) : theme::accent2Soft);
    g.fillRound(card, theme::radiusCard, mc.bg);
    g.pushClip({x, y, L.w, 35});
    g.fillRound(card, theme::radiusCard, mc.header);
    g.popClip();
    g.line(x, y + 35, x + L.w, y + 35, mc.border, 1);
    g.strokeRound(card, theme::radiusCard, selected ? theme::ink : mc.border, 1, true);
    DrawGlyph(g, Glyph::Note, x + kPadX + 7, y + 17.5f, 14, mc.accent);
    g.text(d["title"].truthy() ? W(d["title"].str()) : T("메모"), {x + kPadX + 20, y + 8, L.w - 90, 20}, {12.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, theme::ink);
    g.text(T("메모"), {x + L.w - kPadX - 60, y + 8, 60, 20}, {10.0f, DWRITE_FONT_WEIGHT_MEDIUM}, mc.accent, TextAlign::Trailing);
    g.textBlock(MemoText(d), {x + kPadX, y + 35 + kPadY, L.w - 2 * kPadX, L.h - 35 - 2 * kPadY}, {11.5f}, theme::ink2, 18.7f, 200);
    return;
  }

  Spec s = BuildSpec(node, project);
  Tone tone = ToneOf(s.tone);
  uint32_t bodyFill = theme::paper2;
  uint32_t headFill = theme::paper3;
  uint32_t borderCol = selected ? theme::accent : theme::rule;
  uint32_t dividerCol = theme::rule;
  if (hasCustomColor) {
    uint32_t cFull = 0xFF000000u | customRgb;
    tone.fg = cFull;
    tone.bg = 0x28000000u | customRgb;
    bodyFill = BlendArgb(theme::paper2, cFull, 0.10f);
    headFill = BlendArgb(theme::paper3, cFull, 0.24f);
    dividerCol = BlendArgb(theme::rule, cFull, 0.45f);
    borderCol = selected ? theme::ink : BlendArgb(theme::rule, cFull, 0.65f);
  }
  if (selected) g.fillRound({x - 2, y - 2, L.w + 4, L.h + 4}, 14, hasCustomColor ? (0x30000000u | customRgb) : theme::accentSoft);
  g.fillRound(card, theme::radiusCard, bodyFill);
  // header
  g.pushClip({x, y, L.w, kHeaderH});
  g.fillRound(card, theme::radiusCard, headFill);
  if (hasCustomColor) g.fillRect({x, y, L.w, 3.0f}, 0xFF000000u | customRgb);
  g.popClip();
  g.line(x, y + kHeaderH - 0.5f, x + L.w, y + kHeaderH - 0.5f, dividerCol, 1);
  g.strokeRound(card, theme::radiusCard, borderCol, selected ? 1.5f : 1.0f);

  RectF icon{x + kPadX, y + 8.5f, 20, 20};
  g.fillRound(icon, 6, tone.bg);
  DrawGlyph(g, s.glyph, icon.x + 10, icon.y + 10, 12, tone.fg);
  float badgeW = g.measure(s.badge, {10.5f, DWRITE_FONT_WEIGHT_MEDIUM}) + 12;
  RectF badge{x + L.w - kPadX - badgeW, y + 10, badgeW, 17};
  g.fillRound(badge, 4, theme::paper);
  g.text(s.badge, badge, {10.5f, DWRITE_FONT_WEIGHT_MEDIUM}, theme::muted, TextAlign::Center);
  g.text(s.title, {icon.right() + 8, y + 8.5f, badge.x - icon.right() - 14, 20}, {12.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, theme::ink);

  // body
  float cy = y + kHeaderH + kPadY;
  const float bx = x + kPadX + 1, bw = L.w - 2 * kPadX - 2;
  size_t out = 0;
  for (size_t i = 0; i < s.rows.size(); ++i) {
    Row& r = s.rows[i];
    if (r.maxLines > 1) {
      int lines = std::clamp(g.countLines(r.a, bw, r.st, r.lineH), 1, r.maxLines);
      r.h = lines * r.lineH + (n["type"].is("choice") ? 8 : 0);
    }
    switch (r.kind) {
      case RowKind::Text:
        if (r.maxLines > 1) {
          g.textBlock(r.a, {bx, cy, bw, r.h}, r.st, r.color, r.lineH, r.maxLines);
        } else if (r.hasGlyph) {
          DrawGlyph(g, r.glyph, bx + 7, cy + 8, 14, r.color);
          g.text(r.a, {bx + 20, cy, bw - 20, 16}, r.st, r.color);
        } else {
          g.text(r.a, {bx, cy, bw, 16}, r.st, r.color);
        }
        break;
      case RowKind::KV:
        g.text(r.a, {bx, cy, bw / 2, 16}, {11.0f}, theme::muted);
        g.text(r.b, {bx + bw / 2, cy, bw / 2, 16}, {11.0f, DWRITE_FONT_WEIGHT_NORMAL, true}, r.color2, TextAlign::Trailing);
        break;
      case RowKind::Option: {
        RectF row{bx, cy, bw, r.h};
        g.fillRound(row, 6, theme::paper);
        g.strokeRound(row, 6, theme::rule, 1);
        float condW = 0;
        if (r.flag) {
          condW = g.measure(T("조건"), {9.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD}) + 12;
          RectF cb{row.right() - 10 - condW, cy + 7, condW, 16};
          g.fillRound(cb, 4, theme::accent2Soft);
          g.text(T("조건"), cb, {9.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, theme::accent2, TextAlign::Center);
        }
        g.text(r.a, {bx + 10, cy, bw - 20 - (condW ? condW + 8 : 0), r.h}, {11.0f}, theme::ink);
        break;
      }
      case RowKind::Branch: {
        RectF row{bx, cy, bw, r.h};
        g.fillRound(row, 4, r.fill);
        g.text(r.a, {bx, cy, bw - 10, r.h}, {11.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD}, r.color, TextAlign::Trailing);
        break;
      }
      case RowKind::Op: {
        RectF row{bx, cy, bw, r.h};
        g.fillRound(row, 4, theme::paper);
        float rw = std::min(bw / 2, g.measure(r.b, {11.0f, DWRITE_FONT_WEIGHT_NORMAL, true}) + 4);
        g.text(r.a, {bx + 8, cy, bw - rw - 20, r.h}, {11.0f, DWRITE_FONT_WEIGHT_NORMAL, true}, theme::accent2);
        g.text(r.b, {row.right() - 8 - rw, cy, rw, r.h}, {11.0f, DWRITE_FONT_WEIGHT_NORMAL, true}, theme::ink2, TextAlign::Trailing);
        break;
      }
      case RowKind::Code:
        if (r.flag) {  // IF condition box
          RectF box{bx, cy, bw, 30};
          g.fillRound(box, 4, theme::paper);
          g.strokeRound(box, 4, theme::rule, 1);
          g.text(r.a, {bx + 8, cy, bw - 16, 30}, {11.0f, DWRITE_FONT_WEIGHT_NORMAL, true}, theme::accent2, TextAlign::Center);
        } else {
          RectF box{bx, cy, bw, r.h};
          g.fillRound(box, 4, theme::paper);
          g.pushClip(box);
          g.textBlock(r.a, {bx + 8, cy + 6, bw - 16, r.h - 12}, {10.5f, DWRITE_FONT_WEIGHT_NORMAL, true}, theme::ink2, 14.4f, 5);
          g.popClip();
        }
        break;
      case RowKind::Thumb: {
        RectF th{bx, cy, r.thumbW, r.thumbH};
        g.fillRound(th, 4, r.fill);
        ID2D1Bitmap* pic = !r.image.empty() && g_imageSource ? g_imageSource(r.image) : nullptr;
        if (pic) {
          // object-contain (sprite) or object-cover (background) inside the rounded frame
          g.pushClip({th.x + 1, th.y + 1, th.w - 2, th.h - 2});
          g.drawImage(pic, th, r.cover, 1.0f, false, r.flip);
          g.popClip();
        } else if (r.hasGlyph) {
          DrawGlyph(g, r.glyph, th.x + th.w / 2, th.y + th.h / 2, 16, theme::faint);
        }
        g.strokeRound(th, 4, theme::rule, 1);
        float tx0 = th.right() + 10, tw = bw - r.thumbW - 10;
        float mid = cy + r.thumbH / 2;
        g.text(r.a, {tx0, mid - 17, tw, 16}, {11.0f, DWRITE_FONT_WEIGHT_MEDIUM}, theme::ink);
        g.text(r.b, {tx0, mid + 1, tw, 16}, {11.0f}, theme::muted);
        break;
      }
      case RowKind::Gap: break;
    }
    cy += r.h;
    bool nextIsList = i + 1 < s.rows.size() && s.rows[i + 1].kind == r.kind;
    if (nextIsList && (r.kind == RowKind::Option || r.kind == RowKind::Branch)) cy += 6;
    if (nextIsList && r.kind == RowKind::Op) cy += 4;
  }
  (void)out;

  // handles
  if (L.hasTarget) {
    g.fillCircle(x, y + L.h / 2, 5.5f, theme::paper2);
    g.strokeCircle(x, y + L.h / 2, 4.5f, theme::muted, 2);
  }
  for (const auto& o : L.outputs) {
    g.fillCircle(x + L.w, y + o.y, 5.5f, theme::paper2);
    g.strokeCircle(x + L.w, y + o.y, 4.5f, o.color, 2);
  }
}

void SetCardImageSource(std::function<ID2D1Bitmap*(const std::string&)> source) { g_imageSource = std::move(source); }

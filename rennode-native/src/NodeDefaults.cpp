#include "NodeDefaults.h"

#include <unordered_set>

#include "App.h"
#include "PluginManifest.h"
#include "Project.h"

namespace {
Json S(const std::string& v) { return Json::String(v); }
Json N(double v) { return Json::Number(v); }
Json B(bool v) { return Json::Bool(v); }
Json T(const char* ko) { return Json::String(TrU8(ko)); }

Json Obj(std::initializer_list<std::pair<const char*, Json>> kv) {
  Json o = Json::Object();
  for (const auto& p : kv) o.set(p.first, p.second);
  return o;
}

// First item of a project array, or null.
const Json* First(const Json& arr) { return arr.isArray() && arr.size() ? &arr[0] : nullptr; }
const Json* FirstAudio(const Json& project, const char* category) {
  for (const Json& a : project["audio"].items())
    if (a["category"].str() == category) return &a;
  return nullptr;
}
std::string IdOf(const Json* j) { return j ? (*j)["id"].str() : ""; }
}  // namespace

Json CreateDefaultNodeData(const std::string& type, const Json& project) {
  const Json* firstChar = First(project["characters"]);
  const Json* firstBg = First(project["backgrounds"]);
  const Json* firstBgm = FirstAudio(project, "bgm");
  const Json* firstSfx = FirstAudio(project, "sfx");
  const Json* firstVoice = FirstAudio(project, "voice");
  if (!firstVoice) firstVoice = firstSfx;
  const Json* firstVideo = First(project["videos"]);
  const Json* firstPreset = First(project["uiPresets"]);
  const Json* firstVar = First(project["variables"]);
  std::string now = Base36Now();

  if (type == "start") return Obj({{"labelName", S("scene_" + now.substr(now.size() > 4 ? now.size() - 4 : 0))}, {"title", T("새 장면 라벨")}, {"isEntry", B(false)}});
  if (type == "dialogue") return Obj({{"speakerId", firstChar ? S(IdOf(firstChar)) : Json()}, {"text", S("")}, {"nvl", B(false)}});
  if (type == "choice") {
    Json opts = Json::Array();
    opts.push(Obj({{"id", S("o_" + now + "_1")}, {"text", T("선택지 1")}}));
    opts.push(Obj({{"id", S("o_" + now + "_2")}, {"text", T("선택지 2")}}));
    return Obj({{"promptText", T("어떻게 할까?")}, {"speakerId", Json()}, {"options", opts}});
  }
  if (type == "event") {
    Json ops = Json::Array();
    ops.push(Obj({{"id", S("op_" + now)},
                  {"variable", firstVar && (*firstVar)["name"].str() != "" ? S((*firstVar)["name"].str()) : T("이벤트_플래그")},
                  {"valueType", S("boolean")},
                  {"operator", S("=")},
                  {"value", B(true)},
                  {"persistent", B(false)}}));
    return Obj({{"title", T("변수 설정")}, {"operations", ops}});
  }
  if (type == "if")
    return Obj({{"title", T("조건 분기")},
                {"condition", Obj({{"variable", S(firstVar && (*firstVar)["name"].str() != "" ? (*firstVar)["name"].str() : "event_flag")},
                                   {"operator", S("==")},
                                   {"valueType", S("boolean")},
                                   {"value", B(true)},
                                   {"persistent", B(false)}})}});
  if (type == "bgm")
    return Obj({{"action", S("play")}, {"audioId", S(IdOf(firstBgm))}, {"fadeIn", N(0.6)}, {"fadeOut", N(0.5)}, {"volume", N(0.8)}, {"loop", B(true)}});
  if (type == "sfx") return Obj({{"audioId", S(IdOf(firstSfx))}, {"volume", N(0.9)}, {"loop", B(false)}});
  if (type == "voice") return Obj({{"action", S("play")}, {"audioId", S(IdOf(firstVoice))}, {"volume", N(1)}});
  if (type == "character") {
    const Json* sprite = firstChar ? First((*firstChar)["sprites"]) : nullptr;
    return Obj({{"action", S("show")},
                {"characterId", S(IdOf(firstChar))},
                {"spriteId", S(IdOf(sprite))},
                {"positionPreset", S("center")},
                {"xalign", N(0.5)},
                {"yalign", N(1)},
                {"flipX", B(false)},
                {"scale", N(1)},
                {"transition", S("dissolve")}});
  }
  if (type == "characterAnim")
    return Obj({{"characterId", S(IdOf(firstChar))}, {"animation", S("jump")}, {"repeatCount", N(2)}, {"duration", N(0.18)}, {"intensity", N(44)}});
  if (type == "characterMove")
    return Obj({{"characterId", S(IdOf(firstChar))},
                {"positionPreset", S("left2")},
                {"xalign", N(0.24)},
                {"yalign", N(1)},
                {"flipX", B(false)},
                {"scale", N(1)},
                {"duration", N(0.5)},
                {"easing", S("ease")}});
  if (type == "bg") return Obj({{"bgId", S(IdOf(firstBg))}, {"fallbackColor", S("#111827")}, {"transition", S("dissolve")}, {"duration", N(0.6)}});
  if (type == "cameraEffect") return Obj({{"effect", S("vpunch")}, {"zoom", N(1.2)}, {"duration", N(0.45)}});
  if (type == "pause") return Obj({{"seconds", N(1)}, {"hard", B(false)}});
  if (type == "input")
    return Obj({{"prompt", T("주인공의 이름을 입력하세요.")}, {"variable", S("player_name")}, {"defaultValue", T("여행자")}, {"maxLength", N(14)}});
  if (type == "notify") return Obj({{"message", T("새로운 단서를 획득했습니다!")}});
  if (type == "video") return Obj({{"videoId", S(IdOf(firstVideo))}});
  if (type == "nvlMode") return Obj({{"action", S("clear")}});
  if (type == "uiChange") return Obj({{"presetId", S(firstPreset ? IdOf(firstPreset) : "preset_renpy_default")}});
  if (type == "jump" || type == "call") return Obj({{"targetLabel", S("start")}});
  if (type == "memo") return Obj({{"title", T("새 메모")}, {"content", T("시나리오 아이디어, 연출 메모 등을 자유롭게 적어두세요.")}, {"color", S("apricot")}});
  if (type == "code") return Obj({{"title", T("Ren'Py 코드")}, {"code", T("$ renpy.notify(\"코드 노드\")")}});
  if (type == "scriptStart") return Obj({{"title", T("스크립트 시작")}});
  if (type == "scriptSwitch") {
    const Json& scripts = project["scripts"];
    std::string firstId = scripts.size() ? scripts[0]["id"].str() : "";
    std::string target = firstId;
    for (const Json& sc : scripts.items())
      if (sc["id"].str() != firstId) {
        target = sc["id"].str();
        break;
      }
    return Obj({{"targetScriptId", S(target)}});
  }
  if (type == "end") return Obj({{"endingTitle", T("엔딩")}});
  {
    std::string pid, nid;
    if (ParsePluginPaletteType(type, pid, nid)) {
      PluginNodeSpec spec;
      if (FindPluginNodeSpec(project, pid, nid, spec, false)) return CreateDefaultPluginNodeData(spec);
    }
  }
  return Json::Object();
}

std::vector<std::string> ProjectVariableNames(const Json& project) {
  std::vector<std::string> out;
  std::unordered_set<std::string> seen;
  auto add = [&](const std::string& v) {
    if (!v.empty() && seen.insert(v).second) out.push_back(v);
  };
  for (const Json& v : project["variables"].items()) add(v["name"].str());
  for (const Json& n : project["nodes"].items()) {
    std::string t = n["type"].str();
    if (t == "event")
      for (const Json& op : n["data"]["operations"].items()) add(op["variable"].str());
    else if (t == "if")
      add(n["data"]["condition"]["variable"].str());
    else if (t == "input")
      add(n["data"]["variable"].str());
  }
  return out;
}

const std::vector<PaletteGroup>& NodePalette() {
  static const std::vector<PaletteGroup> groups = {
      {"텍스트와 선택지",
       {{"dialogue", "텍스트 노드", "대사 / 내레이션 / NVL", "neutral"},
        {"choice", "선택지 노드", "분기 생성 / 조건부", "apricot"},
        {"input", "텍스트 입력", "플레이어 이름 등 입력", "apricot"},
        {"nvlMode", "NVL 모드 제어", "전체창 표시/숨김/비우기", "neutral"}}},
      {"이벤트와 조건", {{"event", "이벤트 노드", "변수 저장 / 사칙연산 / 영구", "apricot"}, {"if", "IF 조건 노드", "참/거짓 분기", "apricot"}}},
      {"사운드와 보이스",
       {{"bgm", "BGM 노드", "시작 / 중단 / 교체", "sky"},
        {"sfx", "효과음 노드", "BGM 유지 재생", "sky"},
        {"voice", "보이스 노드", "캐릭터 음성 채널", "sky"}}},
      {"이미지와 연출",
       {{"character", "캐릭터 노드", "표시 / 퇴장 / 드래그 배치", "rose"},
        {"characterAnim", "캐릭터 애니메이션", "점프 / 흔들기 등 반복", "rose"},
        {"characterMove", "캐릭터 이동", "부드러운 위치 이동", "sky"},
        {"bg", "배경 BG 노드", "페이드 / 모자이크 / 블러", "sky"},
        {"cameraEffect", "화면 연출 노드", "화면 진동 / 플래시 / 줌", "rose"},
        {"video", "비디오 컷신", "영상 재생 (webm)", "sky"}}},
      {"UI, 흐름, 메모",
       {{"uiChange", "UI 변경 노드", "GUI 이미지 프리셋 전환", "accent"},
        {"pause", "대기 노드", "지정 시간 일시정지", "neutral"},
        {"notify", "알림 팝업", "화면 상단 토스트 메시지", "accent"},
        {"start", "라벨 노드", "루프 / 장면 라벨", "accent"},
        {"jump", "점프 노드", "지정 라벨로 이동", "accent"},
        {"call", "서브루틴 호출", "라벨 실행 후 복귀", "accent"},
        {"scriptSwitch", "스크립트 전환", "다른 챕터의 시작부터 진행", "accent"},
        {"code", "코드 노드", "Ren'Py 코드 그대로 실행", "neutral"},
        {"memo", "메모 노드", "작업용 메모 (코드 미반영)", "apricot"},
        {"end", "종료 노드", "엔딩 / return", "rose"}}},
  };
  return groups;
}

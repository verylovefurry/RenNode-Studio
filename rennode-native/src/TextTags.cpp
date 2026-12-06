#include "TextTags.h"

#include <windows.h>

#include <cwctype>

#include "App.h"
#include "Utf.h"

namespace {
struct Raw {
  const char *keyword, *label, *description, *insert, *category;
  int offset;
};

// Korean source text; translated with tx() when listed, like the TypeScript tables.
const Raw kEffects[] = {
    {"굵게", "@굵게", "선택한 글자를 굵게 강조합니다 ({b}...{/b})", "{b}강조 텍스트{/b}", "서식", -4},
    {"기울임", "@기울임", "속마음이나 독백처럼 글자를 기울입니다 ({i}...{/i})", "{i}속마음{/i}", "서식", -4},
    {"밑줄", "@밑줄", "글자 아래에 밑줄을 긋습니다 ({u}...{/u})", "{u}밑줄 텍스트{/u}", "서식", -4},
    {"취소선", "@취소선", "글자에 취소선을 긋습니다 ({s}...{/s})", "{s}취소된 말{/s}", "서식", -4},
    {"빨강", "@빨강 (강조색)", "글자 색상을 선명한 붉은색으로 변경합니다", "{color=#ff5c77}붉은 텍스트{/color}", "색상", -8},
    {"파랑", "@파랑 (차분한 색)", "글자 색상을 푸른색으로 변경합니다", "{color=#60a5fa}푸른 텍스트{/color}", "색상", -8},
    {"노랑", "@노랑 / 골드", "글자 색상을 따뜻한 노란색/골드로 변경합니다", "{color=#fbbf24}핵심 키워드{/color}", "색상", -8},
    {"분홍", "@분홍 (호감/설렘)", "글자 색상을 부드러운 분홍색으로 변경합니다", "{color=#f472b6}설레는 대사{/color}", "색상", -8},
    {"크게", "@크게 (외침)", "글자 크기를 키워 외침이나 충격을 표현합니다", "{size=+10}큰 소리!{/size}", "크기", -7},
    {"작게", "@작게 (속삭임)", "글자 크기를 줄여 소곤거리는 느낌을 줍니다", "{size=-6}작은 목소리...{/size}", "크기", -7},
    {"느리게", "@느리게 (천천히 출력)", "타이핑 속도를 느리게 설정해 여운을 줍니다", "{cps=10}천천히...{/cps}", "속도", -6},
    {"빠르게", "@빠르게 (급하게 출력)", "타이핑 속도를 빠르게 설정합니다", "{cps=75}다급한 말!{/cps}", "속도", -6},
    {"즉시출력", "@즉시출력 ({fast})", "앞 문장을 애니메이션 없이 한 번에 표시합니다", nullptr, "속도", 0},  // '{fast}' is not translated
    {"반투명", "@반투명 (희미한 목소리)", "글자를 반투명하게 표시합니다", "{alpha=0.55}희미한 기억...{/alpha}", "특수", -8},
};
const char* const kFastInsert = "{fast}";

const Raw kWindow[] = {
    {"클릭대기", "#클릭대기 ([l] / {w})", "여기서 출력을 멈추고 플레이어가 클릭하면 이어서 출력합니다", nullptr, "진행 제어", 0},
    {"잠시대기", "#잠시대기 (0.8초 멈춤)", "0.8초 동안 멈췄다가 자동으로 다음 글자를 출력합니다", nullptr, "진행 제어", 0},
    {"클릭줄바꿈", "#클릭 후 줄바꿈 ({p})", "클릭을 기다린 뒤 줄을 바꾸어 다음 문장을 이어갑니다", nullptr, "진행 제어", 0},
    {"자동넘김", "#자동넘김 ({nw})", "대사가 끝나면 클릭을 기다리지 않고 바로 다음 노드로 넘어갑니다", nullptr, "진행 제어", 0},
    {"창비우기", "#대사창 비우기 ({clear})", "현재 대사창의 텍스트를 비웁니다 (NVL/연속 대사에 유용)", nullptr, "윈도우", 0},
    {"넓은간격", "#문단 간격 ({vspace})", "수직 여백을 추가합니다", nullptr, "윈도우", 0},
    {"변수표시", "#변수 값 출력 ([변수명])", "이벤트 노드에 저장한 변수의 값을 대사 안에 삽입합니다", "[호감도]", "데이터", -1},
};
// untranslated insert texts of the window tags, in table order
const char* const kWindowInserts[] = {"{w}", "{w=0.8}", "{p}", "{nw}", "{clear}", "{vspace=14}", nullptr};

TagSuggestion Make(const Raw& r, const char* untranslatedInsert) {
  TagSuggestion s;
  s.keyword = tx(r.keyword);
  s.label = tx(r.label);
  s.description = tx(r.description);
  s.insertText = r.insert ? tx(r.insert) : Widen(untranslatedInsert);
  s.category = tx(r.category);
  s.cursorOffset = r.offset;
  return s;
}

std::wstring Lower(std::wstring s) {
  if (!s.empty()) CharLowerBuffW(s.data(), static_cast<DWORD>(s.size()));
  return s;
}

bool IsJsSpaceChar(wchar_t c) {
  // \s of JavaScript regular expressions
  return c == L' ' || c == L'\t' || c == L'\n' || c == L'\r' || c == L'\v' || c == L'\f' || c == 0xA0 || c == 0x1680 || (c >= 0x2000 && c <= 0x200A) ||
         c == 0x2028 || c == 0x2029 || c == 0x202F || c == 0x205F || c == 0x3000 || c == 0xFEFF;
}
}  // namespace

std::vector<TagSuggestion> TagSuggestions(wchar_t trigger, const std::vector<std::string>& variableNames, const std::wstring& query) {
  std::vector<TagSuggestion> base;
  if (trigger == L'@') {
    for (const Raw& r : kEffects) base.push_back(Make(r, kFastInsert));
  } else {
    for (const std::string& v : variableNames) {
      TagSuggestion s;
      std::wstring vn = Widen(v);
      s.keyword = vn;
      s.label = tx("#변수 [{0}]", {vn});
      s.description = tx("저장된 변수 '{0}'의 현재 값을 대사에 출력합니다", {vn});
      s.insertText = L"[" + vn + L"]";
      s.category = tx("프로젝트 변수");
      base.push_back(s);
    }
    for (size_t i = 0; i < sizeof kWindow / sizeof kWindow[0]; ++i) base.push_back(Make(kWindow[i], kWindowInserts[i]));
  }
  std::wstring q = query;
  while (!q.empty() && IsJsSpaceChar(q.back())) q.pop_back();
  while (!q.empty() && IsJsSpaceChar(q.front())) q.erase(q.begin());
  q = Lower(q);
  if (q.empty()) return base;
  std::vector<TagSuggestion> out;
  for (const auto& s : base)
    if (Lower(s.keyword).find(q) != std::wstring::npos || Lower(s.label).find(q) != std::wstring::npos || Lower(s.description).find(q) != std::wstring::npos ||
        Lower(s.category).find(q) != std::wstring::npos)
      out.push_back(s);
  return out;
}

bool DetectTagTrigger(const std::wstring& text, int caret, wchar_t& trigger, int& start, std::wstring& query) {
  if (caret < 0 || caret > static_cast<int>(text.size())) return false;
  int i = caret;
  auto queryChar = [](wchar_t c) { return !IsJsSpaceChar(c) && c != L'@' && c != L'#' && c != L'{' && c != L'}' && c != L'[' && c != L']'; };
  while (i > 0 && queryChar(text[static_cast<size_t>(i - 1)])) --i;
  if (i == 0) return false;
  wchar_t t = text[static_cast<size_t>(i - 1)];
  if (t != L'@' && t != L'#') return false;
  int at = i - 1;
  if (at > 0 && !IsJsSpaceChar(text[static_cast<size_t>(at - 1)])) return false;
  trigger = t;
  start = at;
  query = text.substr(static_cast<size_t>(i), static_cast<size_t>(caret - i));
  return true;
}

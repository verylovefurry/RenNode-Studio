#include "CodeDoctor.h"

#include <algorithm>
#include <cctype>
#include <map>
#include <set>
#include <unordered_map>
#include <unordered_set>

#include "App.h"
#include "Js.h"
#include "RenpyCompiler.h"
#include "Utf.h"

namespace {

std::u32string ToU32(std::string_view utf8) {
  std::u32string out;
  out.reserve(utf8.size());
  size_t i = 0;
  while (i < utf8.size()) out.push_back(DecodeUtf8(utf8, i));
  return out;
}

std::u32string LowerU32(const std::u32string& s) {
  std::u32string out = s;
  for (char32_t& c : out)
    if (c >= U'A' && c <= U'Z') c = c - U'A' + U'a';
  return out;
}

bool IsAsciiIdentStart(char c) {
  return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_';
}
bool IsAsciiIdentChar(char c) {
  return IsAsciiIdentStart(c) || (c >= '0' && c <= '9');
}
bool IsAsciiWordOnly(std::string_view s) {
  if (s.empty() || !IsAsciiIdentStart(s[0])) return false;
  for (size_t i = 1; i < s.size(); ++i)
    if (!IsAsciiIdentChar(s[i])) return false;
  return true;
}

std::string TrimStr(std::string_view s) {
  size_t a = 0, b = s.size();
  while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n')) ++a;
  while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n')) --b;
  return std::string(s.substr(a, b - a));
}

std::string FirstWord(std::string_view s) {
  size_t i = 0;
  while (i < s.size() && (s[i] == ' ' || s[i] == '\t')) ++i;
  size_t j = i;
  while (j < s.size() && s[j] != ' ' && s[j] != '\t') ++j;
  return std::string(s.substr(i, j - i));
}

std::vector<std::string> SplitLines(const std::string& s) {
  std::vector<std::string> out;
  size_t start = 0;
  while (start <= s.size()) {
    size_t nl = s.find('\n', start);
    if (nl == std::string::npos) {
      out.push_back(s.substr(start));
      break;
    }
    out.push_back(s.substr(start, nl - start));
    start = nl + 1;
  }
  return out;
}

std::string ReplaceAll(std::string s, const std::string& from, const std::string& to) {
  if (from.empty()) return s;
  size_t pos = 0;
  while ((pos = s.find(from, pos)) != std::string::npos) {
    s.replace(pos, from.size(), to);
    pos += to.size();
  }
  return s;
}

std::string HashBase36(const std::string& s) {
  std::wstring w = Widen(s);
  uint32_t h = 2166136261u;
  for (wchar_t c : w) {
    h ^= static_cast<uint32_t>(c);
    h *= 16777619u;
  }
  if (h == 0) return "0";
  static const char kD[] = "0123456789abcdefghijklmnopqrstuvwxyz";
  std::string out;
  while (h > 0) {
    out.push_back(kD[h % 36]);
    h /= 36;
  }
  std::reverse(out.begin(), out.end());
  return out;
}

const std::vector<std::string>& RenpyStatements() {
  static const std::vector<std::string> kSt = {
      "show", "hide", "scene", "with", "play", "stop", "queue", "pause", "jump", "call", "return", "menu", "if",
      "elif", "else", "while", "for", "pass", "window", "label", "define", "default", "image", "transform", "screen",
      "python", "init", "voice", "nvl", "extend", "camera", "style", "translate", "centered", "narrator", "renpy",
      "layeredimage",
  };
  return kSt;
}

const std::vector<std::string>& KnownTextTags() {
  static const std::vector<std::string> kTags = {
      "b", "i", "u", "s", "color", "size", "cps", "a", "alpha", "font", "w", "p", "nw", "fast", "clear", "vspace",
      "k", "rb", "rt", "image", "space", "plain", "outlinecolor", "shader", "done", "art", "noalt", "alt", "q", "#",
  };
  return kTags;
}

const std::unordered_set<std::string>& PairedTextTags() {
  static const std::unordered_set<std::string> kPaired = {
      "b", "i", "u", "s", "color", "size", "cps", "a", "alpha", "font", "k", "rb", "rt",
      "plain", "outlinecolor", "shader", "art", "noalt", "alt", "q",
  };
  return kPaired;
}

struct TypoEntry {
  const char* wrong;
  const char* right;
  bool wordBoundaryStart;
  bool wordBoundaryEnd;
};

const TypoEntry kCommonTypos[] = {
    {"됬", "됐", false, false},       {"몇일", "며칠", false, false},    {"어떻해", "어떡해", false, false},
    {"왠만", "웬만", false, false},   {"금새", "금세", false, false},    {"희안", "희한", false, false},
    {"오랫만", "오랜만", false, false}, {"어의없", "어이없", false, false}, {"역활", "역할", false, false},
    {"일일히", "일일이", false, false}, {"깨끗히", "깨끗이", false, false}, {"설겆이", "설거지", false, false},
    {"할께", "할게", false, false},   {"갈께", "갈게", false, false},    {"줄께", "줄게", false, false},
    {"볼께", "볼게", false, false},   {"올께", "올게", false, false},    {"되요", "돼요", false, false},
    {"안되요", "안 돼요", false, false}, {"바램", "바람", false, false},
    {"teh", "the", true, true},       {"recieve", "receive", true, false}, {"seperate", "separate", true, false},
    {"definately", "definitely", true, true}, {"occured", "occurred", true, true}, {"untill", "until", true, true},
    {"wich", "which", true, true},    {"becuase", "because", true, true}, {"thier", "their", true, true},
    {"alot", "a lot", true, true},    {"beleive", "believe", true, false}, {"freind", "friend", true, false},
    {"wierd", "weird", true, true},   {"tommorow", "tomorrow", true, true},
};

template <class Container>
std::string ClosestOf(const std::string& word, const Container& candidates) {
  std::u32string w = LowerU32(ToU32(word));
  int limit = w.size() <= 4 ? 1 : 2;
  std::string best;
  int bestD = limit + 1;
  for (const std::string& c : candidates) {
    if (c == word) return "";
    int d = DoctorEditDistance(w, LowerU32(ToU32(c)), limit);
    if (d < bestD) {
      bestD = d;
      best = c;
    }
  }
  return best;
}

struct Ctx {
  const Json& project;
  std::vector<std::pair<std::string, std::string>> varIdent;
  std::unordered_map<std::string, std::string> varIdentMap;
  std::set<std::string> labels;
  std::set<std::string> variables;
  std::set<std::string> imageTags;
  std::set<std::string> characterCodes;
  bool strict = true;
  std::vector<DoctorIssue> out;
};

void PushIssue(Ctx& ctx, const Json& node, DoctorKind kind, DoctorSeverity sev, const std::string& rule,
               const std::wstring& message, const std::string& excerpt = "", const std::string& suggestion = "",
               bool hasFix = false, DoctorFix fix = {}) {
  DoctorIssue iss;
  iss.nodeId = node["id"].str();
  iss.scriptId = node["scriptId"].str();
  iss.kind = kind;
  iss.severity = sev;
  iss.rule = rule;
  iss.message = message;
  iss.excerpt = excerpt;
  iss.suggestion = suggestion;
  iss.hasFix = hasFix;
  iss.fix = std::move(fix);
  std::string sig = excerpt + "|" + (hasFix && iss.fix.hasFrom ? iss.fix.from : "");
  iss.id = rule + ":" + iss.nodeId + ":" + HashBase36(sig);
  ctx.out.push_back(std::move(iss));
}

bool MatchWordAt(const std::string& text, size_t pos, const TypoEntry& e) {
  size_t len = std::strlen(e.wrong);
  if (pos + len > text.size()) return false;
  if (text.compare(pos, len, e.wrong) != 0) return false;
  if (e.wordBoundaryStart && pos > 0 && IsAsciiIdentChar(text[pos - 1])) return false;
  if (e.wordBoundaryEnd && pos + len < text.size() && IsAsciiIdentChar(text[pos + len])) return false;
  return true;
}

bool IsHangulOrWord(char32_t c) {
  return (c >= U'A' && c <= U'Z') || (c >= U'a' && c <= U'z') || (c >= U'0' && c <= U'9') || c == U'_' ||
         (c >= 0xAC00 && c <= 0xD7A3);
}

void CheckCodeNode(Ctx& ctx, const Json& node) {
  std::string code = node["data"]["code"].str();
  if (TrimStr(code).empty()) return;

  if (code.find('\t') != std::string::npos) {
    auto lines = SplitLines(code);
    std::string ex;
    for (const auto& l : lines)
      if (l.find('\t') != std::string::npos) {
        ex = TrimStr(l);
        break;
      }
    DoctorFix fx{"code", true, code, ReplaceAll(code, "\t", "    ")};
    PushIssue(ctx, node, DoctorKind::Syntax, DoctorSeverity::Error, "code-tab",
              tx("들여쓰기에 탭 문자가 있습니다. Ren'Py는 탭 들여쓰기를 허용하지 않습니다."), ex,
              Narrow(tx("탭을 공백 4칸으로 바꿉니다.")), true, fx);
  }

  auto lines = SplitLines(code);

  // Studio variables renamed to v_<name> / persistent.v_<name>
  std::vector<std::pair<std::string, std::string>> renamed;
  for (const auto& kv : ctx.varIdent) {
    if (kv.second != kv.first && IsAsciiWordOnly(kv.first)) renamed.push_back(kv);
  }
  for (const std::string& line : lines) {
    std::string t = TrimStr(line);
    if (t.empty() || t[0] == '#') continue;
    for (const auto& kv : renamed) {
      const std::string& name = kv.first;
      const std::string& ident = kv.second;
      std::string fixed;
      bool hit = false;
      char quote = 0;
      for (size_t i = 0; i < line.size();) {
        char c = line[i];
        if (quote) {
          if (c == '\\' && i + 1 < line.size()) {
            fixed += line.substr(i, 2);
            i += 2;
            continue;
          }
          if (c == quote) {
            quote = 0;
            fixed.push_back(c);
            ++i;
            continue;
          }
          std::string bracket = "[" + name + "]";
          if (line.compare(i, bracket.size(), bracket) == 0) {
            fixed += "[" + ident + "]";
            i += bracket.size();
            hit = true;
            continue;
          }
          fixed.push_back(c);
          ++i;
        } else {
          if (c == '"' || c == '\'') {
            quote = c;
            fixed.push_back(c);
            ++i;
            continue;
          }
          if (c == '#') {
            fixed += line.substr(i);
            break;
          }
          if (line.compare(i, name.size(), name) == 0) {
            bool leftOk = (i == 0 || (!IsAsciiIdentChar(line[i - 1]) && line[i - 1] != '.'));
            bool rightOk = (i + name.size() == line.size() || !IsAsciiIdentChar(line[i + name.size()]));
            if (leftOk && rightOk) {
              fixed += ident;
              i += name.size();
              hit = true;
              continue;
            }
          }
          fixed.push_back(c);
          ++i;
        }
      }
      if (hit) {
        DoctorFix fx{"code", true, line, fixed};
        PushIssue(ctx, node, DoctorKind::Name, DoctorSeverity::Error, "code-studio-variable",
                  tx("스튜디오 변수 {0}은(는) 코드 노드에서 {1}(으)로 써야 합니다.", {Widen(name), Widen(ident)}), t, ident, true, fx);
        break;
      }
    }
  }

  int depthParen = 0, depthBracket = 0, depthBrace = 0;
  for (size_t i = 0; i < lines.size(); ++i) {
    const std::string& line = lines[i];
    std::string t = TrimStr(line);
    if (t.empty() || t[0] == '#') continue;

    // Quotes & brackets
    char quote = 0;
    for (size_t k = 0; k < t.size(); ++k) {
      char c = t[k];
      if (c == '\\') {
        ++k;
        continue;
      }
      if (quote) {
        if (c == quote) quote = 0;
      } else if (c == '"' || c == '\'') {
        if (c == '\'' && k > 0 && k + 1 < t.size() && IsAsciiIdentChar(t[k - 1]) && IsAsciiIdentChar(t[k + 1])) continue;
        quote = c;
      } else if (c == '#') {
        break;
      } else if (c == '(') ++depthParen;
      else if (c == ')') --depthParen;
      else if (c == '[') ++depthBracket;
      else if (c == ']') --depthBracket;
      else if (c == '{') ++depthBrace;
      else if (c == '}') --depthBrace;
    }
    if (quote && t.find("\"\"\"") == std::string::npos && t.find("'''") == std::string::npos) {
      std::string fixed = line;
      while (!fixed.empty() && (fixed.back() == ' ' || fixed.back() == '\t' || fixed.back() == '\r')) fixed.pop_back();
      fixed.push_back(quote);
      std::string qStr(1, quote);
      DoctorFix fx{"code", true, line, fixed};
      PushIssue(ctx, node, DoctorKind::Syntax, DoctorSeverity::Error, "code-quote",
                tx("{0}번째 줄의 따옴표가 닫히지 않았습니다.", {std::to_wstring(i + 1)}), t,
                Narrow(tx("줄 끝에 {0}를 붙입니다.", {Widen(qStr)})), true, fx);
    }

    // First word analysis
    if (IsAsciiIdentStart(t[0])) {
      size_t wend = 1;
      while (wend < t.size() && IsAsciiIdentChar(t[wend])) ++wend;
      std::string word = t.substr(0, wend);
      std::string rest = t.substr(wend);
      std::string restTrim = TrimStr(rest);

      bool startsWithQuote = !restTrim.empty() && (restTrim[0] == '"' || restTrim[0] == '\'');
      bool isSay = startsWithQuote || ctx.characterCodes.count(word) > 0;
      bool isAssign = !restTrim.empty() && (restTrim[0] == '=' || restTrim[0] == '(' || restTrim[0] == '[' || restTrim[0] == '.');
      bool isStmt = std::find(RenpyStatements().begin(), RenpyStatements().end(), word) != RenpyStatements().end();

      if (startsWithQuote && !ctx.characterCodes.count(word) && !isStmt) {
        std::string near = ctx.characterCodes.count("ch_" + word) ? ("ch_" + word) : ClosestOf(word, ctx.characterCodes);
        if (!near.empty() || ctx.strict) {
          size_t lead = line.find_first_not_of(" \t");
          std::string fixed = line;
          if (lead != std::string::npos && !near.empty()) fixed.replace(lead, word.size(), near);
          DoctorFix fx{"code", true, line, fixed};
          PushIssue(ctx, node, DoctorKind::Name, DoctorSeverity::Error, "code-speaker",
                    !near.empty() ? tx("캐릭터 이름 오타로 보입니다: {0}", {Widen(word)}) : tx("정의되지 않은 캐릭터입니다: {0}", {Widen(word)}),
                    t, near, !near.empty(), fx);
        }
      }

      if (!isSay && !isAssign && !isStmt && word.size() >= 3) {
        std::string near = ClosestOf(word, RenpyStatements());
        if (!near.empty()) {
          size_t pos = line.find(word);
          std::string fixed = line;
          if (pos != std::string::npos) fixed.replace(pos, word.size(), near);
          DoctorFix fx{"code", true, line, fixed};
          PushIssue(ctx, node, DoctorKind::Typo, DoctorSeverity::Error, "code-keyword",
                    tx("Ren'Py 명령어 오타로 보입니다: {0}", {Widen(word)}), t, near, true, fx);
        }
      }

      if ((word == "jump" || word == "call") && !restTrim.empty()) {
        std::string target = restTrim;
        bool validTarget = IsAsciiIdentStart(target[0]);
        for (char c : target)
          if (!IsAsciiIdentChar(c) && c != '.') validTarget = false;
        if (validTarget && !ctx.labels.count(target)) {
          std::string near = ClosestOf(target, ctx.labels);
          if (!near.empty() || ctx.strict) {
            std::string fixed = line;
            size_t pos = fixed.find(target);
            if (pos != std::string::npos && !near.empty()) fixed.replace(pos, target.size(), near);
            DoctorFix fx{"code", true, line, fixed};
            PushIssue(ctx, node, DoctorKind::Name, DoctorSeverity::Error, "code-label",
                      !near.empty() ? tx("라벨 이름 오타로 보입니다: {0}", {Widen(target)}) : tx("정의되지 않은 라벨입니다: {0}", {Widen(target)}),
                      t, near, !near.empty(), fx);
          }
        }
      }

      if ((word == "show" || word == "scene" || word == "hide") && !restTrim.empty() && IsAsciiIdentStart(restTrim[0])) {
        size_t j = 1;
        while (j < restTrim.size() && IsAsciiIdentChar(restTrim[j])) ++j;
        std::string tag = restTrim.substr(0, j);
        if (!ctx.imageTags.count(tag)) {
          std::string near = ClosestOf(tag, ctx.imageTags);
          if (!near.empty()) {
            std::string fixed = line;
            size_t pos = fixed.find(tag, line.find(word) + word.size());
            if (pos != std::string::npos) fixed.replace(pos, tag.size(), near);
            DoctorFix fx{"code", true, line, fixed};
            PushIssue(ctx, node, DoctorKind::Name, DoctorSeverity::Warning, "code-image",
                      tx("이미지 이름 오타로 보입니다: {0}", {Widen(tag)}), t, near, true, fx);
          }
        }
      }
    }

    // Block opener ':' check (strip trailing comment outside quotes)
    std::string codeOnly;
    char q2 = 0;
    for (size_t k = 0; k < t.size(); ++k) {
      if (t[k] == '\\' && q2) { codeOnly += t[k]; if (k + 1 < t.size()) codeOnly += t[++k]; continue; }
      if (q2) { if (t[k] == q2) q2 = 0; codeOnly += t[k]; }
      else if (t[k] == '"' || t[k] == '\'') { q2 = t[k]; codeOnly += t[k]; }
      else if (t[k] == '#') break;
      else codeOnly += t[k];
    }
    std::string ct = TrimStr(codeOnly);
    if (!ct.empty() && ct.back() == ':') {
      size_t indent = line.find_first_not_of(' ');
      if (indent == std::string::npos) indent = 0;
      for (size_t j = i + 1; j < lines.size(); ++j) {
        std::string nt = TrimStr(lines[j]);
        if (nt.empty() || nt[0] == '#') continue;
        size_t nextIndent = lines[j].find_first_not_of(' ');
        if (nextIndent == std::string::npos) nextIndent = 0;
        if (nextIndent <= indent) {
          std::string trimmedNext = lines[j].substr(nextIndent);
          DoctorFix fx{"code", true, line + "\n" + lines[j], line + "\n" + std::string(indent + 4, ' ') + trimmedNext};
          PushIssue(ctx, node, DoctorKind::Syntax, DoctorSeverity::Error, "code-indent",
                    tx("':'로 끝나는 줄 다음은 한 단계 들여써야 합니다."), t + "\n" + nt,
                    Narrow(tx("다음 줄을 공백 4칸 들여씁니다.")), true, fx);
        }
        break;
      }
    }
  }

  std::string unmatched;
  auto addUnm = [&](const char* k, int v) {
    if (v == 0) return;
    if (!unmatched.empty()) unmatched += ", ";
    unmatched += k;
    unmatched += " ";
    if (v > 0) unmatched += "+";
    unmatched += std::to_string(v);
  };
  addUnm("(", depthParen);
  addUnm("[", depthBracket);
  addUnm("{", depthBrace);
  if (!unmatched.empty()) {
    PushIssue(ctx, node, DoctorKind::Syntax, DoctorSeverity::Error, "code-bracket",
              tx("괄호 짝이 맞지 않습니다: {0}", {Widen(unmatched)}));
  }
}

void CheckDialogueText(Ctx& ctx, const Json& node, const std::string& field, const std::string& text) {
  if (text.empty()) return;

  // 1. Text tags: unknown names and unclosed/unmatched pairs
  std::vector<std::string> stack;
  for (size_t i = 0; i < text.size(); ++i) {
    if (text[i] != '{') continue;
    if (i + 1 < text.size() && text[i + 1] == '{') { ++i; continue; }  // escaped {{
    size_t close = text.find('}', i + 1);
    if (close == std::string::npos) break;
    std::string whole = text.substr(i, close - i + 1);
    std::string inner = text.substr(i + 1, close - i - 1);
    bool isClose = false;
    size_t p = 0;
    if (!inner.empty() && inner[0] == '/') { isClose = true; p = 1; }
    size_t nameEnd = p;
    while (nameEnd < inner.size() && ((inner[nameEnd] >= 'a' && inner[nameEnd] <= 'z') ||
                                      (inner[nameEnd] >= 'A' && inner[nameEnd] <= 'Z') || inner[nameEnd] == '#'))
      ++nameEnd;
    if (nameEnd > p && (nameEnd == inner.size() || inner[nameEnd] == '=')) {
      std::string name = inner.substr(p, nameEnd - p);
      if (!name.empty() && name[0] != '#') {
        std::string lower = name;
        for (char& c : lower)
          if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
        if (std::find(KnownTextTags().begin(), KnownTextTags().end(), lower) == KnownTextTags().end()) {
          std::vector<std::string> multiTags;
          for (const auto& t : KnownTextTags())
            if (t.size() > 1) multiTags.push_back(t);
          std::string near = ClosestOf(lower, multiTags);
          std::string sug = near.empty() ? "" : ReplaceAll(whole, name, near);
          DoctorFix fx{field, true, whole, sug};
          PushIssue(ctx, node, DoctorKind::Typo, DoctorSeverity::Error, "text-tag-name",
                    tx("알 수 없는 텍스트 태그입니다: {0}", {Widen(whole)}), whole, sug, !near.empty(), fx);
        } else if (PairedTextTags().count(lower)) {
          if (!isClose) stack.push_back(lower);
          else if (!stack.empty() && stack.back() == lower) stack.pop_back();
          else {
            PushIssue(ctx, node, DoctorKind::Syntax, DoctorSeverity::Error, "text-tag-close",
                      tx("짝이 없는 닫는 태그입니다: {0}", {Widen(whole)}), whole);
          }
        }
      }
    }
    i = close;
  }
  for (const std::string& tag : stack) {
    DoctorFix fx{field, true, text, text + "{/" + tag + "}"};
    std::string ex = text.size() > 60 ? text.substr(0, 60) : text;
    PushIssue(ctx, node, DoctorKind::Syntax, DoctorSeverity::Error, "text-tag-open",
              tx("{0} 태그가 닫히지 않았습니다.", {Widen("{" + tag + "}")}), ex,
              Narrow(tx("끝에 {0}를 붙입니다.", {Widen("{/" + tag + "}")})), true, fx);
  }

  // 2. [variable] interpolation
  static const std::unordered_set<std::string> kBuiltins = {
      "player_name", "name", "persistent", "config", "store", "renpy", "preferences", "r", "l",
  };
  for (size_t i = 0; i < text.size(); ++i) {
    if (text[i] != '[') continue;
    if (i > 0 && text[i - 1] == '[') continue;
    if (i + 1 < text.size() && text[i + 1] == '[') { ++i; continue; }
    size_t close = text.find(']', i + 1);
    if (close == std::string::npos) break;
    std::string whole = text.substr(i, close - i + 1);
    std::string inner = text.substr(i + 1, close - i - 1);
    if (inner.rfind("persistent.", 0) == 0) {
      std::string vname = inner.substr(11);
      if (IsAsciiWordOnly(vname) && ctx.varIdentMap.count(vname)) {
        DoctorFix fx{field, true, whole, "[" + vname + "]"};
        PushIssue(ctx, node, DoctorKind::Name, DoctorSeverity::Error, "text-persistent",
                  tx("스튜디오 변수는 대사에서 [{0}]처럼 이름만 씁니다. 지금은 글자 그대로 출력됩니다.", {Widen(vname)}),
                  whole, "[" + vname + "]", true, fx);
        i = close;
        continue;
      }
    }
    // Extract leading identifier (ASCII or Hangul)
    std::u32string u = ToU32(inner);
    if (!u.empty() && IsHangulOrWord(u[0]) && !(u[0] >= U'0' && u[0] <= U'9')) {
      size_t endU = 1;
      while (endU < u.size() && IsHangulOrWord(u[endU])) ++endU;
      if (endU == u.size() || u[endU] == U'.' || u[endU] == U'!' || u[endU] == U':') {
        // Re-slice UTF-8 prefix
        size_t bytePos = 0;
        for (size_t k = 0; k < endU; ++k) DecodeUtf8(inner, bytePos);
        std::string name = inner.substr(0, bytePos);
        if (!ctx.variables.count(name) && !ctx.characterCodes.count(name) && !kBuiltins.count(name)) {
          std::string near = ClosestOf(name, ctx.variables);
          if (!near.empty() || ctx.strict) {
            DoctorFix fx{field, true, whole, ReplaceAll(whole, name, near)};
            PushIssue(ctx, node, DoctorKind::Name, !near.empty() ? DoctorSeverity::Error : DoctorSeverity::Warning,
                      "text-variable",
                      !near.empty() ? tx("변수 이름 오타로 보입니다: {0}", {Widen(name)}) : tx("정의되지 않은 변수입니다: {0}", {Widen(name)}),
                      whole, !near.empty() ? ("[" + near + "]") : "", !near.empty(), fx);
          }
        }
      }
    }
    i = close;
  }

  // 3. Plain text (strip {...} and [...])
  std::string plain;
  plain.reserve(text.size());
  for (size_t i = 0; i < text.size();) {
    if (text[i] == '{') {
      size_t c = text.find('}', i + 1);
      if (c != std::string::npos) { plain.push_back(' '); i = c + 1; continue; }
    } else if (text[i] == '[') {
      size_t c = text.find(']', i + 1);
      if (c != std::string::npos) { plain.push_back(' '); i = c + 1; continue; }
    }
    plain.push_back(text[i++]);
  }

  // Common typos
  for (const auto& e : kCommonTypos) {
    for (size_t pos = 0; pos < plain.size(); ++pos) {
      if (MatchWordAt(plain, pos, e)) {
        DoctorFix fx{field, true, e.wrong, e.right};
        PushIssue(ctx, node, DoctorKind::Typo, DoctorSeverity::Warning, "text-spelling",
                  tx("맞춤법 오류로 보입니다: {0}", {Widen(e.wrong)}), e.wrong, e.right, true, fx);
        break;
      }
    }
  }

  // Repeated consecutive words
  {
    static const std::unordered_set<std::string> kIgnoreDup = {"ha", "하", "아", "으", "어", "오", "와", "네", "응", "음"};
    std::vector<std::string> words;
    size_t i = 0;
    while (i < plain.size()) {
      while (i < plain.size() && (plain[i] == ' ' || plain[i] == '\t' || plain[i] == '\n' || plain[i] == '\r')) ++i;
      size_t s = i;
      while (i < plain.size() && plain[i] != ' ' && plain[i] != '\t' && plain[i] != '\n' && plain[i] != '\r') ++i;
      if (i > s) words.push_back(plain.substr(s, i - s));
    }
    for (size_t k = 1; k < words.size(); ++k) {
      std::string w1 = words[k - 1], w2 = words[k];
      while (!w2.empty() && (w2.back() == '.' || w2.back() == ',' || w2.back() == '!' || w2.back() == '?' || w2.back() == '~')) w2.pop_back();
      if (!w1.empty() && w1 == w2 && w1.size() <= 40) {
        bool allDigit = true;
        for (char c : w1)
          if (c < '0' || c > '9') allDigit = false;
        std::string low = w1;
        for (char& c : low)
          if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
        if (!allDigit && !kIgnoreDup.count(low)) {
          std::string pair = w1 + " " + w1;
          DoctorFix fx{field, true, pair, w1};
          PushIssue(ctx, node, DoctorKind::Typo, DoctorSeverity::Warning, "text-repeat",
                    tx("같은 단어가 두 번 연달아 있습니다: {0}", {Widen(pair)}), pair, w1, true, fx);
          break;
        }
      }
    }
  }

  // Two dots '..' (not '...')
  bool hasTwoDots = false;
  for (size_t i = 0; i + 1 < plain.size(); ++i) {
    if (plain[i] == '.' && plain[i + 1] == '.' && (i == 0 || plain[i - 1] != '.') && (i + 2 >= plain.size() || plain[i + 2] != '.')) {
      hasTwoDots = true;
      break;
    }
  }
  if (hasTwoDots) {
    std::string fixed;
    for (size_t i = 0; i < text.size();) {
      if (i + 1 < text.size() && text[i] == '.' && text[i + 1] == '.' && (i == 0 || text[i - 1] != '.') &&
          (i + 2 >= text.size() || text[i + 2] != '.')) {
        fixed += "...";
        i += 2;
      } else {
        fixed.push_back(text[i++]);
      }
    }
    DoctorFix fx{field, true, text, fixed};
    PushIssue(ctx, node, DoctorKind::Typo, DoctorSeverity::Info, "text-dots", tx("말줄임표가 점 두 개입니다."), "..", "...", true, fx);
  }

  // Double spaces between non-whitespace
  bool hasMultiSpace = false;
  for (size_t i = 1; i + 2 < text.size(); ++i) {
    if (text[i] == ' ' && text[i + 1] == ' ' && text[i - 1] != ' ' && text[i - 1] != '\n' && text[i - 1] != '\t') {
      size_t j = i + 2;
      while (j < text.size() && text[j] == ' ') ++j;
      if (j < text.size() && text[j] != '\n' && text[j] != '\r' && text[j] != '\t') {
        hasMultiSpace = true;
        break;
      }
    }
  }
  if (hasMultiSpace) {
    std::string fixed;
    for (size_t i = 0; i < text.size();) {
      if (text[i] == ' ' && !fixed.empty() && fixed.back() != ' ' && fixed.back() != '\n' && fixed.back() != '\t') {
        size_t j = i;
        while (j < text.size() && text[j] == ' ') ++j;
        if (j - i >= 2 && j < text.size() && text[j] != '\n' && text[j] != '\r' && text[j] != '\t') {
          fixed.push_back(' ');
          i = j;
          continue;
        }
      }
      fixed.push_back(text[i++]);
    }
    DoctorFix fx{field, true, text, fixed};
    PushIssue(ctx, node, DoctorKind::Typo, DoctorSeverity::Info, "text-spaces",
              tx("띄어쓰기가 두 칸 이상인 곳이 있습니다."), "", Narrow(tx("한 칸으로 줄입니다.")), true, fx);
  }

  // Paired punctuation
  static const std::pair<const char*, const char*> kPairs[] = {{"“", "”"}, {"‘", "’"}, {"「", "」"}, {"『", "』"}, {"(", ")"}};
  for (const auto& pr : kPairs) {
    auto countOf = [&](const char* sub) {
      size_t n = 0, pos = 0, len = std::strlen(sub);
      while ((pos = plain.find(sub, pos)) != std::string::npos) {
        ++n;
        pos += len;
      }
      return n;
    };
    size_t no = countOf(pr.first), nc = countOf(pr.second);
    if (no != nc) {
      std::string ex = std::string(pr.first) + " " + std::to_string(no) + " / " + pr.second + " " + std::to_string(nc);
      std::string rep;
      if (no > nc)
        for (size_t k = 0; k < no - nc; ++k) rep += pr.second;
      DoctorFix fx{field, true, text, text + rep};
      PushIssue(ctx, node, DoctorKind::Typo, DoctorSeverity::Warning, "text-pair",
                tx("여는 기호와 닫는 기호의 수가 다릅니다: {0} {1}", {Widen(pr.first), Widen(pr.second)}), ex,
                !rep.empty() ? Narrow(tx("끝에 {0}를 붙입니다.", {Widen(rep)})) : "", !rep.empty(), fx);
    }
  }
}

void CheckLabelRef(Ctx& ctx, const Json& node, const std::string& target) {
  if (target.empty()) {
    PushIssue(ctx, node, DoctorKind::Structure, DoctorSeverity::Error, "label-empty", tx("이동할 라벨이 지정되지 않았습니다."));
    return;
  }
  if (ctx.labels.count(target)) return;
  std::string near = ClosestOf(target, ctx.labels);
  if (near.empty() && !ctx.strict) return;
  DoctorFix fx{"targetLabel", true, target, near};
  PushIssue(ctx, node, DoctorKind::Name, DoctorSeverity::Error, "label-missing",
            !near.empty() ? tx("라벨 이름 오타로 보입니다: {0}", {Widen(target)}) : tx("정의되지 않은 라벨입니다: {0}", {Widen(target)}),
            target, near, !near.empty(), fx);
}

void CheckVariableSpelling(Ctx& ctx) {
  std::map<std::string, std::vector<std::pair<const Json*, std::string>>> uses;
  for (const Json& n : ctx.project["nodes"].items()) {
    std::string type = n["type"].str();
    if (type == "event") {
      for (const Json& op : n["data"]["operations"].items()) {
        std::string v = op["variable"].str();
        if (!v.empty()) uses[v].push_back({&n, "operations." + op["id"].str() + ".variable"});
      }
    } else if (type == "if") {
      const Json& cond = n["data"]["condition"];
      if (cond.isObject() && !cond.find("expression")) {
        std::string v = cond["variable"].str();
        if (!v.empty()) uses[v].push_back({&n, "condition.variable"});
      }
    }
  }
  std::set<std::string> declared;
  for (const Json& v : ctx.project["variables"].items()) {
    std::string nm = v["name"].str();
    if (!nm.empty()) {
      declared.insert(nm);
      if (!uses.count(nm)) uses[nm] = {};
    }
  }
  for (const auto& kv : uses) {
    if (kv.second.size() != 1 || declared.count(kv.first)) continue;
    std::vector<std::string> others;
    for (const auto& o : uses)
      if (o.first != kv.first && (o.second.size() > 1 || declared.count(o.first))) others.push_back(o.first);
    std::string near = ClosestOf(kv.first, others);
    if (near.empty()) continue;
    DoctorFix fx{kv.second[0].second, true, kv.first, near};
    PushIssue(ctx, *kv.second[0].first, DoctorKind::Name, DoctorSeverity::Warning, "variable-spelling",
              tx("변수 이름 오타로 보입니다: {0}", {Widen(kv.first)}), kv.first, near, true, fx);
  }
}

}  // namespace

int DoctorEditDistance(const std::u32string& a, const std::u32string& b, int maxDist) {
  int na = static_cast<int>(a.size()), nb = static_cast<int>(b.size());
  if (std::abs(na - nb) > maxDist) return maxDist + 1;
  std::vector<std::vector<int>> rows(static_cast<size_t>(na + 1), std::vector<int>(static_cast<size_t>(nb + 1), 0));
  for (int j = 0; j <= nb; ++j) rows[0][static_cast<size_t>(j)] = j;
  for (int i = 1; i <= na; ++i) {
    rows[static_cast<size_t>(i)][0] = i;
    int rowMin = i;
    for (int j = 1; j <= nb; ++j) {
      int cost = a[static_cast<size_t>(i - 1)] == b[static_cast<size_t>(j - 1)] ? 0 : 1;
      int v = std::min({rows[static_cast<size_t>(i - 1)][static_cast<size_t>(j)] + 1,
                        rows[static_cast<size_t>(i)][static_cast<size_t>(j - 1)] + 1,
                        rows[static_cast<size_t>(i - 1)][static_cast<size_t>(j - 1)] + cost});
      if (i > 1 && j > 1 && a[static_cast<size_t>(i - 1)] == b[static_cast<size_t>(j - 2)] &&
          a[static_cast<size_t>(i - 2)] == b[static_cast<size_t>(j - 1)]) {
        v = std::min(v, rows[static_cast<size_t>(i - 2)][static_cast<size_t>(j - 2)] + 1);
      }
      rows[static_cast<size_t>(i)][static_cast<size_t>(j)] = v;
      rowMin = std::min(rowMin, v);
    }
    if (rowMin > maxDist) return maxDist + 1;
  }
  return rows[static_cast<size_t>(na)][static_cast<size_t>(nb)];
}

std::vector<DoctorIssue> AnalyzeProject(const Json& project) {
  IdentMaps maps = BuildIdentMaps(project);
  Ctx ctx{project, maps.varIdent, {}, {}, {}, {}, {}, project["rawFiles"].size() == 0, {}};
  for (const auto& kv : maps.varIdent) ctx.varIdentMap[kv.first] = kv.second;

  for (const char* l : {"start", "end", "main_menu", "after_load", "splashscreen", "quit", "after_warp", "hide_windows"})
    ctx.labels.insert(l);
  for (const auto& e : ScriptEntryLabels(project["scripts"])) ctx.labels.insert(e.second);
  for (const Json& v : project["variables"].items())
    if (!v["name"].str().empty()) ctx.variables.insert(v["name"].str());
  for (const char* t : {"black", "white", "text", "expression", "screen", "layer", "bg", "cg"}) ctx.imageTags.insert(t);
  for (const char* c : {"narrator", "centered", "extend", "nvl_narrator"}) ctx.characterCodes.insert(c);

  for (const Json& ch : project["characters"].items()) {
    if (!ch["codeId"].str().empty()) {
      ctx.characterCodes.insert(ch["codeId"].str());
      ctx.imageTags.insert(ch["codeId"].str());
    }
    if (!ch["imageTag"].str().empty()) ctx.imageTags.insert(FirstWord(ch["imageTag"].str()));
    for (const Json& sp : ch["sprites"].items())
      if (!sp["imageTag"].str().empty()) ctx.imageTags.insert(FirstWord(sp["imageTag"].str()));
  }
  for (const Json& bg : project["backgrounds"].items())
    if (!bg["imageTag"].str().empty()) ctx.imageTags.insert(FirstWord(bg["imageTag"].str()));
  for (const auto& kv : maps.charCode) {
    ctx.characterCodes.insert(kv.second);
    ctx.imageTags.insert(kv.second);
  }
  for (const auto& kv : maps.bgTag) ctx.imageTags.insert(FirstWord(kv.second));
  for (const Json& im : project["images"].items())
    if (!im["imageTag"].str().empty()) ctx.imageTags.insert(FirstWord(im["imageTag"].str()));

  for (const Json& n : project["nodes"].items()) {
    std::string type = n["type"].str();
    const Json& d = n["data"];
    if (type == "start" && !d["labelName"].str().empty()) ctx.labels.insert(d["labelName"].str());
    if (type == "event")
      for (const Json& op : d["operations"].items())
        if (!op["variable"].str().empty()) ctx.variables.insert(op["variable"].str());
    if (type == "input" && !d["variable"].str().empty()) ctx.variables.insert(d["variable"].str());
    if (type == "code") {
      for (const std::string& line : SplitLines(d["code"].str())) {
        std::string t = TrimStr(line);
        if (t.rfind("label ", 0) == 0) {
          std::string rest = TrimStr(t.substr(6));
          size_t j = 0;
          while (j < rest.size() && (IsAsciiIdentChar(rest[j]) || rest[j] == '.')) ++j;
          if (j > 0) ctx.labels.insert(rest.substr(0, j));
        } else if (t.rfind("menu ", 0) == 0 && t.find(':') != std::string::npos) {
          std::string rest = TrimStr(t.substr(5));
          size_t j = 0;
          while (j < rest.size() && IsAsciiIdentChar(rest[j])) ++j;
          if (j > 0) ctx.labels.insert(rest.substr(0, j));
        } else if (t.rfind("default ", 0) == 0 || t.rfind("define ", 0) == 0) {
          size_t sp = t.find(' ');
          std::string rest = TrimStr(t.substr(sp + 1));
          size_t j = 0;
          while (j < rest.size() && (IsAsciiIdentChar(rest[j]) || rest[j] == '.')) ++j;
          std::string v = rest.substr(0, j);
          if (!v.empty()) {
            ctx.variables.insert(v);
            if (t.rfind("define ", 0) == 0 && rest.find("Character") != std::string::npos) ctx.characterCodes.insert(v);
          }
        } else if (t.rfind("$", 0) == 0) {
          std::string rest = TrimStr(t.substr(1));
          size_t j = 0;
          while (j < rest.size() && IsAsciiIdentChar(rest[j])) ++j;
          if (j > 0 && rest.find('=', j) != std::string::npos) ctx.variables.insert(rest.substr(0, j));
        } else if (t.rfind("image ", 0) == 0) {
          std::string rest = TrimStr(t.substr(6));
          size_t j = 0;
          while (j < rest.size() && IsAsciiIdentChar(rest[j])) ++j;
          if (j > 0) ctx.imageTags.insert(rest.substr(0, j));
        }
      }
    }
  }

  for (const Json& node : project["nodes"].items()) {
    std::string type = node["type"].str();
    const Json& d = node["data"];
    if (type == "code") {
      CheckCodeNode(ctx, node);
    } else if (type == "dialogue") {
      std::string text = d["text"].str();
      if (TrimStr(text).empty())
        PushIssue(ctx, node, DoctorKind::Structure, DoctorSeverity::Warning, "dialogue-empty", tx("대사가 비어 있습니다."));
      else
        CheckDialogueText(ctx, node, "text", text);
    } else if (type == "choice") {
      if (!d["promptText"].str().empty()) CheckDialogueText(ctx, node, "promptText", d["promptText"].str());
      const Json& opts = d["options"];
      for (size_t i = 0; i < opts.size(); ++i) {
        const Json& o = opts[i];
        std::string ot = o["text"].str();
        if (TrimStr(ot).empty())
          PushIssue(ctx, node, DoctorKind::Structure, DoctorSeverity::Error, "choice-empty",
                    tx("{0}번째 선택지 문구가 비어 있습니다.", {std::to_wstring(i + 1)}), "#" + std::to_string(i + 1));
        else
          CheckDialogueText(ctx, node, "options." + o["id"].str() + ".text", ot);
      }
    } else if (type == "jump" || type == "call") {
      CheckLabelRef(ctx, node, d["targetLabel"].str());
    } else if (type == "scriptSwitch") {
      std::string tgt = d["targetScriptId"].str();
      bool found = false;
      for (const Json& s : project["scripts"].items())
        if (s["id"].str() == tgt) found = true;
      if (tgt.empty() || !found)
        PushIssue(ctx, node, DoctorKind::Structure, DoctorSeverity::Error, "switch-target",
                  tx("스크립트 전환 노드에 이동할 스크립트가 없습니다."));
    } else if (type == "character") {
      std::string cid = d["characterId"].str();
      const Json* ch = nullptr;
      for (const Json& c : project["characters"].items())
        if (c["id"].str() == cid) ch = &c;
      if (!ch) {
        PushIssue(ctx, node, DoctorKind::Structure, DoctorSeverity::Error, "character-missing",
                  tx("캐릭터가 선택되지 않았거나 삭제되었습니다."));
      } else if (d["action"].str() == "show" && !d["spriteId"].str().empty()) {
        std::string sid = d["spriteId"].str();
        bool hasSp = false;
        for (const Json& sp : (*ch)["sprites"].items())
          if (sp["id"].str() == sid) hasSp = true;
        if (!hasSp)
          PushIssue(ctx, node, DoctorKind::Structure, DoctorSeverity::Warning, "sprite-missing",
                    tx("선택한 스프라이트가 삭제되었습니다: {0}", {Widen((*ch)["displayName"].str())}));
      }
    } else if (type == "if") {
      const Json& cond = d["condition"];
      if (cond.isObject() && !cond.find("expression")) {
        std::string v = cond["variable"].str();
        if (!v.empty() && !ctx.variables.count(v)) {
          std::string near = ClosestOf(v, ctx.variables);
          if (!near.empty() || ctx.strict) {
            DoctorFix fx{"condition.variable", true, v, near};
            PushIssue(ctx, node, DoctorKind::Name, !near.empty() ? DoctorSeverity::Error : DoctorSeverity::Warning,
                      "if-variable",
                      !near.empty() ? tx("변수 이름 오타로 보입니다: {0}", {Widen(v)}) : tx("정의되지 않은 변수입니다: {0}", {Widen(v)}),
                      v, near, !near.empty(), fx);
          }
        }
      }
    } else if (type == "notify") {
      CheckDialogueText(ctx, node, "message", d["message"].str());
    }
  }

  CheckVariableSpelling(ctx);
  return ctx.out;
}

bool ApplyDoctorFix(Json& nodeData, const DoctorFix& fix) {
  std::vector<std::string> parts;
  size_t start = 0;
  while (start <= fix.field.size()) {
    size_t dot = fix.field.find('.', start);
    if (dot == std::string::npos) {
      parts.push_back(fix.field.substr(start));
      break;
    }
    parts.push_back(fix.field.substr(start, dot - start));
    start = dot + 1;
  }
  if (parts.empty()) return false;

  Json* holder = &nodeData;
  for (size_t i = 0; i + 1 < parts.size(); ++i) {
    if (holder->isArray()) {
      Json* found = nullptr;
      for (Json& item : holder->items())
        if (item["id"].str() == parts[i]) {
          found = &item;
          break;
        }
      if (!found) return false;
      holder = found;
    } else if (holder->isObject()) {
      holder = holder->find(parts[i]);
      if (!holder) return false;
    } else {
      return false;
    }
  }
  if (!holder->isObject()) return false;
  const std::string& last = parts.back();
  if (!fix.hasFrom) {
    holder->set(last, Json::String(fix.to));
    return true;
  }
  Json* val = holder->find(last);
  if (!val || !val->isString()) return false;
  const std::string& cur = val->asString();
  size_t pos = cur.find(fix.from);
  if (pos == std::string::npos) return false;
  if (cur == fix.from) {
    holder->set(last, Json::String(fix.to));
  } else {
    std::string next = cur;
    next.replace(pos, fix.from.size(), fix.to);
    holder->set(last, Json::String(next));
  }
  return true;
}

void SetDoctorDecision(Json& project, const std::string& issueId, const std::string& decision) {
  Json* doc = project.find("doctor");
  if (!doc || !doc->isObject()) doc = &project.set("doctor", Json::Object());
  auto ensureArr = [&](const char* k) -> Json& {
    Json* a = doc->find(k);
    if (!a || !a->isArray()) a = &doc->set(k, Json::Array());
    return *a;
  };
  auto removeFrom = [&](const char* k) {
    auto& v = ensureArr(k).items();
    v.erase(std::remove_if(v.begin(), v.end(), [&](const Json& x) { return x.str() == issueId; }), v.end());
  };
  removeFrom("ignored");
  removeFrom("deferred");
  if (decision == "ignored") ensureArr("ignored").push(Json::String(issueId));
  else if (decision == "deferred") ensureArr("deferred").push(Json::String(issueId));
}

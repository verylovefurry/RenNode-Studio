// Port of rennode-studio/shared/renpyParser.ts. Regular expressions of the original are replaced by
// small hand-written matchers that follow the same JavaScript semantics (`.` stops at line breaks,
// \s is JS whitespace, greedy/lazy choices and the one backreference are reproduced).
#include "RenpyParser.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <unordered_map>

#include "App.h"
#include "Js.h"
#include "RenpyCompiler.h"

namespace {
// ------------------------------------------------------------------------------------------------
// Matching helpers (UTF-8)

bool IsIdentHead(char c) { return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_'; }
bool IsWord(char c) { return IsIdentHead(c) || (c >= '0' && c <= '9'); }
bool IsDigit(char c) { return c >= '0' && c <= '9'; }

// JS \s at byte i (decodes one code point); sets next to the following index.
bool SpaceAt(const std::string& s, size_t i, size_t& next) {
  if (i >= s.size()) return false;
  size_t j = i;
  char32_t c = DecodeUtf8(s, j);
  if (!IsJsSpace(c)) return false;
  next = j;
  return true;
}
size_t SkipWs(const std::string& s, size_t i) {
  size_t n;
  while (SpaceAt(s, i, n)) i = n;
  return i;
}
// \s+ : index after at least one whitespace, or npos.
size_t Ws1(const std::string& s, size_t i) {
  size_t e = SkipWs(s, i);
  return e == i ? std::string::npos : e;
}
bool IsLineTerminatorAt(const std::string& s, size_t i) {
  if (s[i] == '\n' || s[i] == '\r') return true;
  // U+2028 / U+2029 (E2 80 A8 / E2 80 A9)
  return i + 2 < s.size() && static_cast<unsigned char>(s[i]) == 0xE2 && static_cast<unsigned char>(s[i + 1]) == 0x80 &&
         (static_cast<unsigned char>(s[i + 2]) == 0xA8 || static_cast<unsigned char>(s[i + 2]) == 0xA9);
}
bool NoLineBreak(const std::string& s, size_t from = 0, size_t to = std::string::npos) {  // matches /^.*$/
  to = std::min(to, s.size());
  for (size_t i = from; i < to; ++i)
    if (IsLineTerminatorAt(s, i)) return false;
  return true;
}
size_t Ident(const std::string& s, size_t i) {  // [A-Za-z_][A-Za-z0-9_]*
  if (i >= s.size() || !IsIdentHead(s[i])) return std::string::npos;
  while (i < s.size() && IsWord(s[i])) ++i;
  return i;
}
bool Lit(const std::string& s, size_t i, std::string_view lit) { return s.compare(i, lit.size(), lit) == 0; }
// STRING_RE at i: "(?:[^"\\]|\\[\s\S])*" or the single-quoted form; returns the index after the closing quote.
size_t StringLit(const std::string& s, size_t i) {
  if (i >= s.size() || (s[i] != '"' && s[i] != '\'')) return std::string::npos;
  char q = s[i++];
  while (i < s.size()) {
    if (s[i] == '\\') {
      if (i + 1 >= s.size()) return std::string::npos;
      size_t j = i + 1;
      DecodeUtf8(s, j);
      i = j;
      continue;
    }
    if (s[i] == q) return i + 1;
    ++i;
  }
  return std::string::npos;
}
bool DigitsDots(const std::string& s) {  // ^[\d.]+$
  return !s.empty() && std::all_of(s.begin(), s.end(), [](char c) { return IsDigit(c) || c == '.'; });
}
bool StartsWithWord(const std::string& s, std::string_view w) {  // ^w\b
  return s.compare(0, w.size(), w) == 0 && (s.size() == w.size() || !IsWord(s[w.size()]));
}
std::string Slice(const std::string& s, size_t a, size_t b) { return s.substr(a, b - a); }
std::string TxArgs(std::string_view ko, std::initializer_list<std::string> args) {
  std::string s = TrU8(ko);
  size_t k = 0;
  for (const std::string& a : args) {
    std::string key = "{" + std::to_string(k++) + "}";
    for (size_t at = s.find(key); at != std::string::npos; at = s.find(key, at + a.size())) s.replace(at, key.size(), a);
  }
  return s;
}

// Number(raw) with a fallback for undefined / non-finite.
double ParseNumber(const std::optional<std::string>& raw, double fallback) {
  if (!raw) return fallback;
  double n = JV(Json::String(*raw)).num();
  return std::isfinite(n) ? n : fallback;
}
double ParseNumber(const std::string& raw, double fallback) { return ParseNumber(std::optional<std::string>(raw), fallback); }
Json Number(const std::string& raw) { return Json::Number(JV(Json::String(raw)).num()); }

// ------------------------------------------------------------------------------------------------
// 1. Logical lines, 2. indentation tree

struct LogicalLine {
  int indent = 0;
  std::string text, code;
  size_t start = 0, end = 0;
  bool isComment = false;
};

int LeadingWidth(const std::string& line) {
  int w = 0;
  for (char c : line) {
    if (c == ' ') w += 1;
    else if (c == '\t') w += 4;
    else break;
  }
  return w;
}

std::string TrimStart(const std::string& s) {
  size_t i = SkipWs(s, 0);
  return s.substr(i);
}

std::vector<LogicalLine> SplitLogicalLines(const std::vector<std::string>& lines) {
  std::vector<LogicalLine> out;
  size_t i = 0;
  while (i < lines.size()) {
    const std::string& first = lines[i];
    std::string stripped = TrimStart(first);
    if (stripped.empty()) {
      ++i;
      continue;
    }
    int indent = LeadingWidth(first);
    if (stripped[0] == '#') {
      out.push_back({indent, stripped, "", i, i, true});
      ++i;
      continue;
    }
    std::string quote;
    int depth = 0;
    size_t j = i;
    std::string codeChars;
    for (;;) {
      const std::string& line = j == i ? stripped : lines[j];
      size_t k = 0;
      bool lineComment = false;
      while (k < line.size()) {
        char ch = line[k];
        if (!quote.empty()) {
          if (ch == '\\') {
            k += 2;
            continue;
          }
          if (quote.size() == 3 ? Lit(line, k, quote) : ch == quote[0]) {
            k += quote.size();
            quote.clear();
            continue;
          }
          ++k;
          continue;
        }
        if (ch == '#') {
          lineComment = true;
          break;
        }
        if (Lit(line, k, "\"\"\"") || Lit(line, k, "'''")) {
          quote = line.substr(k, 3);
          k += 3;
          continue;
        }
        if (ch == '"' || ch == '\'' || ch == '`') quote = std::string(1, ch);
        else if (ch == '(' || ch == '[' || ch == '{') ++depth;
        else if (ch == ')' || ch == ']' || ch == '}') depth = std::max(0, depth - 1);
        ++k;
      }
      std::string codePart = lineComment ? line.substr(0, std::min(k, line.size())) : line;
      codeChars += (j == i ? "" : "\n") + codePart;
      // /\\\s*$/ : a backslash followed only by whitespace
      bool backslashCont = false;
      if (!lineComment) {
        size_t e = line.size();
        while (e > 0) {
          // walk back over trailing JS whitespace
          size_t p = e - 1;
          while (p > 0 && (static_cast<unsigned char>(line[p]) & 0xC0) == 0x80) --p;
          size_t nx;
          if (SpaceAt(line, p, nx) && nx == e) e = p;
          else break;
        }
        backslashCont = e > 0 && line[e - 1] == '\\';
      }
      bool continues = (!quote.empty() || depth > 0 || (backslashCont && quote.empty())) && j + 1 < lines.size();
      if (!continues) break;
      ++j;
    }
    std::string text = stripped;
    for (size_t k = i + 1; k <= j; ++k) text += "\n" + lines[k];
    out.push_back({indent, text, Trim(codeChars), i, j, false});
    i = j + 1;
  }
  return out;
}

struct StmtNode {
  LogicalLine line;
  std::vector<StmtNode*> children;
  size_t last = 0;
  std::vector<std::string> comments;
};

struct Tree {
  std::vector<std::unique_ptr<StmtNode>> storage;
  std::vector<StmtNode*> roots;
  std::vector<std::string> trailingComments;
};

void BuildTree(const std::vector<LogicalLine>& logical, Tree& t) {
  std::vector<StmtNode*> stack;
  std::vector<std::string> pending;
  for (const auto& ll : logical) {
    if (ll.isComment) {
      pending.push_back(ll.text);
      continue;
    }
    t.storage.push_back(std::make_unique<StmtNode>());
    StmtNode* node = t.storage.back().get();
    node->line = ll;
    node->last = ll.end;
    node->comments = std::move(pending);
    pending.clear();
    while (!stack.empty() && stack.back()->line.indent >= ll.indent) stack.pop_back();
    if (!stack.empty()) stack.back()->children.push_back(node);
    else t.roots.push_back(node);
    stack.push_back(node);
  }
  // fixLast, iteratively (scripts can be deeply nested)
  for (auto it = t.storage.rbegin(); it != t.storage.rend(); ++it)
    for (StmtNode* c : (*it)->children) (*it)->last = std::max((*it)->last, c->last);
  t.trailingComments = std::move(pending);
}

// ------------------------------------------------------------------------------------------------
// String helpers

std::string LiteralBody(const std::string& literal) {
  char quote = literal[0];
  std::string inner = literal.substr(1, literal.size() - 2);
  // .replace(/[ \t]*\r?\n[ \t]*/g, ' ')
  std::string body;
  for (size_t i = 0; i < inner.size();) {
    size_t j = i;
    while (j < inner.size() && (inner[j] == ' ' || inner[j] == '\t')) ++j;
    size_t k = j;
    if (k < inner.size() && inner[k] == '\r') ++k;
    if (k < inner.size() && inner[k] == '\n') {
      ++k;
      while (k < inner.size() && (inner[k] == ' ' || inner[k] == '\t')) ++k;
      body += ' ';
      i = k;
    } else {
      body += inner[i++];
    }
  }
  if (quote == '\'') {
    std::string a;  // .replace(/\\'/g, "'")
    for (size_t i = 0; i < body.size(); ++i) {
      if (body[i] == '\\' && i + 1 < body.size() && body[i + 1] == '\'') {
        a += '\'';
        ++i;
      } else {
        a += body[i];
      }
    }
    std::string b;  // .replace(/(^|[^\\])"/g, '$1\\"') with JS global-match semantics
    size_t i = 0;
    while (i < a.size()) {
      if (i == 0 && a[0] == '"') {
        b += "\\\"";
        i = 1;
      } else if (a[i] != '\\' && i + 1 < a.size() && a[i + 1] == '"') {
        b += a[i];
        b += "\\\"";
        i += 2;
      } else {
        b += a[i++];
      }
    }
    body = b;
  }
  return body;
}

std::string DecodeSimpleEscapes(const std::string& body) {  // /\\(.)/g
  std::string out;
  for (size_t i = 0; i < body.size(); ++i) {
    if (body[i] == '\\' && i + 1 < body.size() && !IsLineTerminatorAt(body, i + 1)) {
      if (body[i + 1] == 'n') {
        out += '\n';
        ++i;
      } else {
        size_t j = i + 1;
        DecodeUtf8(body, j);
        out.append(body, i + 1, j - (i + 1));
        i = j - 1;
      }
    } else {
      out += body[i];
    }
  }
  return out;
}

struct Literal {
  std::string valueType;
  Json value;
};
std::optional<Literal> ParseLiteralValue(const std::string& raw) {
  std::string t = Trim(raw);
  if (t == "True" || t == "False") return Literal{"boolean", Json::Bool(t == "True")};
  {  // ^-?\d+(\.\d+)?$
    size_t i = 0;
    if (i < t.size() && t[i] == '-') ++i;
    size_t d = i;
    while (i < t.size() && IsDigit(t[i])) ++i;
    bool ok = i > d;
    if (ok && i < t.size() && t[i] == '.') {
      size_t f = ++i;
      while (i < t.size() && IsDigit(t[i])) ++i;
      ok = i > f;
    }
    if (ok && i == t.size()) return Literal{"number", Number(t)};
  }
  if (StringLit(t, 0) == t.size() && !t.empty()) return Literal{"string", Json::String(DecodeSimpleEscapes(LiteralBody(t)))};
  return std::nullopt;
}

struct ImageClauses {
  std::vector<std::string> words;
  std::vector<std::pair<std::string, std::string>> clauses;  // insertion order
  bool ok = true;
  const std::string* get(const std::string& k) const {
    for (const auto& c : clauses)
      if (c.first == k) return &c.second;
    return nullptr;
  }
};

ImageClauses SplitImageClauses(const std::string& rest) {
  static const char* kKeywords[] = {"at", "with", "behind", "onlayer", "zorder", "as", "expression"};
  std::vector<std::string> tokens;
  int depth = 0;
  std::string cur;
  for (size_t i = 0; i < rest.size();) {
    size_t start = i;
    char32_t c = DecodeUtf8(rest, i);
    if (c == '(' || c == '[') ++depth;
    if (c == ')' || c == ']') --depth;
    if (IsJsSpace(c) && depth == 0) {
      if (!cur.empty()) tokens.push_back(cur);
      cur.clear();
    } else {
      cur.append(rest, start, i - start);
    }
  }
  if (!cur.empty()) tokens.push_back(cur);
  ImageClauses r;
  std::string current;
  for (const auto& tok : tokens) {
    bool kw = std::any_of(std::begin(kKeywords), std::end(kKeywords), [&](const char* k) { return tok == k; });
    if (kw) {
      if (r.get(tok)) {
        r.ok = false;
        return r;
      }
      current = tok;
      r.clauses.emplace_back(tok, "");
      continue;
    }
    if (!current.empty()) {
      for (auto& c : r.clauses)
        if (c.first == current) c.second = c.second.empty() ? tok : c.second + " " + tok;
    } else {
      r.words.push_back(tok);
    }
  }
  r.ok = std::all_of(r.words.begin(), r.words.end(), [](const std::string& w) {
    return !w.empty() && std::all_of(w.begin(), w.end(), [](char c) { return IsWord(c) || c == '-' || c == '.'; });
  });
  return r;
}

// parseKwargs: "k=v, k2=v2" (later keys win)
std::unordered_map<std::string, std::string> ParseKwargs(const std::string& argText) {
  std::unordered_map<std::string, std::string> out;
  size_t start = 0;
  while (true) {
    size_t comma = argText.find(',', start);
    std::string part = argText.substr(start, comma == std::string::npos ? std::string::npos : comma - start);
    // ^\s*(\w+)\s*=\s*(.+?)\s*$
    size_t i = SkipWs(part, 0), k = i;
    while (k < part.size() && IsWord(part[k])) ++k;
    if (k > i) {
      std::string key = part.substr(i, k - i);
      size_t e = SkipWs(part, k);
      if (e < part.size() && part[e] == '=') {
        size_t v = SkipWs(part, e + 1);
        std::string value = TrimEnd(part.substr(v));
        if (value.empty() && v > e + 1) value = part.substr(e + 1, 1);  // (.+?) takes one whitespace char back
        if (!value.empty() && NoLineBreak(value)) out[key] = value;
      }
    }
    if (comma == std::string::npos) break;
    start = comma + 1;
  }
  return out;
}
std::optional<std::string> Kw(const std::unordered_map<std::string, std::string>& kw, const char* k) {
  auto it = kw.find(k);
  return it == kw.end() ? std::nullopt : std::optional<std::string>(it->second);
}

// "<prefix>[\d.]+<suffix>" exactly; returns the number text.
bool Wrapped(const std::string& s, std::string_view prefix, std::string_view suffix, std::string& num) {
  if (s.size() < prefix.size() + suffix.size() || s.compare(0, prefix.size(), prefix) != 0 || s.compare(s.size() - suffix.size(), suffix.size(), suffix) != 0) return false;
  num = s.substr(prefix.size(), s.size() - prefix.size() - suffix.size());
  return DigitsDots(num);
}

struct BgTr {
  std::string transition;
  double duration;
};
std::optional<BgTr> ParseBgTransition(const std::string* withClause) {
  if (!withClause) return BgTr{"none", 0.6};
  std::string w = Trim(*withClause);
  if (w == "dissolve") return BgTr{"dissolve", 0.5};
  if (w == "fade") return BgTr{"fadeout", 1.0};
  if (w == "blinds") return BgTr{"blinds", 0.6};
  std::string n;
  if (Wrapped(w, "Dissolve(", ")", n)) return BgTr{"dissolve", ParseNumber(n, 0.6)};
  if (Wrapped(w, "Fade(0.0, 0.0, ", ")", n)) return BgTr{"fadein", ParseNumber(n, 0.6)};
  // ^Fade\(([\d.]+), 0\.1, ([\d.]+)\)$
  if (w.rfind("Fade(", 0) == 0 && w.size() > 6 && w.back() == ')') {
    std::string inner = w.substr(5, w.size() - 6);
    size_t at = inner.find(", 0.1, ");
    while (at != std::string::npos) {
      std::string a = inner.substr(0, at), b = inner.substr(at + 7);
      if (DigitsDots(a) && DigitsDots(b)) return BgTr{"fadeout", ParseNumber(a, 0.3) + ParseNumber(b, 0.3)};
      at = inner.find(", 0.1, ", at + 1);
    }
  }
  if (Wrapped(w, "Pixellate(", ", 6)", n)) return BgTr{"mosaic", ParseNumber(n, 0.6)};
  for (const char* dir : {"wipeleft", "wiperight"}) {
    if (Wrapped(w, "CropMove(", std::string(", \"") + dir + "\")", n)) return BgTr{dir, ParseNumber(n, 0.6)};
  }
  return std::nullopt;
}

Json ParseConditionExpr(const std::string& expr, ParseResolvers& R) {
  // ^(persistent\.)?(IDENT)\s*(==|!=|>=|<=|>|<)\s*(.+)$
  auto attempt = [&](size_t identStart, bool persistent) -> std::optional<Json> {
    size_t e = Ident(expr, identStart);
    if (e == std::string::npos) return std::nullopt;
    std::string ident = Slice(expr, identStart, e);
    size_t o = SkipWs(expr, e);
    std::string op;
    for (const char* cand : {"==", "!=", ">=", "<=", ">", "<"})
      if (Lit(expr, o, cand)) {
        op = cand;
        break;
      }
    if (op.empty()) return std::nullopt;
    size_t v = SkipWs(expr, o + op.size());
    std::string value = expr.substr(v);
    if (value.empty() && v > o + op.size()) value = expr.substr(o + op.size(), v - o - op.size()).substr(0, 1);
    if (value.empty() || !NoLineBreak(value)) return std::nullopt;
    auto name = R.variableName(ident);
    auto lit = ParseLiteralValue(value);
    if (!name || !lit) return std::nullopt;
    Json c = Json::Object();
    c.set("variable", Json::String(*name));
    c.set("operator", Json::String(op));
    c.set("valueType", Json::String(lit->valueType));
    c.set("value", lit->value);
    c.set("persistent", Json::Bool(persistent));
    return c;
  };
  std::optional<Json> hit;
  if (Lit(expr, 0, "persistent.")) hit = attempt(11, true);
  // The regex retries without the optional group only when the first try cannot match at all;
  // "persistent.x" never matches without it ("." is not an identifier character).
  if (!hit && !Lit(expr, 0, "persistent.")) hit = attempt(0, false);
  if (hit) return *hit;
  Json c = Json::Object();
  c.set("variable", Json::String(""));
  c.set("operator", Json::String("=="));
  c.set("valueType", Json::String("boolean"));
  c.set("value", Json::Bool(true));
  c.set("expression", Json::String(Trim(expr)));
  return c;
}

// ^#\s*\[<tag>\]\s*(.*)$
std::optional<std::string> MarkerValue(const std::string& c, std::string_view tag) {
  if (c.empty() || c[0] != '#') return std::nullopt;
  size_t i = SkipWs(c, 1);
  std::string br = "[" + std::string(tag) + "]";
  if (!Lit(c, i, br)) return std::nullopt;
  size_t v = SkipWs(c, i + br.size());
  if (!NoLineBreak(c, v)) return std::nullopt;
  return c.substr(v);
}

const char* const kBuiltinSpeakers[] = {"extend", "centered", "vcentered", "adv", "nvl", "name_only"};
const char* const kStatementKeywords[] = {"voice", "play",   "queue",     "stop",  "show",      "scene",      "hide",     "jump",   "call",    "return", "pause", "with",
                                          "window", "nvl",   "define",    "default", "image",   "init",       "python",   "label",  "menu",    "if",     "elif",  "else",
                                          "while", "pass",   "camera",    "translate", "screen", "style",     "transform", "layeredimage", "testcase", "rpy"};
template <size_t N>
bool InList(const char* const (&list)[N], const std::string& s) {
  return std::any_of(std::begin(list), std::end(list), [&](const char* k) { return s == k; });
}

bool IsInitStatement(const std::string& code) {
  for (const char* w : {"define", "default", "image", "init", "screen", "transform", "style", "translate", "testcase", "testsuite", "layeredimage", "rpy"})
    if (StartsWithWord(code, w)) return true;
  // python\s+early\b
  if (Lit(code, 0, "python")) {
    size_t e = Ws1(code, 6);
    if (e != std::string::npos && Lit(code, e, "early") && (e + 5 == code.size() || !IsWord(code[e + 5]))) return true;
  }
  return false;
}

constexpr double kColWidth = 300, kRowHeight = 175, kLabelGap = 140;
constexpr int kCols = 7;

struct Exit {
  std::string nodeId;
  std::optional<std::string> handle;
};
struct Fragment {
  std::optional<std::string> entry;
  std::vector<Exit> exits;
};
struct Say {
  std::optional<std::string> speaker;
  std::string body;
};

// ------------------------------------------------------------------------------------------------
// The parser (one instance per script)

class Parser {
 public:
  Parser(const std::string& source, const ParseOptions& opts) : opts_(opts), R(*opts.resolvers) {
    std::string src = source;
    if (Lit(src, 0, "\xEF\xBB\xBF")) src.erase(0, 3);
    std::string norm;
    for (size_t i = 0; i < src.size(); ++i) {
      if (src[i] == '\r') {
        norm += '\n';
        if (i + 1 < src.size() && src[i + 1] == '\n') ++i;
      } else {
        norm += src[i];
      }
    }
    size_t start = 0;
    while (true) {
      size_t nl = norm.find('\n', start);
      lines_.push_back(norm.substr(start, nl == std::string::npos ? std::string::npos : nl - start));
      if (nl == std::string::npos) break;
      start = nl + 1;
    }
    BuildTree(SplitLogicalLines(lines_), tree_);
    rowBase_ = opts.originY.value_or(80);
  }

  ParsedScript run();

 private:
  // ---- layout and node creation
  void startLabelRow() {
    if (out_.nodes.size() > 0) rowBase_ += (row_ + 1) * kRowHeight + kLabelGap;
    col_ = 0;
    row_ = 0;
  }
  Json nextPosition() {
    Json pos = Json::Object();
    pos.set("x", Json::Number(80 + col_ * kColWidth));
    pos.set("y", Json::Number(rowBase_ + row_ * kRowHeight));
    if (++col_ >= kCols) {
      col_ = 0;
      ++row_;
    }
    return pos;
  }
  std::string rawText(const StmtNode& st, int dedent) {
    std::vector<std::string> out;
    for (size_t i = st.line.start; i <= st.last; ++i) {
      const std::string& line = lines_[i];
      size_t ws = line.size() - TrimStart(line).size();
      out.push_back(line.substr(std::min(ws, static_cast<size_t>(dedent))));
    }
    while (!out.empty() && Trim(out.back()).empty()) out.pop_back();
    std::string s;
    for (size_t i = 0; i < out.size(); ++i) s += (i ? "\n" : "") + out[i];
    return s;
  }
  std::string mk(const std::string& type, Json data, const std::vector<std::string>& comments) {
    Json node = Json::Object();
    std::string id = opts_.idPrefix + std::to_string(++counter_);
    node.set("id", Json::String(id));
    node.set("type", Json::String(type));
    node.set("position", nextPosition());
    node.set("data", std::move(data));
    node.set("scriptId", Json::String(opts_.scriptId));
    if (!comments.empty()) {
      Json c = Json::Array();
      for (const auto& s : comments) c.push(Json::String(s));
      node.set("comments", c);
    }
    out_.nodes.push(std::move(node));
    return id;
  }
  Json& lastNodeData() { return *out_.nodes.items().back().find("data"); }
  void connect(const std::vector<Exit>& from, const std::string& to) {
    for (const auto& ex : from) {
      Json e = Json::Object();
      e.set("id", Json::String(opts_.idPrefix + "e" + std::to_string(out_.edges.size() + 1)));
      e.set("source", Json::String(ex.nodeId));
      e.set("sourceHandle", ex.handle ? Json::String(*ex.handle) : Json());
      e.set("target", Json::String(to));
      out_.edges.push(std::move(e));
    }
  }
  static Fragment single(const std::string& id, bool terminal = false) {
    Fragment f;
    f.entry = id;
    if (!terminal) f.exits.push_back({id, std::nullopt});
    return f;
  }

  Fragment codeFragment(const StmtNode& st, const std::vector<std::string>& comments) {
    std::string code = rawText(st, st.line.indent);
    std::string firstLine = Trim(code.substr(0, code.find('\n')));
    std::u16string u16 = ToUtf16(firstLine);
    std::string title = firstLine;
    if (u16.size() > 48) {
      // firstLine.slice(0, 47) + '…' (UTF-16 units)
      std::u16string cut = u16.substr(0, 47);
      std::wstring w(cut.begin(), cut.end());
      title.clear();
      for (size_t i = 0; i < w.size(); ++i) {
        char32_t c = w[i];
        if (c >= 0xD800 && c <= 0xDBFF && i + 1 < w.size()) c = 0x10000 + ((c - 0xD800) << 10) + (w[++i] - 0xDC00);
        else if (c >= 0xD800 && c <= 0xDFFF) c = 0xFFFD;
        Json tmp = Json::String("");
        std::string enc;
        if (c < 0x80) enc += static_cast<char>(c);
        else if (c < 0x800) { enc += static_cast<char>(0xC0 | (c >> 6)); enc += static_cast<char>(0x80 | (c & 0x3F)); }
        else if (c < 0x10000) { enc += static_cast<char>(0xE0 | (c >> 12)); enc += static_cast<char>(0x80 | ((c >> 6) & 0x3F)); enc += static_cast<char>(0x80 | (c & 0x3F)); }
        else { enc += static_cast<char>(0xF0 | (c >> 18)); enc += static_cast<char>(0x80 | ((c >> 12) & 0x3F)); enc += static_cast<char>(0x80 | ((c >> 6) & 0x3F)); enc += static_cast<char>(0x80 | (c & 0x3F)); }
        title += enc;
      }
      title += "\xE2\x80\xA6";
    }
    Json data = Json::Object();
    data.set("title", Json::String(title));
    data.set("code", Json::String(code));
    std::string id = mk("code", std::move(data), comments);
    ++out_.codeNodeCount;
    bool terminal = (StartsWithWord(st.line.code, "jump") || StartsWithWord(st.line.code, "return")) && st.children.empty();
    return single(id, terminal);
  }

  // ---- say statements
  std::optional<Say> matchSay(const StmtNode& st) {
    if (!st.children.empty()) return std::nullopt;
    const std::string& code = st.line.code;
    // ^(?:(IDENT)\s+)?STRING$
    size_t e = Ident(code, 0);
    if (e != std::string::npos) {
      size_t w = Ws1(code, e);
      if (w != std::string::npos && StringLit(code, w) == code.size()) {
        std::string ident = code.substr(0, e);
        if (InList(kStatementKeywords, ident)) return std::nullopt;
        return Say{ident, LiteralBody(code.substr(w))};
      }
    }
    if (StringLit(code, 0) == code.size() && !code.empty()) return Say{std::nullopt, LiteralBody(code)};
    return std::nullopt;
  }

  struct Speaker {
    std::optional<std::string> speakerId;
    bool nvl;
  };
  std::optional<Speaker> resolveSpeaker(const std::optional<std::string>& ident) {
    if (!ident || ident->empty() || *ident == "narrator") return Speaker{std::nullopt, false};
    if (*ident == "rn_nvl_narrator" || *ident == "nvl_narrator") return Speaker{std::nullopt, true};
    if (InList(kBuiltinSpeakers, *ident)) return std::nullopt;
    if (auto direct = R.speaker(*ident)) return Speaker{*direct, false};
    if (ident->size() > 4 && ident->compare(ident->size() - 4, 4, "_nvl") == 0)
      if (auto base = R.speaker(ident->substr(0, ident->size() - 4))) return Speaker{*base, true};
    return std::nullopt;
  }

  std::optional<Fragment> sayFragment(const Say& say, const std::string* windowAction, const std::vector<std::string>& comments) {
    auto sp = resolveSpeaker(say.speaker);
    if (!sp) return std::nullopt;
    auto studio = RenpyBodyToStudioText(say.body, R.variableName);
    Json data = Json::Object();
    data.set("speakerId", sp->speakerId ? Json::String(*sp->speakerId) : Json());
    data.set("text", Json::String(studio ? *studio : say.body));
    data.set("nvl", Json::Bool(sp->nvl));
    if (!studio) data.set("rawText", Json::Bool(true));
    if (windowAction) data.set("windowAction", Json::String(*windowAction));
    return single(mk("dialogue", std::move(data), comments));
  }

  // ---- menu
  std::optional<Fragment> menuFragment(const StmtNode& st, const std::vector<std::string>& comments) {
    const std::string& code = st.line.code;
    if (!(Lit(code, 0, "menu") && SkipWs(code, 4) == code.size() - 1 && code.back() == ':')) return std::nullopt;
    struct Prompt {
      std::optional<std::string> speakerId;
      std::string body;
    };
    std::optional<Prompt> prompt;
    struct Opt {
      std::string body;
      std::optional<std::string> cond;
      const StmtNode* st;
    };
    std::vector<Opt> opts2;
    for (const StmtNode* child : st.children) {
      if (auto say = matchSay(*child)) {
        if (prompt || !opts2.empty()) return std::nullopt;
        auto sp = resolveSpeaker(say->speaker);
        if (!sp || sp->nvl) return std::nullopt;
        prompt = Prompt{sp->speakerId, say->body};
        continue;
      }
      // ^STRING(?:\s+if\s+([\s\S]+?))?\s*:$
      const std::string& c = child->line.code;
      size_t e = StringLit(c, 0);
      if (e == std::string::npos || c.empty() || c.back() != ':') return std::nullopt;
      std::optional<std::string> cond;
      bool matched = false;
      size_t w = Ws1(c, e);
      if (w != std::string::npos && Lit(c, w, "if")) {
        size_t w2 = Ws1(c, w + 2);
        if (w2 != std::string::npos && w2 < c.size() - 1) {
          // lazy condition: everything before the final ':' minus trailing whitespace (at least one char)
          std::string inner = c.substr(w2, c.size() - 1 - w2);
          std::string trimmed = TrimEnd(inner);
          if (trimmed.empty()) trimmed = inner.substr(0, 1);
          if (!trimmed.empty()) {
            cond = trimmed;
            matched = true;
          }
        }
      }
      if (!matched) {
        if (SkipWs(c, e) != c.size() - 1) return std::nullopt;
      }
      opts2.push_back({LiteralBody(c.substr(0, e)), cond, child});
    }
    if (opts2.empty()) return std::nullopt;

    std::vector<std::string> texts{prompt ? prompt->body : ""};
    for (const auto& o : opts2) texts.push_back(o.body);
    std::vector<std::optional<std::string>> studioTexts;
    bool useRaw = false;
    for (const auto& t : texts) {
      studioTexts.push_back(RenpyBodyToStudioText(t, R.variableName));
      if (!studioTexts.back()) useRaw = true;
    }
    auto finalText = [&](size_t i) { return useRaw ? texts[i] : *studioTexts[i]; };

    Json data = Json::Object();
    data.set("promptText", Json::String(finalText(0)));
    data.set("speakerId", prompt && prompt->speakerId ? Json::String(*prompt->speakerId) : Json());
    data.set("options", Json::Array());
    if (useRaw) data.set("rawText", Json::Bool(true));
    std::string nodeId = mk("choice", std::move(data), comments);
    size_t nodeIndex = out_.nodes.size() - 1;
    Json options = Json::Array();
    std::vector<Exit> exits;
    for (size_t idx = 0; idx < opts2.size(); ++idx) {
      const Opt& o = opts2[idx];
      std::string optId = nodeId + "_o" + std::to_string(idx + 1);
      Json option = Json::Object();
      option.set("id", Json::String(optId));
      option.set("text", Json::String(finalText(idx + 1)));
      if (o.cond) {
        option.set("hasCondition", Json::Bool(true));
        option.set("condition", ParseConditionExpr(*o.cond, R));
      }
      options.push(std::move(option));
      Fragment body = convertBlock(o.st->children, o.st->comments);
      std::string handle = "opt-" + optId;
      if (body.entry) {
        connect({{nodeId, handle}}, *body.entry);
        exits.insert(exits.end(), body.exits.begin(), body.exits.end());
      } else {
        exits.push_back({nodeId, handle});
      }
    }
    out_.nodes.items()[nodeIndex].find("data")->set("options", std::move(options));
    Fragment f;
    f.entry = nodeId;
    f.exits = exits;
    return f;
  }

  // ---- if / elif / else
  struct Branch {
    std::optional<std::string> cond;
    const StmtNode* st;
    std::vector<std::string> comments;
  };
  Fragment ifFragment(const std::vector<Branch>& chain, size_t from = 0) {
    const Branch& head = chain[from];
    Json data = Json::Object();
    data.set("title", Json::String(TrU8("조건 분기")));
    data.set("condition", ParseConditionExpr(head.cond.value_or("True"), R));
    std::string nodeId = mk("if", std::move(data), head.comments);
    std::vector<Exit> exits;
    Fragment trueBody = convertBlock(head.st->children, {});
    if (trueBody.entry) {
      connect({{nodeId, std::string("true")}}, *trueBody.entry);
      exits.insert(exits.end(), trueBody.exits.begin(), trueBody.exits.end());
    } else {
      exits.push_back({nodeId, std::string("true")});
    }
    if (from + 1 < chain.size() && chain[from + 1].cond) {
      Fragment nested = ifFragment(chain, from + 1);
      connect({{nodeId, std::string("false")}}, *nested.entry);
      exits.insert(exits.end(), nested.exits.begin(), nested.exits.end());
    } else if (from + 1 < chain.size()) {
      Fragment elseBody = convertBlock(chain[from + 1].st->children, chain[from + 1].st->comments);
      if (elseBody.entry) {
        connect({{nodeId, std::string("false")}}, *elseBody.entry);
        exits.insert(exits.end(), elseBody.exits.begin(), elseBody.exits.end());
      } else {
        exits.push_back({nodeId, std::string("false")});
      }
    } else {
      exits.push_back({nodeId, std::string("false")});
    }
    Fragment f;
    f.entry = nodeId;
    f.exits = exits;
    return f;
  }

  // "<word>\s+(.+)$" → the rest (no line break), or nullopt
  static std::optional<std::string> AfterKeyword(const std::string& code, std::string_view word) {
    if (!Lit(code, 0, word)) return std::nullopt;
    size_t w = Ws1(code, word.size());
    if (w == std::string::npos) return std::nullopt;
    std::string rest = code.substr(w);
    if (rest.empty()) {
      rest = code.substr(w - 1, 1);  // .+ takes one whitespace character back from \s+
      if (w - 1 <= word.size()) return std::nullopt;
    }
    if (!NoLineBreak(rest)) return std::nullopt;
    return rest;
  }

  // ---- image statements
  std::optional<std::pair<Fragment, int>> showFragment(const StmtNode& st, const std::vector<std::string>& comments, const std::vector<StmtNode*>& stmts, size_t idx) {
    auto rest = AfterKeyword(st.line.code, "show");
    if (!rest || !st.children.empty()) return std::nullopt;
    ImageClauses ic = SplitImageClauses(*rest);
    if (!ic.ok || ic.words.empty()) return std::nullopt;
    for (const char* k : {"behind", "onlayer", "zorder", "as", "expression"})
      if (ic.get(k)) return std::nullopt;
    auto characterId = R.characterByTag(ic.words[0]);
    if (!characterId) return std::nullopt;
    std::optional<std::string> at;
    if (const std::string* a = ic.get("at")) at = Trim(*a);
    const std::string* with = ic.get("with");

    if (at && !at->empty() && ic.words.size() == 1) {
      auto call = [&](std::string_view prefix, std::initializer_list<const char*> names, std::string& name, std::string& args) {
        if (!Lit(*at, 0, prefix) || at->back() != ')') return false;
        for (const char* n : names) {
          std::string head = std::string(prefix) + n + "(";
          if (Lit(*at, 0, head)) {
            name = n;
            args = at->substr(head.size(), at->size() - head.size() - 1);
            return NoLineBreak(args);
          }
        }
        return false;
      };
      std::string name, args;
      if (call("rn_move_", {"linear", "ease", "easein", "easeout", "bounce"}, name, args) && !with) {
        auto kw = ParseKwargs(args);
        double xf = ParseNumber(Kw(kw, "xf"), 1);
        Json d = Json::Object();
        d.set("characterId", Json::String(*characterId));
        d.set("positionPreset", Json::String("custom"));
        d.set("xalign", Json::Number(ParseNumber(Kw(kw, "xp"), 0.5)));
        d.set("yalign", Json::Number(ParseNumber(Kw(kw, "yp"), 1)));
        d.set("scale", Json::Number(ParseNumber(Kw(kw, "sc"), 1)));
        d.set("flipX", Json::Bool(xf < 0));
        d.set("duration", Json::Number(ParseNumber(Kw(kw, "dur"), 0.5)));
        d.set("easing", Json::String(name));
        return std::make_pair(single(mk("characterMove", std::move(d), comments)), 1);
      }
      if (call("rn_anim_", {"jump", "shake", "nod", "bounce", "startle", "sway", "flash"}, name, args) && !with) {
        auto kw = ParseKwargs(args);
        bool absorbsPause = false;
        if (idx + 1 < stmts.size()) {
          const std::string& nc = stmts[idx + 1]->line.code;
          // ^\$\s*renpy\.pause\([\d.]+,\s*hard=False\)$
          if (!nc.empty() && nc[0] == '$') {
            size_t p = SkipWs(nc, 1);
            if (Lit(nc, p, "renpy.pause(")) {
              size_t q = p + 12, d0 = q;
              while (q < nc.size() && (IsDigit(nc[q]) || nc[q] == '.')) ++q;
              if (q > d0 && q < nc.size() && nc[q] == ',') {
                size_t r = SkipWs(nc, q + 1);
                absorbsPause = nc.compare(r, std::string::npos, "hard=False)") == 0;
              }
            }
          }
          absorbsPause = absorbsPause && stmts[idx + 1]->comments.empty();
        }
        Json d = Json::Object();
        d.set("characterId", Json::String(*characterId));
        d.set("animation", Json::String(name));
        d.set("repeatCount", Json::Number(ParseNumber(Kw(kw, "cnt"), 1)));
        d.set("duration", Json::Number(ParseNumber(Kw(kw, "dur"), 0.18)));
        d.set("intensity", Json::Number(ParseNumber(Kw(kw, "amp"), 36)));
        return std::make_pair(single(mk("characterAnim", std::move(d), comments)), absorbsPause ? 2 : 1);
      }
    }

    if (ic.words.size() < 2) return std::nullopt;
    auto sprite = R.sprite(ic.words);
    if (!sprite) return std::nullopt;
    std::string transition = "none";
    if (with) {
      std::string t = Trim(*with);
      if (t != "dissolve" && t != "fade") return std::nullopt;
      transition = t;
    }
    Json d = Json::Object();
    d.set("action", Json::String("show"));
    d.set("characterId", Json::String(sprite->characterId));
    d.set("spriteId", Json::String(sprite->spriteId));
    d.set("positionPreset", Json::String("center"));
    d.set("xalign", Json::Number(0.5));
    d.set("yalign", Json::Number(1));
    d.set("flipX", Json::Bool(false));
    d.set("scale", Json::Number(1));
    d.set("transition", Json::String(transition));
    if (!at || at->empty()) {
      d.set("placement", Json::String("keep"));
    } else if (Lit(*at, 0, "rn_pos(") && at->back() == ')' && NoLineBreak(*at)) {
      auto kw = ParseKwargs(at->substr(7, at->size() - 8));
      d.set("positionPreset", Json::String("custom"));
      d.set("xalign", Json::Number(ParseNumber(Kw(kw, "xp"), 0.5)));
      d.set("yalign", Json::Number(ParseNumber(Kw(kw, "yp"), 1)));
      d.set("scale", Json::Number(ParseNumber(Kw(kw, "sc"), 1)));
      d.set("flipX", Json::Bool(ParseNumber(Kw(kw, "xf"), 1) < 0));
    } else {
      // /^[A-Za-z_][\w.]*(\(.*\))?$/ and no ':'
      const std::string& a = *at;
      bool ok = IsIdentHead(a[0]);
      size_t i = 1;
      while (ok && i < a.size() && (IsWord(a[i]) || a[i] == '.')) ++i;
      if (ok && i < a.size()) ok = a[i] == '(' && a.back() == ')' && a.size() - i >= 2 && NoLineBreak(a, i);
      if (!ok || a.find(':') != std::string::npos) return std::nullopt;
      d.set("placement", Json::String("raw"));
      d.set("rawAt", Json::String(a));
    }
    return std::make_pair(single(mk("character", std::move(d), comments)), 1);
  }

  std::optional<Fragment> hideFragment(const StmtNode& st, const std::vector<std::string>& comments) {
    // ^hide\s+(IDENT)(?:\s+with\s+(\w+))?$
    const std::string& code = st.line.code;
    if (!Lit(code, 0, "hide") || !st.children.empty()) return std::nullopt;
    size_t w = Ws1(code, 4);
    if (w == std::string::npos) return std::nullopt;
    size_t e = Ident(code, w);
    if (e == std::string::npos) return std::nullopt;
    std::string tag = Slice(code, w, e);
    std::optional<std::string> withWord;
    if (e != code.size()) {
      size_t a = Ws1(code, e);
      if (a == std::string::npos || !Lit(code, a, "with")) return std::nullopt;
      size_t b = Ws1(code, a + 4);
      if (b == std::string::npos || b >= code.size()) return std::nullopt;
      size_t c = b;
      while (c < code.size() && IsWord(code[c])) ++c;
      if (c != code.size() || c == b) return std::nullopt;
      withWord = code.substr(b);
    }
    auto characterId = R.characterByTag(tag);
    if (!characterId) return std::nullopt;
    std::string transition = "none";
    if (withWord) {
      if (*withWord != "dissolve" && *withWord != "fade") return std::nullopt;
      transition = *withWord;
    }
    Json d = Json::Object();
    d.set("action", Json::String("hide"));
    d.set("characterId", Json::String(*characterId));
    d.set("spriteId", Json::String(""));
    d.set("positionPreset", Json::String("center"));
    d.set("xalign", Json::Number(0.5));
    d.set("yalign", Json::Number(1));
    d.set("flipX", Json::Bool(false));
    d.set("scale", Json::Number(1));
    d.set("transition", Json::String(transition));
    return single(mk("character", std::move(d), comments));
  }

  Json bgData(const std::string& bgId, const std::string& color, const BgTr& tr) {
    Json d = Json::Object();
    d.set("bgId", Json::String(bgId));
    d.set("fallbackColor", Json::String(color));
    d.set("transition", Json::String(tr.transition));
    d.set("duration", Json::Number(tr.duration));
    return d;
  }

  std::optional<Fragment> sceneFragment(const StmtNode& st, const std::vector<std::string>& comments) {
    auto rest = AfterKeyword(st.line.code, "scene");
    if (!rest || !st.children.empty()) return std::nullopt;
    // ^expression\s+Solid\("(#[0-9a-fA-F]{3,8})"\)(?:\s+with\s+(.+))?$
    if (Lit(*rest, 0, "expression")) {
      size_t w = Ws1(*rest, 10);
      if (w != std::string::npos && Lit(*rest, w, "Solid(\"#")) {
        size_t h = w + 8, k = h;
        while (k < rest->size() && isxdigit(static_cast<unsigned char>((*rest)[k]))) ++k;
        size_t n = k - h;
        if (n >= 3 && n <= 8 && Lit(*rest, k, "\")")) {
          std::string color = rest->substr(h - 1, n + 1);
          size_t after = k + 2;
          std::optional<std::string> withText;
          bool ok = after == rest->size();
          if (!ok) {
            size_t a = Ws1(*rest, after);
            if (a != std::string::npos && Lit(*rest, a, "with")) {
              size_t b = Ws1(*rest, a + 4);
              if (b != std::string::npos) {
                std::string t = rest->substr(b);
                if (t.empty()) t = rest->substr(b - 1, 1);
                if (!t.empty() && (b - 1 > a + 4 || !rest->substr(b).empty())) {
                  withText = t;
                  ok = true;
                }
              }
            }
          }
          if (ok) {
            auto tr = ParseBgTransition(withText ? &*withText : nullptr);
            if (!tr) return std::nullopt;
            return single(mk("bg", bgData("", color, *tr), comments));
          }
        }
      }
    }
    ImageClauses ic = SplitImageClauses(*rest);
    if (!ic.ok || ic.words.empty()) return std::nullopt;
    for (const auto& c : ic.clauses)
      if (c.first != "with" && c.first != "at") return std::nullopt;
    auto tr = ParseBgTransition(ic.get("with"));
    if (const std::string* at = ic.get("at")) {
      std::string n;
      if (!Wrapped(*at, "rn_bg_blur_in(dur=", ")", n) || ic.get("with")) return std::nullopt;
      tr = BgTr{"blur", ParseNumber(n, 0.6)};
    }
    if (!tr) return std::nullopt;
    if (ic.words.size() == 1 && ic.words[0] == "black") return single(mk("bg", bgData("", "#000000", *tr), comments));
    auto bgId = R.background(ic.words);
    if (!bgId) return std::nullopt;
    return single(mk("bg", bgData(*bgId, "#111827", *tr), comments));
  }

  // ---- audio
  std::optional<std::pair<Fragment, int>> audioFragment(const StmtNode& st, const std::vector<std::string>& comments, const std::vector<StmtNode*>& stmts, size_t idx) {
    if (!st.children.empty()) return std::nullopt;
    const std::string& code = st.line.code;
    // ^play\s+(music|sound)\s+STRING((?:\s+\S+)*)\s*$
    if (Lit(code, 0, "play")) {
      size_t w = Ws1(code, 4);
      std::string channel;
      if (w != std::string::npos) {
        if (Lit(code, w, "music")) channel = "music";
        else if (Lit(code, w, "sound")) channel = "sound";
      }
      if (!channel.empty()) {
        size_t s = Ws1(code, w + 5);
        size_t e = s == std::string::npos ? std::string::npos : StringLit(code, s);
        if (e != std::string::npos && (e == code.size() || SkipWs(code, e) > e)) {
          std::string path = DecodeSimpleEscapes(LiteralBody(code.substr(s, e - s)));
          auto audioId = R.audio(path, channel);
          if (!audioId) return std::nullopt;
          std::vector<std::string> tokens;
          std::string cur;
          std::string tail = Trim(code.substr(e));
          for (size_t i = 0; i < tail.size();) {
            size_t n;
            if (SpaceAt(tail, i, n)) {
              if (!cur.empty()) tokens.push_back(cur);
              cur.clear();
              i = n;
            } else {
              cur += tail[i++];
            }
          }
          if (!cur.empty()) tokens.push_back(cur);
          double fadeIn = 0, fadeOut = 0, volume = 1;
          std::optional<bool> loop;
          for (size_t t = 0; t < tokens.size(); ++t) {
            const std::string& tok = tokens[t];
            if ((tok == "fadein" || tok == "fadeout" || tok == "volume") && t + 1 < tokens.size() && DigitsDots(tokens[t + 1])) {
              double v = JV(Json::String(tokens[++t])).num();
              if (tok == "fadein") fadeIn = v;
              else if (tok == "fadeout") fadeOut = v;
              else volume = v;
            } else if (tok == "loop") loop = true;
            else if (tok == "noloop") loop = false;
            else return std::nullopt;
          }
          if (channel == "music") {
            Json d = Json::Object();
            d.set("action", Json::String(fadeOut > 0 ? "swap" : "play"));
            d.set("audioId", Json::String(*audioId));
            d.set("fadeIn", Json::Number(fadeIn));
            d.set("fadeOut", Json::Number(fadeOut));
            d.set("volume", Json::Number(volume));
            d.set("loop", Json::Bool(!(loop && !*loop)));
            return std::make_pair(single(mk("bgm", std::move(d), comments)), 1);
          }
          bool fi = fadeIn != 0 && !std::isnan(fadeIn), fo = fadeOut != 0 && !std::isnan(fadeOut);
          if (fi || fo || (loop && !*loop)) return std::nullopt;
          Json d = Json::Object();
          d.set("audioId", Json::String(*audioId));
          d.set("volume", Json::Number(volume));
          d.set("loop", Json::Bool(loop && *loop));
          return std::make_pair(single(mk("sfx", std::move(d), comments)), 1);
        }
      }
    }
    // ^stop\s+music(?:\s+fadeout\s+([\d.]+))?$
    if (Lit(code, 0, "stop")) {
      size_t w = Ws1(code, 4);
      if (w != std::string::npos && Lit(code, w, "music")) {
        size_t e = w + 5;
        std::optional<std::string> fade;
        bool ok = e == code.size();
        if (!ok) {
          size_t a = Ws1(code, e);
          if (a != std::string::npos && Lit(code, a, "fadeout")) {
            size_t b = Ws1(code, a + 7);
            if (b != std::string::npos && DigitsDots(code.substr(b))) {
              fade = code.substr(b);
              ok = true;
            }
          }
        }
        if (ok) {
          Json d = Json::Object();
          d.set("action", Json::String("stop"));
          d.set("audioId", Json::String(""));
          d.set("fadeIn", Json::Number(0));
          d.set("fadeOut", Json::Number(ParseNumber(fade, 0)));
          d.set("volume", Json::Number(1));
          d.set("loop", Json::Bool(false));
          return std::make_pair(single(mk("bgm", std::move(d), comments)), 1);
        }
      }
    }
    // ^voice\s+STRING$
    if (Lit(code, 0, "voice")) {
      size_t w = Ws1(code, 5);
      if (w != std::string::npos && StringLit(code, w) == code.size()) {
        auto audioId = R.audio(DecodeSimpleEscapes(LiteralBody(code.substr(w))), "voice");
        if (!audioId) return std::nullopt;
        Json d = Json::Object();
        d.set("action", Json::String("play"));
        d.set("audioId", Json::String(*audioId));
        d.set("volume", Json::Number(1));
        return std::make_pair(single(mk("voice", std::move(d), comments)), 1);
      }
    }
    if (code == "voice sustain" && idx + 1 < stmts.size() && stmts[idx + 1]->line.code == "stop voice" && stmts[idx + 1]->comments.empty()) {
      Json d = Json::Object();
      d.set("action", Json::String("stop"));
      d.set("audioId", Json::String(""));
      d.set("volume", Json::Number(1));
      return std::make_pair(single(mk("voice", std::move(d), comments)), 2);
    }
    return std::nullopt;
  }

  // ---- python one-liners
  struct EventOp {
    std::string variable, valueType, op;
    Json value;
    bool persistent;
  };
  std::optional<EventOp> parseEventOp(const std::string& code) {
    if (code.empty() || code[0] != '$') return std::nullopt;
    std::string body = Trim(code.substr(1));
    bool persistent = Lit(body, 0, "persistent.");
    size_t is = persistent ? 11 : 0;
    size_t ie = Ident(body, is);
    if (ie == std::string::npos) return std::nullopt;
    std::string ident = Slice(body, is, ie);
    // division form: X = [persistent.]X / (V if V != 0 else 1)
    {
      size_t a = SkipWs(body, ie);
      if (Lit(body, a, "=") && !Lit(body, a, "==")) {
        size_t b = SkipWs(body, a + 1);
        if (Lit(body, b, "persistent.") && Lit(body, b + 11, ident)) b += 11;
        if (Lit(body, b, ident)) {
          size_t c = SkipWs(body, b + ident.size());
          if (Lit(body, c, "/")) {
            size_t d = SkipWs(body, c + 1);
            const std::string suffix = " != 0 else 1)";
            if (Lit(body, d, "(") && body.size() > d + 1 + suffix.size() && body.compare(body.size() - suffix.size(), suffix.size(), suffix) == 0) {
              std::string S = body.substr(d + 1, body.size() - suffix.size() - d - 1);
              if (S.size() >= 5 && (S.size() - 4) % 2 == 0) {
                size_t xl = (S.size() - 4) / 2;
                std::string X = S.substr(0, xl);
                if (S.compare(xl, 4, " if ") == 0 && S.substr(xl + 4) == X && NoLineBreak(X)) {
                  auto name = R.variableName(ident);
                  auto lit = ParseLiteralValue(X);
                  if (name && lit && lit->valueType == "number") return EventOp{*name, "number", "/=", lit->value, persistent};
                  return std::nullopt;
                }
              }
            }
          }
        }
      }
    }
    // ^(persistent\.)?(IDENT)\s*(\+=|-=|\*=|/=|=)\s*(.+)$
    size_t o = SkipWs(body, ie);
    std::string op;
    for (const char* cand : {"+=", "-=", "*=", "/=", "="})
      if (Lit(body, o, cand)) {
        op = cand;
        break;
      }
    if (op.empty()) return std::nullopt;
    size_t v = SkipWs(body, o + op.size());
    std::string value = body.substr(v);
    if (value.empty() && v > o + op.size()) value = body.substr(o + op.size(), 1);
    if (value.empty() || !NoLineBreak(value)) return std::nullopt;
    auto name = R.variableName(ident);
    auto lit = ParseLiteralValue(value);
    if (!name || !lit) return std::nullopt;
    return EventOp{*name, lit->valueType, op, lit->value, persistent};
  }

  std::optional<std::pair<Fragment, int>> pythonFragment(const StmtNode& st, const std::vector<StmtNode*>& stmts, size_t idx, const std::vector<std::string>& comments) {
    if (!st.children.empty() || st.line.code.empty() || st.line.code[0] != '$') return std::nullopt;
    std::string body = Trim(st.line.code.substr(1));
    auto callWithString = [&](std::string_view fn) -> std::optional<std::string> {
      std::string head = std::string(fn) + "(";
      if (!Lit(body, 0, head) || body.back() != ')') return std::nullopt;
      size_t e = StringLit(body, head.size());
      if (e == std::string::npos || e != body.size() - 1) return std::nullopt;
      return body.substr(head.size(), e - head.size());
    };
    if (auto lit = callWithString("renpy.notify")) {
      Json d = Json::Object();
      d.set("message", Json::String(DecodeSimpleEscapes(LiteralBody(*lit))));
      return std::make_pair(single(mk("notify", std::move(d), comments)), 1);
    }
    // ^renpy\.pause\(([\d.]+)(?:,\s*hard=(True|False))?\)$
    if (Lit(body, 0, "renpy.pause(") && body.back() == ')') {
      std::string inner = body.substr(12, body.size() - 13);
      size_t k = 0;
      while (k < inner.size() && (IsDigit(inner[k]) || inner[k] == '.')) ++k;
      if (k > 0) {
        std::string num = inner.substr(0, k);
        std::optional<std::string> hard;
        bool ok = k == inner.size();
        if (!ok && inner[k] == ',') {
          size_t h = SkipWs(inner, k + 1);
          std::string rest = inner.substr(h);
          if (rest == "hard=True" || rest == "hard=False") {
            hard = rest.substr(5);
            ok = true;
          }
        }
        if (ok) {
          Json d = Json::Object();
          d.set("seconds", Number(num));
          d.set("hard", Json::Bool(hard && *hard == "True"));
          return std::make_pair(single(mk("pause", std::move(d), comments)), 1);
        }
      }
    }
    if (auto lit = callWithString("renpy.movie_cutscene")) {
      auto videoId = R.video(DecodeSimpleEscapes(LiteralBody(*lit)));
      if (!videoId) return std::nullopt;
      Json d = Json::Object();
      d.set("videoId", Json::String(*videoId));
      return std::make_pair(single(mk("video", std::move(d), comments)), 1);
    }
    // ^rn_active_ui\s*=\s*"([^"]+)"$
    if (Lit(body, 0, "rn_active_ui")) {
      size_t a = SkipWs(body, 12);
      if (Lit(body, a, "=")) {
        size_t b = SkipWs(body, a + 1);
        if (Lit(body, b, "\"") && body.size() > b + 2 && body.back() == '"') {
          std::string id = body.substr(b + 1, body.size() - b - 2);
          if (!id.empty() && id.find('"') == std::string::npos) {
            Json d = Json::Object();
            d.set("presetId", Json::String(id));
            return std::make_pair(single(mk("uiChange", std::move(d), comments)), 1);
          }
        }
      }
    }
    // input: X = renpy.input(STRING,\s*default=STRING,\s*length=(\d+)).strip()\s+or\s+STRING
    {
      bool persistent = Lit(body, 0, "persistent.");
      size_t is = persistent ? 11 : 0, ie = Ident(body, is);
      if (ie != std::string::npos) {
        size_t a = SkipWs(body, ie);
        if (Lit(body, a, "=")) {
          size_t b = SkipWs(body, a + 1);
          if (Lit(body, b, "renpy.input(")) {
            size_t p1 = b + 12, p1e = StringLit(body, p1);
            if (p1e != std::string::npos && Lit(body, p1e, ",")) {
              size_t c = SkipWs(body, p1e + 1);
              if (Lit(body, c, "default=")) {
                size_t p2 = c + 8, p2e = StringLit(body, p2);
                if (p2e != std::string::npos && Lit(body, p2e, ",")) {
                  size_t d = SkipWs(body, p2e + 1);
                  if (Lit(body, d, "length=")) {
                    size_t n0 = d + 7, n1 = n0;
                    while (n1 < body.size() && IsDigit(body[n1])) ++n1;
                    if (n1 > n0 && Lit(body, n1, ").strip()")) {
                      size_t f = Ws1(body, n1 + 9);
                      if (f != std::string::npos && Lit(body, f, "or")) {
                        size_t g = Ws1(body, f + 2);
                        if (g != std::string::npos && StringLit(body, g) == body.size()) {
                          auto name = R.variableName(Slice(body, is, ie));
                          if (name) {
                            Json dd = Json::Object();
                            dd.set("prompt", Json::String(DecodeSimpleEscapes(LiteralBody(Slice(body, p1, p1e)))));
                            dd.set("variable", Json::String(*name));
                            dd.set("defaultValue", Json::String(DecodeSimpleEscapes(LiteralBody(Slice(body, p2, p2e)))));
                            dd.set("maxLength", Number(Slice(body, n0, n1)));
                            return std::make_pair(single(mk("input", std::move(dd), comments)), 1);
                          }
                        }
                      }
                    }
                  }
                }
              }
            }
          }
        }
      }
    }
    // Consecutive studio variable operations become one event node.
    Json ops = Json::Array();
    int consumed = 0;
    for (size_t k = idx; k < stmts.size(); ++k) {
      const StmtNode* s = stmts[k];
      if (k > idx && (!s->comments.empty() || !s->children.empty())) break;
      auto op = parseEventOp(s->line.code);
      if (!op) break;
      Json o = Json::Object();
      o.set("variable", Json::String(op->variable));
      o.set("valueType", Json::String(op->valueType));
      o.set("operator", Json::String(op->op));
      o.set("value", op->value);
      o.set("persistent", Json::Bool(op->persistent));
      o.set("id", Json::String("op" + std::to_string(ops.size() + 1)));
      ops.push(std::move(o));
      ++consumed;
    }
    if (ops.size()) {
      auto marker = takeMarker(comments, "이벤트");
      Json d = Json::Object();
      d.set("title", Json::String(marker.first ? *marker.first : TxArgs("{0} 변경", {ops[0]["variable"].str()})));
      d.set("operations", std::move(ops));
      return std::make_pair(single(mk("event", std::move(d), marker.second)), consumed);
    }
    return std::nullopt;
  }

  std::pair<std::optional<std::string>, std::vector<std::string>> takeMarker(const std::vector<std::string>& comments, std::string_view tag) {
    for (size_t i = 0; i < comments.size(); ++i) {
      if (auto v = MarkerValue(comments[i], tag)) {
        std::vector<std::string> rest;
        for (size_t k = 0; k < comments.size(); ++k)
          if (k != i) rest.push_back(comments[k]);
        return {Trim(*v), rest};
      }
    }
    return {std::nullopt, comments};
  }

  // ---- misc statements
  std::optional<Fragment> simpleFragment(const StmtNode& st, const std::vector<std::string>& comments) {
    const std::string& code = st.line.code;
    auto cam = [&](const std::string& effect, Json zoom, Json duration) {
      Json d = Json::Object();
      d.set("effect", Json::String(effect));
      d.set("zoom", zoom);
      d.set("duration", duration);
      return single(mk("cameraEffect", std::move(d), comments));
    };
    if (!st.children.empty()) {
      if (code == "camera:") {
        std::vector<std::string> body;
        for (const StmtNode* c : st.children) body.push_back(c->line.code);
        if (body.size() == 3 && body[0] == "subpixel True" && body[1] == "align (0.5, 0.5)") {
          // ^ease ([\d.]+) zoom ([\d.]+)$
          const std::string& b = body[2];
          if (Lit(b, 0, "ease ")) {
            size_t z = b.find(" zoom ", 5);
            while (z != std::string::npos) {
              std::string a = b.substr(5, z - 5), c = b.substr(z + 6);
              if (DigitsDots(a) && DigitsDots(c)) return cam("zoomIn", Number(c), Number(a));
              z = b.find(" zoom ", z + 1);
            }
          }
        }
        if (body.size() == 1) {
          std::string n;
          if (Wrapped(body[0], "ease ", " zoom 1.0 align (0.5, 0.5)", n)) return cam("zoomReset", Json::Number(1), Number(n));
        }
      }
      return std::nullopt;
    }
    auto identAfter = [&](std::string_view word, size_t& endOut) -> std::optional<std::string> {
      if (!Lit(code, 0, word)) return std::nullopt;
      size_t w = Ws1(code, word.size());
      if (w == std::string::npos) return std::nullopt;
      size_t e = Ident(code, w);
      if (e == std::string::npos) return std::nullopt;
      endOut = e;
      return Slice(code, w, e);
    };
    size_t e = 0;
    if (auto t = identAfter("jump", e); t && e == code.size()) {
      Json d = Json::Object();
      d.set("targetLabel", Json::String(*t));
      return single(mk("jump", std::move(d), comments), true);
    }
    if (auto t = identAfter("call", e)) {
      bool ok = e == code.size();
      if (!ok) {  // (?:\s+from\s+IDENT)?
        size_t a = Ws1(code, e);
        if (a != std::string::npos && Lit(code, a, "from")) {
          size_t b = Ws1(code, a + 4);
          ok = b != std::string::npos && Ident(code, b) == code.size();
        }
      }
      if (ok) {
        Json d = Json::Object();
        d.set("targetLabel", Json::String(*t));
        return single(mk("call", std::move(d), comments));
      }
    }
    if (code == "return") {
      auto marker = takeMarker(comments, "엔딩");
      Json d = Json::Object();
      d.set("endingTitle", Json::String(marker.first.value_or("")));
      return single(mk("end", std::move(d), marker.second), true);
    }
    if (auto rest = AfterKeyword(code, "pause"); rest && DigitsDots(*rest)) {
      Json d = Json::Object();
      d.set("seconds", Number(*rest));
      d.set("hard", Json::Bool(false));
      return single(mk("pause", std::move(d), comments));
    }
    if (auto rest = AfterKeyword(code, "nvl"); rest && (*rest == "clear" || *rest == "show" || *rest == "hide")) {
      Json d = Json::Object();
      d.set("action", Json::String(*rest));
      return single(mk("nvlMode", std::move(d), comments));
    }
    if (auto rest = AfterKeyword(code, "with"); rest && (*rest == "vpunch" || *rest == "hpunch")) return cam(*rest, Json::Number(1), Json::Number(0.4));
    if (code == "with Fade(0.08, 0.05, 0.25, color=\"#ffffff\")") return cam("flash", Json::Number(1), Json::Number(0.3));
    return std::nullopt;
  }

  // ---- blocks
  Fragment convertBlock(const std::vector<StmtNode*>& stmts, const std::vector<std::string>& extraLeadingComments) {
    std::optional<std::string> entry;
    std::optional<std::vector<Exit>> pending;
    std::vector<std::string> carry = extraLeadingComments;
    auto attach = [&](const Fragment& frag) {
      if (!frag.entry) return;
      if (!pending) entry = frag.entry;
      else connect(*pending, *frag.entry);
      pending = frag.exits;
    };
    size_t i = 0;
    while (i < stmts.size()) {
      const StmtNode& st = *stmts[i];
      std::vector<std::string> comments = carry;
      comments.insert(comments.end(), st.comments.begin(), st.comments.end());
      if (carry.empty()) comments = st.comments;
      carry.clear();
      const std::string& code = st.line.code;

      if (code == "pass" && st.children.empty()) {
        carry = comments;
        ++i;
        continue;
      }
      // window show/hide/auto + say → one dialogue node
      if (Lit(code, 0, "window") && st.children.empty()) {
        auto rest = AfterKeyword(code, "window");
        if (rest && (*rest == "show" || *rest == "hide" || *rest == "auto") && i + 1 < stmts.size()) {
          const StmtNode& next = *stmts[i + 1];
          if (auto say = matchSay(next)) {
            std::vector<std::string> both = comments;
            both.insert(both.end(), next.comments.begin(), next.comments.end());
            if (auto frag = sayFragment(*say, &*rest, both)) {
              attach(*frag);
              i += 2;
              continue;
            }
          }
        }
      }
      if (auto say = matchSay(st)) {
        auto frag = sayFragment(*say, nullptr, comments);
        attach(frag ? *frag : codeFragment(st, comments));
        ++i;
        continue;
      }
      // if / elif / else chain
      {
        size_t w;
        if (Lit(code, 0, "if") && SpaceAt(code, 2, w) && code.back() == ':') {
          std::vector<Branch> chain{{Trim(code.substr(2, code.size() - 3)), &st, comments}};
          size_t k = i + 1;
          while (k < stmts.size()) {
            const std::string& c = stmts[k]->line.code;
            size_t w2;
            if (Lit(c, 0, "elif") && SpaceAt(c, 4, w2) && c.back() == ':') {
              chain.push_back({Trim(c.substr(4, c.size() - 5)), stmts[k], stmts[k]->comments});
              ++k;
            } else if (Lit(c, 0, "else") && SkipWs(c, 4) == c.size() - 1 && c.back() == ':') {
              chain.push_back({std::nullopt, stmts[k], stmts[k]->comments});
              ++k;
              break;
            } else {
              break;
            }
          }
          attach(ifFragment(chain));
          i = k;
          continue;
        }
      }
      if (Lit(code, 0, "menu")) {
        auto frag = menuFragment(st, comments);
        attach(frag ? *frag : codeFragment(st, comments));
        ++i;
        continue;
      }
      if (auto show = showFragment(st, comments, stmts, i)) {
        attach(show->first);
        i += show->second;
        continue;
      }
      if (auto hide = hideFragment(st, comments)) {
        attach(*hide);
        ++i;
        continue;
      }
      if (auto scene = sceneFragment(st, comments)) {
        attach(*scene);
        ++i;
        continue;
      }
      if (auto audio = audioFragment(st, comments, stmts, i)) {
        attach(audio->first);
        i += audio->second;
        continue;
      }
      if (auto py = pythonFragment(st, stmts, i, comments)) {
        attach(py->first);
        i += py->second;
        continue;
      }
      if (auto simple = simpleFragment(st, comments)) {
        attach(*simple);
        ++i;
        continue;
      }
      attach(codeFragment(st, comments));
      ++i;
    }
    if (!carry.empty()) pendingTailComments_.insert(pendingTailComments_.end(), carry.begin(), carry.end());
    Fragment f;
    f.entry = entry;
    if (pending) f.exits = *pending;
    return f;
  }

  const ParseOptions& opts_;
  ParseResolvers& R;
  std::vector<std::string> lines_;
  Tree tree_;
  ParsedScript out_;
  double rowBase_ = 80;
  int col_ = 0, row_ = 0;
  int counter_ = 0;
  std::vector<std::string> pendingTailComments_;
};

ParsedScript Parser::run() {
  struct LabelInfo {
    std::string start;
    Fragment frag;
  };
  std::optional<LabelInfo> prevLabel;
  std::vector<std::string> leftover;
  std::vector<std::string> preambleChunks;

  for (StmtNode* st : tree_.roots) {
    std::vector<std::string> allComments = leftover;
    allComments.insert(allComments.end(), st->comments.begin(), st->comments.end());
    leftover.clear();
    const std::string& code = st->line.code;
    // ^label\s+(IDENT)\s*:$
    std::optional<std::string> labelName;
    if (Lit(code, 0, "label")) {
      size_t w = Ws1(code, 5);
      size_t e = w == std::string::npos ? std::string::npos : Ident(code, w);
      if (e != std::string::npos && SkipWs(code, e) == code.size() - 1 && code.back() == ':') labelName = Slice(code, w, e);
    }
    if (labelName) {
      startLabelRow();
      std::pair<std::optional<std::string>, std::vector<std::string>> marker{std::nullopt, {}};
      if (!st->children.empty()) {
        marker = takeMarker(st->children[0]->comments, "섹션");
        if (marker.first) st->children[0]->comments = marker.second;
      }
      Json d = Json::Object();
      d.set("labelName", Json::String(*labelName));
      d.set("title", Json::String(marker.first.value_or("")));
      d.set("isEntry", Json::Bool(false));
      std::string start = mk("start", std::move(d), allComments);
      out_.labels.push_back(*labelName);
      Fragment body = convertBlock(st->children, {});
      if (body.entry) connect({{start, std::nullopt}}, *body.entry);
      LabelInfo info{start, body.entry ? body : single(start)};
      if (prevLabel) connect(prevLabel->frag.exits, start);
      prevLabel = info;
      if (!pendingTailComments_.empty()) {
        leftover = pendingTailComments_;
        pendingTailComments_.clear();
      }
      continue;
    }
    bool isLabel = Lit(code, 0, "label") && Ws1(code, 5) != std::string::npos;
    if (prevLabel && !isLabel && !IsInitStatement(code)) {
      std::vector<std::string> saved = st->comments;
      st->comments = allComments;
      Fragment frag = convertBlock({st}, {});
      st->comments = saved;
      if (frag.entry) {
        connect(prevLabel->frag.exits, *frag.entry);
        prevLabel->frag = Fragment{prevLabel->frag.entry, frag.exits};
      }
      if (!pendingTailComments_.empty()) {
        leftover = pendingTailComments_;
        pendingTailComments_.clear();
      }
      continue;
    }
    if (isLabel) out_.warnings.push_back(TxArgs("라벨 \"{0}\"은(는) 매개변수/특수 문법이 있어 코드로 보존했습니다.", {code}));
    std::string chunk;
    for (const auto& c : allComments) chunk += c + "\n";
    chunk += rawText(*st, 0);
    preambleChunks.push_back(chunk);
  }
  std::vector<std::string> ep = leftover;
  ep.insert(ep.end(), tree_.trailingComments.begin(), tree_.trailingComments.end());
  for (size_t i = 0; i < ep.size(); ++i) out_.epilogue += (i ? "\n" : "") + ep[i];
  for (size_t i = 0; i < preambleChunks.size(); ++i) out_.preamble += (i ? "\n\n" : "") + preambleChunks[i];
  return std::move(out_);
}
}  // namespace

// ------------------------------------------------------------------------------------------------
// Public functions

std::optional<std::string> RenpyBodyToStudioText(const std::string& body, const std::function<std::optional<std::string>(const std::string&)>& variableName) {
  std::string out;
  for (size_t i = 0; i < body.size(); ++i) {
    char c = body[i];
    if (c == '\\') {
      char n = i + 1 < body.size() ? body[i + 1] : '\0';
      if (n == 'n') out += '\n';
      else if (n == '"' || n == '\'' || n == '\\') out += n;
      else return std::nullopt;
      ++i;
      continue;
    }
    if (c == '[') {
      if (i + 1 < body.size() && body[i + 1] == '[') {
        out += '[';
        ++i;
        continue;
      }
      size_t close = body.find(']', i);
      if (close == std::string::npos) return std::nullopt;
      auto name = variableName(Trim(body.substr(i + 1, close - i - 1)));
      if (!name || name->empty()) return std::nullopt;
      out += "[" + *name + "]";
      i = close;
      continue;
    }
    out += c;
  }
  return out;
}

Json ParsedScript::toJson() const {
  Json o = Json::Object();
  o.set("preamble", Json::String(preamble));
  o.set("epilogue", Json::String(epilogue));
  o.set("nodes", nodes);
  o.set("edges", edges);
  Json w = Json::Array();
  for (const auto& s : warnings) w.push(Json::String(s));
  o.set("warnings", w);
  Json l = Json::Array();
  for (const auto& s : labels) l.push(Json::String(s));
  o.set("labels", l);
  o.set("codeNodeCount", Json::Number(codeNodeCount));
  return o;
}

ParsedScript ParseRenpyScript(const std::string& source, const ParseOptions& opts) {
  Parser p(source, opts);
  return p.run();
}

std::shared_ptr<ProjectResolvers> CreateProjectResolvers(const Json& project, const std::string& idPrefix) {
  struct Tables {
    std::unordered_map<std::string, std::string> speakerByCode, tagToChar, bgByName, audioByPath, videoByPath, varByIdent;
    std::unordered_map<std::string, SpriteRef> spriteByName;
    int created = 0;
  };
  auto out = std::make_shared<ProjectResolvers>();
  auto t = std::make_shared<Tables>();
  IdentMaps maps = BuildIdentMaps(project);
  JV p(project);
  JV chars = p["characters"];
  for (size_t i = 0; i < chars.length(); ++i) t->speakerByCode[maps.charCode[chars[i]["id"].str()]] = chars[i]["id"].str();
  for (size_t i = 0; i < chars.length(); ++i) {
    JV ch = chars[i];
    t->tagToChar[maps.charCode[ch["id"].str()]] = ch["id"].str();
    if (ch["imageTag"].truthy()) t->tagToChar[ch["imageTag"].str()] = ch["id"].str();
  }
  for (size_t i = 0; i < chars.length(); ++i) {
    JV ch = chars[i];
    const std::string& code = maps.charCode[ch["id"].str()];
    for (size_t k = 0; k < ch["sprites"].length(); ++k) {
      JV sp = ch["sprites"][k];
      SpriteRef ref{ch["id"].str(), sp["id"].str()};
      auto tag = maps.spriteTag.find(sp["id"].str());
      t->spriteByName[code + " " + (tag == maps.spriteTag.end() ? "undefined" : tag->second)] = ref;
      if (sp["imageTag"].truthy()) t->spriteByName[sp["imageTag"].str()] = ref;
    }
  }
  JV bgs = p["backgrounds"];
  for (size_t i = 0; i < bgs.length(); ++i) {
    t->bgByName[maps.bgTag[bgs[i]["id"].str()]] = bgs[i]["id"].str();
    if (bgs[i]["imageTag"].truthy()) t->bgByName[bgs[i]["imageTag"].str()] = bgs[i]["id"].str();
  }
  for (size_t i = 0; i < p["audio"].length(); ++i) t->audioByPath[Lower(ToGameAssetPath(p["audio"][i]["filePath"].str()))] = p["audio"][i]["id"].str();
  for (size_t i = 0; i < p["videos"].length(); ++i) t->videoByPath[Lower(ToGameAssetPath(p["videos"][i]["filePath"].str()))] = p["videos"][i]["id"].str();
  for (const auto& kv : maps.varIdent) {
    std::string ident = kv.second.rfind("persistent.", 0) == 0 ? kv.second.substr(11) : kv.second;
    t->varByIdent[ident] = kv.first;
  }
  auto find = [](const std::unordered_map<std::string, std::string>& m, const std::string& k) -> std::optional<std::string> {
    auto it = m.find(k);
    return it == m.end() ? std::nullopt : std::optional<std::string>(it->second);
  };
  auto normPath = [](std::string path) {
    std::replace(path.begin(), path.end(), '\\', '/');
    size_t lead = path.find_first_not_of('/');
    return Lower(lead == std::string::npos ? "" : path.substr(lead));
  };
  ProjectResolvers* self = out.get();
  ParseResolvers& r = out->resolvers;
  r.speaker = [t, self, idPrefix](const std::string& ident) -> std::optional<std::string> {
    auto it = t->speakerByCode.find(ident);
    if (it != t->speakerByCode.end() && !it->second.empty()) return it->second;
    std::string id = idPrefix + "char" + std::to_string(++t->created);
    Json ch = Json::Object();
    ch.set("id", Json::String(id));
    ch.set("displayName", Json::String(ident));
    ch.set("codeId", Json::String(ident));
    ch.set("nameColor", Json::String("#ffffff"));
    ch.set("sprites", Json::Array());
    ch.set("external", Json::Bool(true));
    self->newCharacters.push(std::move(ch));
    t->speakerByCode[ident] = id;
    return id;
  };
  r.sprite = [t](const std::vector<std::string>& words) -> std::optional<SpriteRef> {
    std::string key;
    for (size_t i = 0; i < words.size(); ++i) key += (i ? " " : "") + words[i];
    auto it = t->spriteByName.find(key);
    return it == t->spriteByName.end() ? std::nullopt : std::optional<SpriteRef>(it->second);
  };
  r.characterByTag = [t, find](const std::string& tag) { return find(t->tagToChar, tag); };
  r.background = [t, find](const std::vector<std::string>& words) {
    std::string key;
    for (size_t i = 0; i < words.size(); ++i) key += (i ? " " : "") + words[i];
    return find(t->bgByName, key);
  };
  r.audio = [t, find, normPath](const std::string& path, const std::string&) { return find(t->audioByPath, normPath(path)); };
  r.video = [t, find, normPath](const std::string& path) { return find(t->videoByPath, normPath(path)); };
  r.variableName = [t, find](const std::string& ident) { return find(t->varByIdent, ident); };
  return out;
}

std::string StripStudioGeneratedLines(const std::string& source, const std::unordered_set<std::string>& studioVarIdents) {
  std::vector<std::string> lines;
  {
    std::string norm;
    for (size_t i = 0; i < source.size(); ++i) {
      if (source[i] == '\r') {
        norm += '\n';
        if (i + 1 < source.size() && source[i + 1] == '\n') ++i;
      } else {
        norm += source[i];
      }
    }
    size_t start = 0;
    while (true) {
      size_t nl = norm.find('\n', start);
      lines.push_back(norm.substr(start, nl == std::string::npos ? std::string::npos : nl - start));
      if (nl == std::string::npos) break;
      start = nl + 1;
    }
  }
  auto banner = [](const std::string& l) { return l.size() > 2 && l.rfind("# ", 0) == 0 && l.find_first_not_of('=', 2) == std::string::npos; };
  size_t start = 0;
  if (lines.size() > 0 && banner(lines[0]) && lines.size() > 1 && lines[1].find("RenNode Studio 자동 생성") != std::string::npos && lines.size() > 2 && banner(lines[2])) start = 3;
  std::string out;
  bool first = true;
  for (size_t i = start; i < lines.size(); ++i) {
    const std::string& line = lines[i];
    if (Trim(line) == "# 이벤트 변수 기본값") continue;
    // ^default\s+(?:persistent\.)?([A-Za-z_]\w*)\s*=.*#
    if (Lit(line, 0, "default")) {
      size_t w = Ws1(line, 7);
      if (w != std::string::npos) {
        size_t is = Lit(line, w, "persistent.") ? w + 11 : w;
        size_t ie = Ident(line, is);
        if (ie == std::string::npos && is != w) {
          is = w;  // the optional group is dropped when the identifier after it does not match
          ie = Ident(line, is);
        }
        if (ie != std::string::npos) {
          size_t e = SkipWs(line, ie);
          if (Lit(line, e, "=") && line.find('#', e + 1) != std::string::npos && studioVarIdents.count(Slice(line, is, ie))) continue;
        }
      }
    }
    out += (first ? "" : "\n") + line;
    first = false;
  }
  return out;
}

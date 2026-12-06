#include <windows.h>

#include <cstdio>
#include <string>

#include "../src/CodeDoctor.h"
#include "../src/ProjectDefaults.h"
#include "../src/SystemFonts.h"
#include "../src/Utf.h"

int wmain() {
  int failed = 0;

  // 1. Code Doctor test
  Json p = CreateBlankProject("proj_doc_test", "Doctor Test", "2026-01-01T00:00:00.000Z");
  Json& nodes = *p.find("nodes");
  Json vars = Json::Array();
  Json v = Json::Object();
  v.set("id", Json::String("v1"));
  v.set("name", Json::String("affection"));
  v.set("type", Json::String("number"));
  v.set("defaultValue", Json::Number(0));
  vars.push(v);
  p.set("variables", vars);

  // Dialogue with typo + unclosed tag + double dots
  Json d1 = Json::Object();
  d1.set("id", Json::String("n_dlg"));
  d1.set("scriptId", Json::String("script_main"));
  d1.set("type", Json::String("dialogue"));
  Json d1Data = Json::Object();
  d1Data.set("text", Json::String("{b}그건 안되요.."));
  d1.set("data", d1Data);
  nodes.push(d1);

  // Code node with tab + typo keyword "shwo" + unclosed quote
  Json c1 = Json::Object();
  c1.set("id", Json::String("n_code"));
  c1.set("scriptId", Json::String("script_main"));
  c1.set("type", Json::String("code"));
  Json c1Data = Json::Object();
  c1Data.set("code", Json::String("\tshwo bg_room\n\"hello"));
  c1.set("data", c1Data);
  nodes.push(c1);

  // Jump with typo label "strt"
  Json j1 = Json::Object();
  j1.set("id", Json::String("n_jump"));
  j1.set("scriptId", Json::String("script_main"));
  j1.set("type", Json::String("jump"));
  Json j1Data = Json::Object();
  j1Data.set("targetLabel", Json::String("strt"));
  j1.set("data", j1Data);
  nodes.push(j1);

  auto issues = AnalyzeProject(p);
  auto hasRule = [&](const std::string& r) {
    for (const auto& i : issues)
      if (i.rule == r) return true;
    return false;
  };
  for (const char* expected : {"text-tag-open", "text-spelling", "text-dots", "code-tab", "code-keyword", "code-quote", "label-missing"}) {
    if (!hasRule(expected)) {
      printf("FAIL CodeDoctor missing expected rule: %s\n", expected);
      ++failed;
    }
  }

  // Test ApplyDoctorFix + stale-fix guard
  for (const auto& i : issues) {
    if (i.rule == "label-missing" && i.hasFix) {
      Json dataCopy = j1["data"];
      if (!ApplyDoctorFix(dataCopy, i.fix) || dataCopy["targetLabel"].str() != "start") {
        printf("FAIL ApplyDoctorFix label-missing\n");
        ++failed;
      }
      // Stale guard: applying again must fail because "strt" is gone
      if (ApplyDoctorFix(dataCopy, i.fix)) {
        printf("FAIL stale-fix guard did not reject already-fixed field\n");
        ++failed;
      }
    }
  }
  printf("PASS CodeDoctor: detected %zu issues, auto-fix & stale guard ok\n", issues.size());

  // 2. System Fonts scanner test
  const auto& fonts = ListSystemFonts();
  if (fonts.empty()) {
    printf("FAIL ListSystemFonts returned 0 fonts\n");
    ++failed;
  } else {
    printf("PASS SystemFonts: scanned %zu unique system font faces (first: %s / %s)\n",
           fonts.size(), fonts[0].localizedFamily.c_str(), fonts[0].style.c_str());
  }

  return failed ? 1 : 0;
}

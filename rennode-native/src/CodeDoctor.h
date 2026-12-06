#pragma once
#include <string>
#include <vector>

#include "Json.h"

// Code Doctor: static analyzer & auto-fixer for RenNode Studio projects
// (port of rennode-studio/shared/codeDoctor.ts).

enum class DoctorKind { Syntax, Typo, Name, Structure };
enum class DoctorSeverity { Error, Warning, Info };

struct DoctorFix {
  std::string field;  // e.g. "text", "code", "options.<id>.text", "condition.variable"
  bool hasFrom = false;
  std::string from;
  std::string to;
};

struct DoctorIssue {
  std::string id;
  std::string nodeId;
  std::string scriptId;
  DoctorKind kind = DoctorKind::Syntax;
  DoctorSeverity severity = DoctorSeverity::Warning;
  std::string rule;
  std::wstring message;
  std::string excerpt;
  std::string suggestion;
  bool hasFix = false;
  DoctorFix fix;
};

// Optimal string alignment (Damerau-Levenshtein) edit distance over Unicode code points.
int DoctorEditDistance(const std::u32string& a, const std::u32string& b, int maxDist = 3);

// Inspects the entire project and returns all findings.
std::vector<DoctorIssue> AnalyzeProject(const Json& project);

// Applies a fix to a node's `data` object in place. Returns false if the expected `from` text
// is no longer present (stale fix guard).
bool ApplyDoctorFix(Json& nodeData, const DoctorFix& fix);

// Updates `project["doctor"]` (`ignored` / `deferred`) for an issue ID.
// `decision`: "deferred", "ignored", or "" (active / clear).
void SetDoctorDecision(Json& project, const std::string& issueId, const std::string& decision);

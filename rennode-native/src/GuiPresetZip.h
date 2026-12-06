#pragma once
#include <string>

#include "Json.h"

// GUI preset packs (core/studioService.ts exportUiPresetZip / importUiPresetZip): preset.json plus every
// image the preset references, so a GUI can move between projects.

// Writes the pack to `dest`. Images missing on disk keep their project path.
bool ExportGuiPresetZip(const std::wstring& projectDir, const Json& preset, const std::wstring& dest, std::wstring& error);
// Reads a pack, extracts its images under assets/gui/packs/<new id>/ and appends the preset to
// project.uiPresets (normalized like a loaded project). `added` is the new preset.
bool ImportGuiPresetZip(Json& project, const std::wstring& projectDir, const std::wstring& source, Json& added, std::wstring& error);

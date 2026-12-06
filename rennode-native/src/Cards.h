#pragma once
#include <functional>
#include <string>
#include <vector>

#include "Gfx.h"
#include "Json.h"

// Node cards of the graph, laid out and drawn like rennode-studio/src/components/nodes/VNNodeCards.tsx.

struct CardOutput {
  std::string handle;  // "" = the default output, otherwise opt-<id> / true / false
  float y = 0;         // handle centre, relative to the card top
  uint32_t color = 0;
};

struct CardLayout {
  float w = 238, h = 73;
  bool hasTarget = true;
  std::vector<CardOutput> outputs;
};

// Layout depends only on the node and the project data it shows (names), not on the canvas.
CardLayout LayoutCard(Gfx& g, const Json& node, const Json& project);
void DrawCard(Gfx& g, const Json& node, const Json& project, const CardLayout& layout, float x, float y, bool selected);

bool IsLockedNode(const Json& node);

// Where card thumbnails get their pictures: a project-relative path → a decoded bitmap (or nullptr).
void SetCardImageSource(std::function<ID2D1Bitmap*(const std::string&)> source);  // game start (entry) and chapter start nodes

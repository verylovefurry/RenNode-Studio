#pragma once
#include <cstdint>

#include "Gfx.h"

// RenNode's own line icons, drawn with Direct2D on a 24-unit grid (no icon fonts or third-party sets).
enum class Glyph {
  Play, Lock, Message, Fork, Zap, Branch, Music, Volume, Mic, User, Sparkles, MoveH, Image, Camera, Clock, Cursor,
  Bell, Film, Book, Layout, CornerUpRight, CornerDownRight, Shuffle, Braces, Flag, Note, Keyboard, ChevronDown,
  ChevronUp, Undo, Redo, Plus, Close, Boxes, File, Copy, Trash, ArrowUp, ArrowDown, Check, FlipH, Folder, Pencil,
  Warning, Minus, ChevronRight, Search, Upload, FolderOpen, Database, Puzzle, Package, Gear, CheckCircle, Unlink, Download, Languages, Shield, External,
  AlignLeft, AlignCenterX, AlignRight, AlignTop, AlignMiddleY, AlignBottom, DistLeft, DistCenterX, DistRight, DistTop, DistCenterY, DistBottom,
  SpaceX, SpaceY, Eye, EyeOff, Maximize, Scan, GuideV, GuideH, Type, RotateCcw, ImagePlus,
};

// Draws the glyph centred at (cx, cy), `size` DIPs wide.
void DrawGlyph(Gfx& g, Glyph glyph, float cx, float cy, float size, uint32_t argb);

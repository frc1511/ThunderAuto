#pragma once

#include <ThunderAuto/UISizes.hpp>
#include <imgui.h>
#include <imgui_internal.h>
#include <imgui_raii.h>
#include <algorithm>

namespace ImGui {

/**
 * Style for tree nodes that are used as rows of a list. There's no space between rows, so that something can
 * be dropped anywhere in the list. Taller rows make up for that.
 */
inline void PushListRowStyle() {
  const float framePaddingY =
      ImGui::GetStyle().FramePadding.y + GET_UISIZE(SELECTABLE_LIST_ITEM_SPACING_Y) / 6.f;
  ImGui::PushStyleVarY(ImGuiStyleVar_FramePadding, framePaddingY);
  ImGui::PushStyleVarY(ImGuiStyleVar_ItemSpacing, 0.f);
}

inline void PopListRowStyle() {
  ImGui::PopStyleVar(2);
}

/**
 * Continue on the same line, with something that ends at the right edge of the window.
 */
inline void SameLineRight(float width) {
  ImGui::SameLine();
  const float unusedWidth = ImGui::GetContentRegionAvail().x - width;
  if (unusedWidth > 0.f) {
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + unusedWidth);
  }
}

/**
 * Button that's only an icon, without a background.
 */
inline bool IconButton(const char* icon, float size, bool isGrayedOut) {
  auto scopedPadding = ImGui::Scoped::StyleVar(ImGuiStyleVar_FramePadding, ImVec2(0.f, 0.f));
  auto scopedButtonColor = ImGui::Scoped::StyleColor(ImGuiCol_Button, 0);
  auto scopedButtonHoverColor = ImGui::Scoped::StyleColor(ImGuiCol_ButtonHovered, 0);
  auto scopedButtonActiveColor = ImGui::Scoped::StyleColor(ImGuiCol_ButtonActive, 0);
  auto scopedBorderColor = ImGui::Scoped::StyleColor(ImGuiCol_Border, 0);
  auto scopedTextColor = ImGui::Scoped::StyleColor(
      ImGuiCol_Text, ImGui::GetStyle().Colors[isGrayedOut ? ImGuiCol_TextDisabled : ImGuiCol_Text]);

  return ImGui::Button(icon, ImVec2(size, size));
}

/**
 * Show where something would be dropped: a line between rows if the rectangle has no height, or a box around
 * a row.
 */
inline void DrawDropPreview(const ImRect& rect) {
  ImDrawList* drawList = ImGui::GetWindowDrawList();
  const ImU32 color = ImGui::GetColorU32(ImGuiCol_DragDropTarget);
  if (rect.GetHeight() > 0.f) {
    drawList->AddRect(rect.Min, rect.Max, color, 0.f, 0, GET_UISIZE(LINE_THICKNESS));
  } else {
    drawList->AddLine(rect.Min, rect.Max, color, GET_UISIZE(LINE_THICKNESS));
  }
}

}  // namespace ImGui
